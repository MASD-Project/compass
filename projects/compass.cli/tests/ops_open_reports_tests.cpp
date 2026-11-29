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
#include "compass.cli/ops/open_reports.hpp"

#include <chrono>
#include <deque>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "compass.ingest/org/parser.hpp"
#include "compass.org/types/tables.hpp"

namespace {

using namespace compass::cli;
namespace ot = compass::org::types;
using strings = std::vector<std::string>;

constexpr std::chrono::year_month_day today{std::chrono::year{2026},
    std::chrono::November, std::chrono::day{29}};

std::string page(std::string_view type, std::string_view title,
    std::string_view state, std::string_view owner,
    std::string_view created = "2026-11-29",
    std::string_view filetags = ":blame:") {
    return std::string(":PROPERTIES:\n:ID: X\n:END:\n#+title: ") +
        std::string(title) + "\n#+type: " + std::string(type) +
        "\n#+filetags: " + std::string(filetags) + "\n#+created: " +
        std::string(created) + "\n#+todo: STARTED BLOCKED | DONE "
        "ABANDONED\n\nIntro.\n\n* Status\n\n| Field | Value |\n"
        "|-------+-------|\n| State | " + std::string(state) + " |\n"
        "| Owner | " + std::string(owner) + " |\n| Found by | `x_y` |\n\n"
        "* What happened\n\nIt broke.\n";
}

/**
 * @brief Documents parsed into a corpus, each kept where the corpus's
 * views point.
 */
struct documents {
    std::deque<std::string> paths;
    std::deque<std::string> texts;
    std::deque<ot::tables> tables;
    compass::codec::types::corpus corpus;

    void add(std::string path, std::string text) {
        paths.push_back(std::move(path));
        texts.push_back(std::move(text));
        compass::ingest::org::parse(texts.back(), tables.emplace_back());
        corpus.paths.push_back(paths.back());
        corpus.sources.push_back(texts.back());
        corpus.tables.push_back(ot::view(tables.back()));
    }
};

types::report_kind blame_kind() {
    return {.type = "blame_report", .owner_field = "Owner", .open = {},
        .surface = true, .line = 1};
}

strings listed(const types::open_reports& r) {
    strings out;
    for (const auto& o : r.reports)
        out.push_back((o.owned ? "* " : "  ") + o.state + " " + o.path);
    return out;
}

}

TEST_CASE("names_in reads the names of a cell without their code marks",
    "[ops_open_reports]") {
    CHECK(ops::names_in("`solid_dirac`") == strings{"solid_dirac"});
    CHECK(ops::names_in(" =a_b= , ~c_d~,e_f ") ==
        strings{"a_b", "c_d", "e_f"});
    CHECK(ops::names_in("").empty());
    CHECK(ops::names_in("``").empty());
}

TEST_CASE("names_in splits on blanks and the word and as on commas",
    "[ops_open_reports]") {
    CHECK(ops::names_in("`a_b` and `c_d`") == strings{"a_b", "c_d"});
    CHECK(ops::names_in("a_b c_d\te_f") == strings{"a_b", "c_d", "e_f"});
    CHECK(ops::names_in("a_b, c_d, and e_f") ==
        strings{"a_b", "c_d", "e_f"});
    CHECK(ops::names_in("android and_more") ==
        strings{"android", "and_more"});
}

TEST_CASE("names_in names a link by its description, or its target",
    "[ops_open_reports]") {
    CHECK(ops::names_in("[[id:5F3A][solid_dirac]]") ==
        strings{"solid_dirac"});
    CHECK(ops::names_in("[[id:1][=a_b=]] and [[c_d]],[[id:2][e_f]]") ==
        strings{"a_b", "c_d", "e_f"});
    CHECK(ops::names_in("[[id:1][solid dirac]]") ==
        strings{"solid dirac"});
}

TEST_CASE("is_plain_name refuses a name with a blank or a mark",
    "[ops_open_reports]") {
    CHECK(ops::is_plain_name("solid_dirac"));
    CHECK(ops::is_plain_name("ores-dev.1"));
    CHECK_FALSE(ops::is_plain_name("solid dirac"));
    CHECK_FALSE(ops::is_plain_name("`solid_dirac"));
    CHECK_FALSE(ops::is_plain_name("=x"));
    CHECK_FALSE(ops::is_plain_name("~x"));
    CHECK_FALSE(ops::is_plain_name("[[x"));
    CHECK_FALSE(ops::is_plain_name(""));
}

