/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.cli/app/application.hpp"
#include "compass.cli/config/local_settings.hpp"
#include "scoped_git_repo.hpp"

namespace {

using namespace compass::cli;
using tests::scoped_git_repo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::EndsWith;

constexpr std::string_view codecs =
    "#+output: .\n\n* Codecs\n\n"
    "| name | enabled | options |\n"
    "| document_index | no | |\n"
    "| required_sections | no | |\n";

constexpr std::string_view open_reports =
    "\n* Open reports\n\n"
    "| type | owner | open | surface |\n"
    "|------+-------+------+---------|\n"
    "| blame_report | Owner | | yes |\n";

struct outcome {
    int status = -1;
    std::string out;
    std::string err;
};

outcome run(std::vector<std::string> args) {
    const std::vector<std::string_view> views(args.begin(), args.end());
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    const auto status = app::run(views, "/", in, out, err);
    return {status, out.str(), err.str()};
}

std::string blame_page(std::string_view title, std::string_view state,
    std::string_view owner, std::string_view created) {
    return "#+title: " + std::string(title) +
        "\n#+type: blame_report\n#+filetags: :blame:\n#+created: " +
        std::string(created) + "\n#+todo: STARTED BLOCKED | DONE "
        "ABANDONED\n\nA break on trunk.\n\n* Status\n\n"
        "| Field | Value |\n|-------+-------|\n| State | " +
        std::string(state) + " |\n| Owner | `" + std::string(owner) +
        "` |\n| Found by | `eager_maxwell` |\n\n* What happened\n\nRed.\n";
}

/**
 * @brief A repository with three blame reports: two open, one owned by
 * solid_dirac and one by eager_maxwell, and one closed.
 */
struct blamed_repo {
    scoped_git_repo repo;

    explicit blamed_repo(std::string_view configuration) {
        repo.write(".compass.org", configuration);
        repo.write("doc/blame/schema/blame_report.org", blame_page(
            "Blame: the schema gate refuses two tables", "STARTED",
            "solid_dirac", "2026-11-27"));
        repo.write("doc/blame/memcheck/blame_report.org", blame_page(
            "Blame: memcheck reports 112 entries", "STARTED",
            "eager_maxwell", "2026-11-29"));
        repo.write("doc/blame/old/blame_report.org", blame_page(
            "Blame: an old break", "DONE", "eager_maxwell", "2026-11-01"));
        repo.git("add -A");
    }

    [[nodiscard]] std::string checkout() const {
        return repo.checkout().generic_string();
    }
};

}

TEST_CASE("blames lists every open report, this environment's first and "
    "marked", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));

    const auto r = run({"blames", "-C", b.checkout(), "--today",
        "2026-11-29", "--environment", "eager_maxwell"});

    CHECK(r.status == app::exit_success);
    CHECK(r.err.empty());
    CHECK(r.out ==
        "compass: blames: 2 open reports; 1 owned by eager_maxwell, this "
        "environment, marked *\n"
        "* STARTED eager_maxwell 0d doc/blame/memcheck/blame_report.org: "
        "Blame: memcheck reports 112 entries\n"
        "  STARTED solid_dirac 2d doc/blame/schema/blame_report.org: "
        "Blame: the schema gate refuses two tables\n"
        "compass: blames: next: read each report marked *, answer it as its "
        "type's contract says, and close it\n");

    const auto other = run({"blames", "-C", b.checkout(), "--today",
        "2026-11-29", "--environment", "solid_dirac"});
    CHECK_THAT(other.out, ContainsSubstring(
        "\n* STARTED solid_dirac 2d doc/blame/schema/blame_report.org: "
        "Blame: the schema gate refuses two tables\n"
        "  STARTED eager_maxwell 0d doc/blame/memcheck/blame_report.org"));
}

TEST_CASE("blames --brief shows only this environment's reports, and a "
    "count when it owns none", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));

    const auto owned = run({"blames", "-C", b.checkout(), "--brief",
        "--today", "2026-11-29", "--environment", "solid_dirac"});
    CHECK(owned.status == app::exit_success);
    CHECK(owned.out ==
        "open reports: 1 of the 2 open is owned by solid_dirac, this "
        "environment:\n"
        "* STARTED 2d doc/blame/schema/blame_report.org: Blame: the schema "
        "gate refuses two tables\n"
        "open reports: next: read each one marked *, answer it, and close "
        "it; compass blames lists all of them\n");

    const auto none = run({"blames", "-C", b.checkout(), "--brief",
        "--environment", "brave_hopper"});
    CHECK(none.out == "open reports: 2 reports open, none owned by "
        "brave_hopper, this environment; compass blames lists them\n");
}

