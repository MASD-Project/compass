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
#include <algorithm>
#include <filesystem>
#include <regex>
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
        "open reports: 2 open reports; 1 owned by eager_maxwell, this "
        "environment, marked *\n"
        "* STARTED eager_maxwell 0d doc/blame/memcheck/blame_report.org: "
        "Blame: memcheck reports 112 entries\n"
        "  STARTED solid_dirac 2d doc/blame/schema/blame_report.org: "
        "Blame: the schema gate refuses two tables\n"
        "open reports: next: read each report marked *, answer it as its "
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

TEST_CASE("blames says none, not 0, when this environment owns no open "
    "report", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));

    const auto r = run({"blames", "-C", b.checkout(), "--today",
        "2026-11-29", "--environment", "brave_hopper"});

    CHECK_THAT(r.out, ContainsSubstring("open reports: 2 open reports; none "
        "owned by brave_hopper, this environment\n"));
    CHECK_THAT(r.out, EndsWith("open reports: next: nothing here is yours; "
        "the owners named answer their own\n"));
}

TEST_CASE("the owner prefix gives a checkout the reports of its name less "
    "the prefix, and names the environment as sync does",
    "[app][blames]") {
    const blamed_repo b("#+owner_prefix: check\n" + std::string(codecs) +
        std::string(open_reports));
    b.repo.write("doc/blame/out/blame_report.org", blame_page(
        "Blame: out of space", "STARTED", "out", "2026-11-28"));
    b.repo.git("add -A");

    const auto r = run({"blames", "-C", b.checkout(), "--brief", "--today",
        "2026-11-29"});

    CHECK(r.status == app::exit_success);
    CHECK(r.out ==
        "open reports: 1 of the 3 open is owned by checkout, this "
        "environment:\n"
        "* STARTED 1d doc/blame/out/blame_report.org: Blame: out of space\n"
        "open reports: next: read each one marked *, answer it, and close "
        "it; compass blames lists all of them\n");
}

TEST_CASE("blames marks a report whichever of its several owners this "
    "environment is", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));
    b.repo.write("doc/blame/shared/blame_report.org", blame_page(
        "Blame: shared", "STARTED", "solid_dirac` and [[id:1][brave_hopper]]"
        ", `eager_maxwell", "2026-11-20"));
    b.repo.git("add -A");

    for (const auto* environment : {"solid_dirac", "brave_hopper",
             "eager_maxwell"}) {
        const auto r = run({"blames", "-C", b.checkout(), "--today",
            "2026-11-29", "--environment", environment});
        INFO(environment);
        CHECK(r.err.empty());
        CHECK_THAT(r.out, ContainsSubstring("\n* STARTED solid_dirac,"
            "brave_hopper,eager_maxwell 9d doc/blame/shared/blame_report.org: "
            "Blame: shared\n"));
    }
    const auto none = run({"blames", "-C", b.checkout(), "--today",
        "2026-11-29", "--environment", "hopper"});
    CHECK_THAT(none.out, ContainsSubstring("\n  STARTED solid_dirac,"
        "brave_hopper,eager_maxwell 9d doc/blame/shared/blame_report.org"));
}

TEST_CASE("blames warns of an owner it cannot read and still lists the "
    "report", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));
    b.repo.write("doc/blame/spaced/blame_report.org", blame_page(
        "Blame: spaced", "STARTED", "a_b` [[id:1][solid dirac]] `c_d",
        "2026-11-29"));
    b.repo.git("add -A");

    const auto r = run({"blames", "-C", b.checkout(), "--environment",
        "solid_dirac"});

    CHECK(r.status == app::exit_success);
    CHECK(r.err == "compass: warning: doc/blame/spaced/blame_report.org: the "
        "owner 'solid dirac' is not an environment's name; fix: write each "
        "owner bare, separated by commas\n");
    CHECK_THAT(r.out, ContainsSubstring("doc/blame/spaced/blame_report.org"));
}

TEST_CASE("blames --brief names ten owned reports and counts the rest",
    "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));
    for (int n = 10; n < 22; ++n)
        b.repo.write("doc/blame/b" + std::to_string(n) + "/blame_report.org",
            blame_page("Blame: " + std::to_string(n), "STARTED",
                "brave_hopper", "2026-11-" + std::to_string(n)));
    b.repo.git("add -A");

    const auto r = run({"blames", "-C", b.checkout(), "--brief", "--today",
        "2026-11-29", "--environment", "brave_hopper"});

    std::vector<std::string> lines;
    std::istringstream in(r.out);
    for (std::string line; std::getline(in, line);)
        lines.push_back(line);
    REQUIRE(lines.size() == 13);
    CHECK(lines[0] == "open reports: 12 of the 14 open are owned by "
        "brave_hopper, this environment:");
    CHECK(lines[1] == "* STARTED 19d doc/blame/b10/blame_report.org: "
        "Blame: 10");
    CHECK(lines[10] == "* STARTED 10d doc/blame/b19/blame_report.org: "
        "Blame: 19");
    CHECK(lines[11] == "open reports: and 2 more owned by brave_hopper");
    CHECK(lines[12].starts_with("open reports: next: "));
}