TEST_CASE("open_keywords are the keywords before the bar, or all but the "
    "last without one", "[ops_open_reports]") {
    CHECK(ops::open_keywords("STARTED BLOCKED | DONE ABANDONED") ==
        strings{"STARTED", "BLOCKED"});
    CHECK(ops::open_keywords("TODO NEXT DONE") == strings{"TODO", "NEXT"});
    CHECK(ops::open_keywords("BACKLOG STARTED(s!) | DONE(d)") ==
        strings{"BACKLOG", "STARTED"});
    CHECK(ops::open_keywords("").empty());
}

TEST_CASE("select_open_reports lists the open reports of a kind, the "
    "environment's first and each group oldest first",
    "[ops_open_reports]") {
    documents d;
    d.add("blame/a/blame_report.org", page("blame_report", "Blame: a",
        "STARTED", "`solid_dirac`", "2026-11-27"));
    d.add("blame/b/blame_report.org", page("blame_report", "Blame: b",
        "STARTED", "`eager_maxwell`", "2026-11-28"));
    d.add("blame/c/blame_report.org", page("blame_report", "Blame: c",
        "DONE", "`eager_maxwell`"));
    d.add("blame/d/blame_report.org", page("blame_report", "Blame: d",
        "BLOCKED", "`eager_maxwell`", "2026-11-20"));
    d.add("blame/e/blame_report.org", page("blame_report", "Blame: e",
        "STARTED", "`solid_dirac`", "2026-11-10"));
    d.add("blame/f/blame_report.org", page("blame_report", "Blame: f",
        "STARTED", "`maxwell`", "2026-11-29"));
    d.add("evidence/blame_report.org", page("blame_report", "Blame: copy",
        "STARTED", "`eager_maxwell`", "2026-11-29", ":blame:evidence:"));
    d.add("task_x.org", page("task", "Task: x", "STARTED",
        "`eager_maxwell`"));
    const std::vector kinds{blame_kind()};

    const auto r = ops::select_open_reports(kinds, d.corpus,
        "eager_maxwell", {}, today);

    CHECK(r.configured);
    CHECK(r.environment == "eager_maxwell");
    CHECK(r.problems.empty());
    CHECK(listed(r) == strings{
        "* BLOCKED blame/d/blame_report.org",
        "* STARTED blame/b/blame_report.org",
        "  STARTED blame/e/blame_report.org",
        "  STARTED blame/a/blame_report.org",
        "  STARTED blame/f/blame_report.org"});
    const auto& first = r.reports.front();
    CHECK(first.title == "Blame: d");
    CHECK(first.type == "blame_report");
    CHECK(first.owners == strings{"eager_maxwell"});
    CHECK(first.age == 9);

    const auto other = ops::select_open_reports(kinds, d.corpus,
        "solid_dirac", {}, today);
    CHECK(listed(other) == strings{
        "* STARTED blame/e/blame_report.org",
        "* STARTED blame/a/blame_report.org",
        "  BLOCKED blame/d/blame_report.org",
        "  STARTED blame/b/blame_report.org",
        "  STARTED blame/f/blame_report.org"});
}

TEST_CASE("select_open_reports takes the kind's open states over the "
    "page's #+todo:", "[ops_open_reports]") {
    documents d;
    d.add("a.org", page("blame_report", "Blame: a", "STARTED", "`x_y`"));
    d.add("b.org", page("blame_report", "Blame: b", "BLOCKED", "`x_y`"));
    auto kind = blame_kind();
    kind.open = {"BLOCKED"};

    const auto r = ops::select_open_reports(std::vector{kind}, d.corpus,
        "x_y", {}, today);

    CHECK(listed(r) == strings{"* BLOCKED b.org"});
}