TEST_CASE("check shows the open reports the local settings' environment "
    "owns before its summary", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));
    config::write_local_setting(config::worktree_settings_path(
        b.repo.checkout()), "environment", "eager_maxwell");

    const auto r = run({"check", "-C", b.checkout(), "-j", "2", "--today",
        "2026-11-29"});
    INFO(r.out + r.err);

    CHECK(r.status == app::exit_success);
    CHECK_THAT(r.out, ContainsSubstring(
        "open reports: 1 of the 2 open is owned by eager_maxwell, this "
        "environment:\n* STARTED 0d doc/blame/memcheck/blame_report.org"));
    const auto last = r.out.substr(r.out.rfind('\n', r.out.size() - 2) + 1);
    CHECK(last.starts_with("0 diagnostics ("));
}

TEST_CASE("a kind that does not surface is listed by blames and shown by "
    "neither check nor --brief", "[app][blames]") {
    const blamed_repo b(std::string(codecs) +
        "\n* Open reports\n\n| type | owner | open | surface |\n"
        "| blame_report | Owner | | no |\n");

    const auto brief = run({"blames", "-C", b.checkout(), "--brief",
        "--environment", "eager_maxwell"});
    CHECK(brief.status == app::exit_success);
    CHECK(brief.out.empty());
    const auto all = run({"blames", "-C", b.checkout(), "--environment",
        "eager_maxwell"});
    CHECK_THAT(all.out, ContainsSubstring("2 open reports"));
    const auto check = run({"check", "-C", b.checkout(), "-j", "2"});
    CHECK_THAT(check.out, !ContainsSubstring("open reports"));
}

TEST_CASE("blames says in one line that the project names no kind of "
    "report", "[app][blames]") {
    const blamed_repo b(codecs);

    const auto r = run({"blames", "-C", b.checkout()});

    CHECK(r.status == app::exit_success);
    CHECK_THAT(r.out, ContainsSubstring(".compass.org names no kind of "
        "report to keep open"));
    CHECK(run({"blames", "-C", b.checkout(), "--brief"}).out.empty());
}

TEST_CASE("a malformed * Open reports row fails with its line",
    "[app][blames]") {
    const blamed_repo b(std::string(codecs) +
        "\n* Open reports\n\n| type | owner | open | surface |\n"
        "| blame_report | Owner | | maybe |\n");

    const auto r = run({"blames", "-C", b.checkout()});

    CHECK(r.status == app::exit_failure);
    CHECK_THAT(r.err, ContainsSubstring(".compass.org:12: surface is "
        "'maybe'"));
}

TEST_CASE("the environment is the directory less the project's prefix, "
    "unless the local settings or the command line name it",
    "[app][blames]") {
    const config::local_settings none;
    CHECK(config::environment_name("/w/ores_dev_eager_maxwell", none, {},
        "ores_dev_") == "eager_maxwell");
    CHECK(config::environment_name("/w/ores_dev_eager_maxwell/", none, {},
        "ores_dev_") == "eager_maxwell");
    CHECK(config::environment_name("/w/ores_dev_eager_maxwell", none, {},
        {}) == "ores_dev_eager_maxwell");
    CHECK(config::environment_name("/w/ores_dev_", none, {}, "ores_dev_") ==
        "ores_dev_");
    CHECK(config::environment_name("/w/compass", none, {}, "ores_dev_") ==
        "compass");
    config::local_settings named;
    named.environment = "solid_dirac";
    CHECK(config::environment_name("/w/ores_dev_eager_maxwell", named, {},
        "ores_dev_") == "solid_dirac");
    CHECK(config::environment_name("/w/ores_dev_eager_maxwell", named,
        "brave_hopper", "ores_dev_") == "brave_hopper");
}

TEST_CASE("blames reads the prefix from .compass.org", "[app][blames]") {
    const blamed_repo b("#+environment_prefix: check\n" +
        std::string(codecs) + std::string(open_reports));

    const auto r = run({"blames", "-C", b.checkout(), "--brief"});

    CHECK_THAT(r.out, ContainsSubstring("none owned by out, this "
        "environment"));
}