TEST_CASE("check --ratchet shows the open reports before its summary, "
    "which stays last", "[app][blames]") {
    const blamed_repo b(std::string(codecs) + std::string(open_reports));
    b.repo.git("-c user.name=t -c user.email=t@example.org "
        "-c commit.gpgsign=false commit -q -m base");
    b.repo.git("branch base");

    const auto r = run({"check", "-C", b.checkout(), "-j", "2", "--today",
        "2026-11-29", "--ratchet", "base"});
    INFO(r.out + r.err);

    CHECK(r.status == app::exit_success);
    const auto reports = r.out.find("open reports: 2 reports open, none "
        "owned by checkout, this environment; compass blames lists them\n");
    REQUIRE(reports != std::string::npos);
    const auto last = r.out.rfind('\n', r.out.size() - 2) + 1;
    CHECK(reports < last);
    CHECK(r.out.substr(last).starts_with("0 new diagnostics, "));
}

namespace {

/**
 * @brief A repository with compass's git hooks installed, each running a
 * stub in place of compass that records its arguments, one line per run.
 */
struct hooked_repo {
    scoped_git_repo repo;
    std::filesystem::path record = repo.checkout().parent_path() / "ran";

    hooked_repo() {
        const auto stub = repo.checkout().parent_path() / "stub";
        scoped_git_repo::write_file(stub, "#!/bin/sh\necho \"$*\" >>\"" +
            record.generic_string() + "\"\necho \"stderr of $1\" >&2\n");
        std::filesystem::permissions(stub,
            std::filesystem::perms::owner_all);
        REQUIRE(run({"db", "hooks", "install", "-C",
            repo.checkout().generic_string()}).status == app::exit_success);
        static const std::regex program(R"re('[^']+' (blames|sync) -C)re");
        for (const auto* name : {"post-checkout", "post-merge",
                 "post-rewrite"}) {
            const auto hook = repo.checkout() / ".git" / "hooks" / name;
            scoped_git_repo::write_file(hook, std::regex_replace(
                scoped_git_repo::read_file(hook), program,
                "'" + stub.generic_string() + "' $1 -C"));
            std::filesystem::permissions(hook,
                std::filesystem::perms::owner_all);
        }
        git("add -A");
        git("commit -q -m a");
        git("branch -M trunk");
    }

    void git(const std::string& command) const {
        repo.git("-c user.name=t -c user.email=t@example.org "
            "-c commit.gpgsign=false " + command);
    }

    void commit(const std::string& file) const {
        repo.write(file, "#+title: " + file + "\n");
        git("add -A");
        git("commit -q -m " + file);
    }

    /**
     * @brief How many times the hooks listed the open reports while
     * @p command ran.
     */
    [[nodiscard]] long listings(const std::string& command) const {
        std::filesystem::remove(record);
        git(command);
        const auto text = std::filesystem::exists(record)
            ? scoped_git_repo::read_file(record) : std::string{};
        std::istringstream in(text);
        long n = 0;
        for (std::string line; std::getline(in, line);)
            n += line.starts_with("blames -C ") && line.ends_with(" --brief");
        return n;
    }
};

}

TEST_CASE("the git hooks list the open reports once per branch checkout, "
    "merge and rebase, and not on a file checkout or an amend",
    "[app][blames]") {
    const hooked_repo h;

    CHECK(h.listings("checkout -q -b topic") == 1);
    h.commit("doc/b.org");
    h.repo.write("doc/task_a.org", "#+title: Task: a, edited\n");
    CHECK(h.listings("checkout -q -- doc/task_a.org") == 0);
    CHECK(h.listings("checkout -q trunk") == 1);
    h.commit("doc/c.org");
    CHECK(h.listings("merge -q --no-edit topic") == 1);
    CHECK_THAT(scoped_git_repo::read_file(h.repo.checkout() / ".git" /
        "compass-sync-post-merge.log"), ContainsSubstring(
        "stderr of blames\n"));
    h.git("checkout -q topic");
    h.commit("doc/e.org");
    CHECK(h.listings("rebase -q trunk") == 1);
    CHECK(h.listings("commit -q --amend --no-edit") == 0);
    CHECK(h.listings("rebase -q --apply --force-rebase trunk") == 1);
}