TEST_CASE("select_open_reports names the reports it cannot judge as "
    "problems", "[ops_open_reports]") {
    documents d;
    d.add("no_status.org", "#+title: Blame: n\n#+type: blame_report\n"
        "#+todo: STARTED | DONE\n\n* What happened\n");
    d.add("no_state.org", "#+title: Blame: s\n#+type: blame_report\n"
        "#+todo: STARTED | DONE\n\n* Status\n\n| Field | Value |\n"
        "| Owner | `x_y` |\n");
    d.add("no_todo.org", "#+title: Blame: t\n#+type: blame_report\n\n"
        "* Status\n\n| Field | Value |\n| State | STARTED |\n");
    d.add("no_owner.org", "#+title: Blame: o\n#+type: blame_report\n"
        "#+todo: STARTED | DONE\n\n* Status\n\n| Field | Value |\n"
        "| State | STARTED |\n");

    const auto r = ops::select_open_reports(std::vector{blame_kind()},
        d.corpus, "x_y", {}, today);

    REQUIRE(r.problems.size() == 3);
    CHECK(r.problems[0].starts_with("no_state.org: * Status has no State"));
    CHECK(r.problems[1].starts_with("no_status.org: no table under * "
        "Status"));
    CHECK(r.problems[2].starts_with("no_todo.org: no #+todo:"));
    REQUIRE(r.reports.size() == 1);
    CHECK(r.reports[0].path == "no_owner.org");
    CHECK(r.reports[0].owners.empty());
    CHECK_FALSE(r.reports[0].owned);
    CHECK_FALSE(r.reports[0].age);
}

TEST_CASE("select_open_reports looks for nothing when no kind is named",
    "[ops_open_reports]") {
    documents d;
    d.add("a.org", page("blame_report", "Blame: a", "STARTED", "`x_y`"));

    const auto r = ops::select_open_reports({}, d.corpus, "x_y", {},
        today);

    CHECK_FALSE(r.configured);
    CHECK(r.reports.empty());
}

TEST_CASE("select_open_reports names each owner a blank or a mark spoils "
    "as a problem, and keeps the report", "[ops_open_reports]") {
    documents d;
    d.add("a.org", page("blame_report", "Blame: a", "STARTED",
        "`solid dirac`, [[id:1][eager maxwell]], x_y"));

    const auto r = ops::select_open_reports(std::vector{blame_kind()},
        d.corpus, "x_y", {}, today);

    CHECK(r.problems == strings{
        "a.org: the owner '`solid' is not an environment's name; fix: write "
        "each owner bare, separated by commas",
        "a.org: the owner 'dirac`' is not an environment's name; fix: write "
        "each owner bare, separated by commas",
        "a.org: the owner 'eager maxwell' is not an environment's name; fix: "
        "write each owner bare, separated by commas"});
    CHECK(listed(r) == strings{"* STARTED a.org"});
}

TEST_CASE("select_open_reports gives a report to the environment whose "
    "name is the owner after the owner prefix", "[ops_open_reports]") {
    documents d;
    d.add("a.org", page("blame_report", "Blame: a", "STARTED",
        "`eager_maxwell`"));
    d.add("b.org", page("blame_report", "Blame: b", "STARTED",
        "`ores_dev_eager_maxwell`"));
    d.add("c.org", page("blame_report", "Blame: c", "STARTED",
        "`maxwell`"));
    const std::vector kinds{blame_kind()};

    const auto prefixed = ops::select_open_reports(kinds, d.corpus,
        "ores_dev_eager_maxwell", "ores_dev_", today);
    CHECK(prefixed.environment == "ores_dev_eager_maxwell");
    CHECK(listed(prefixed) == strings{"* STARTED a.org", "* STARTED b.org",
        "  STARTED c.org"});

    const auto bare = ops::select_open_reports(kinds, d.corpus,
        "ores_dev_eager_maxwell", {}, today);
    CHECK(listed(bare) == strings{"* STARTED b.org", "  STARTED a.org",
        "  STARTED c.org"});

    const auto other = ops::select_open_reports(kinds, d.corpus,
        "eager_maxwell", "ores_dev_", today);
    CHECK(listed(other) == strings{"* STARTED a.org", "  STARTED b.org",
        "  STARTED c.org"});
}

TEST_CASE("select_open_reports merges the open states of every #+todo: "
    "line of a page, as org does", "[ops_open_reports]") {
    documents d;
    const auto two_lines = [](std::string_view state) {
        return "#+title: Blame\n#+type: blame_report\n#+todo: STARTED | "
            "DONE\n#+todo: BLOCKED WAITING | ABANDONED\n\n* Status\n\n"
            "| Field | Value |\n| State | " + std::string(state) +
            " |\n| Owner | x_y |\n";
    };
    d.add("a.org", two_lines("STARTED"));
    d.add("b.org", two_lines("WAITING"));
    d.add("c.org", two_lines("ABANDONED"));
    d.add("d.org", two_lines("DONE"));

    const auto r = ops::select_open_reports(std::vector{blame_kind()},
        d.corpus, "x_y", {}, today);

    CHECK(r.problems.empty());
    CHECK(listed(r) == strings{"* STARTED a.org", "* WAITING b.org"});
}
