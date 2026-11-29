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
#include <cstdint>
#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.cli/app/application.hpp"
#include "compass.db/io/connection.hpp"
#include "compass.db/query/campaign_export.hpp"
#include "compass.serve/query/writes.hpp"
#include "compass.testing/database/scoped_cluster.hpp"
#include "scoped_git_repo.hpp"

namespace {

namespace fs = std::filesystem;
using namespace compass::cli;
using tests::scoped_git_repo;
namespace messages = compass::serve::messages;
namespace writes = compass::serve::query;

const compass::db::types::view_filter all{"true"};

compass::serve::domain::caller as(std::string subject,
    std::optional<std::string> actor = std::nullopt) {
    return {"team", std::move(subject), std::move(actor)};
}
using Catch::Matchers::ContainsSubstring;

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

std::string fresh_database() {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster(
        "compass.cli.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    return cluster->create_database();
}

const std::string story_folder = "doc/agile/versions/v0/sprint_01/s1";
const std::string page_path = story_folder + "/test_campaign_1.org";
const std::string scenario_path = story_folder + "/scenario_a.org";

/**
 * @brief A repository with a story and one scenario of two steps, synced
 * into a fresh database as the environment main, with a finished run of
 * the scenario that failed its second step and attached a screenshot.
 */
struct campaign_repo {
    scoped_git_repo repo;
    std::string database = fresh_database();
    compass::db::io::connection c{database};
    std::int64_t campaign = 0;

    campaign_repo() {
        repo.write(story_folder + "/story.org", ":PROPERTIES:\n:ID: STORY-1\n"
            ":END:\n#+title: Story: One\n#+type: story\n");
        repo.write(scenario_path, ":PROPERTIES:\n:ID: SC-1\n:END:\n"
            "#+title: Test Scenario: A\n#+type: test_scenario\n\n"
            "* Scenario Info\n\n| Field | Value |\n|-------+-------|\n"
            "| Parent story | [[id:STORY-1][Story: One]] |\n\n"
            "* Steps\n\n** Log in\n\n- Sign in.\n\n** Open\n\n- Open it.\n");
        REQUIRE(command({"db", "init", "--database", database}).status == 0);
        REQUIRE(command({"sync", "--environment", "main"}).status == 0);

        messages::start_run_request start;
        start.environment = "main";
        start.scenario_id = "SC-1";
        const auto run = writes::start_run(c, all, as("ana"), start);
        campaign = run.campaign;
        using messages::step_outcome;
        for (const auto result : {step_outcome::pass, step_outcome::fail}) {
            messages::step_result_request r;
            r.environment = "main";
            r.run = run.run;
            r.step_ord = result == step_outcome::pass ? 0 : 1;
            r.outcome = result;
            writes::record_step_result(c, all, as("ana"), r);
        }
        messages::attach_request a;
        a.environment = "main";
        a.run = run.run;
        a.step_ord = 1;
        a.media_type = "image/png";
        a.bytes.bytes = "\x89PNG\r\n\x1a\n";
        static_cast<void>(writes::attach_screenshot(c, all, as("ana"), a));
        messages::finish_run_request f;
        f.environment = "main";
        f.run = run.run;
        static_cast<void>(writes::finish_run(c, all, as("ana"), f));
    }

    outcome command(std::vector<std::string> args) const {
        args.insert(args.begin() + 1, {"-C", repo.checkout().generic_string(),
            "-j", "2"});
        return run(std::move(args));
    }

    outcome export_main() const {
        return command({"test", "export", "--environment", "main"});
    }

    [[nodiscard]] fs::path at(const std::string& relative) const {
        return repo.checkout() / relative;
    }
};

/**
 * @brief The :ID: line after @p heading in @p page.
 */
std::string id_after(const std::string& page, std::string_view heading) {
    const auto at = page.find(":ID: ", page.find(heading));
    return page.substr(at, page.find('\n', at) - at);
}

}

TEST_CASE("test export writes the campaign page and its screenshot into the "
    "story's folder and leaves the scenario page alone", "[app][test_export]") {
    campaign_repo s;
    REQUIRE(s.campaign == 1);
    const auto scenario = scoped_git_repo::read_file(s.at(scenario_path));
    const auto r = s.export_main();
    CHECK(r.status == app::exit_success);
    CHECK_THAT(r.out, ContainsSubstring("exported 1 test campaigns of main: "
        "2 files written, 0 unchanged"));
    const auto page = scoped_git_repo::read_file(s.at(page_path));
    CHECK_THAT(page, ContainsSubstring("#+type: test_campaign\n"));
    CHECK_THAT(page, ContainsSubstring("*** Run 1: failed\n"));
    std::vector<fs::path> shots;
    for (const auto& e : fs::directory_iterator(
             s.at(story_folder + "/test_campaign_1")))
        shots.push_back(e.path());
    REQUIRE(shots.size() == 1);
    CHECK(shots[0].extension() == ".png");
    CHECK(scoped_git_repo::read_file(shots[0]) ==
        std::string("\x89PNG\r\n\x1a\n", 8));
    CHECK(scoped_git_repo::read_file(s.at(scenario_path)) == scenario);
    compass::db::io::connection c(s.database);
    CHECK(c.exec("SELECT exported_at IS NOT NULL FROM activity.campaign")
              .value(0, 0) == "t");
}

TEST_CASE("test export of an unchanged campaign writes nothing",
    "[app][test_export]") {
    campaign_repo s;
    REQUIRE(s.export_main().status == app::exit_success);
    const auto page = s.at(page_path);
    const auto before = fs::last_write_time(page);
    const auto bytes = scoped_git_repo::read_file(page);
    const auto again = s.export_main();
    CHECK(again.status == app::exit_success);
    CHECK_THAT(again.out, ContainsSubstring("0 files written, 2 unchanged"));
    CHECK_THAT(again.out, !ContainsSubstring("compass: wrote"));
    // Compared outside CHECK: Catch2 cannot print libc++'s file clock, whose
    // representation is __int128.
    const bool untouched = fs::last_write_time(page) == before;
    CHECK(untouched);
    CHECK(scoped_git_repo::read_file(page) == bytes);
}

TEST_CASE("test export keeps the page's path and :ID: when the campaign "
    "changes, and rewrites only the page", "[app][test_export]") {
    campaign_repo s;
    REQUIRE(s.export_main().status == app::exit_success);
    const auto first = scoped_git_repo::read_file(s.at(page_path));

    messages::add_note_request n;
    n.environment = "main";
    n.campaign = s.campaign;
    n.scenario_id = "SC-1";
    n.step_ord = 1;
    n.kind = "defect";
    n.text = "The list is empty.";
    const auto note = writes::add_note(s.c, all, as("ben"), {"defect"}, n).note;

    const auto r = s.export_main();
    CHECK(r.out == "compass: wrote " + page_path + "\ncompass: exported 1 "
        "test campaigns of main: 1 files written, 1 unchanged\n");
    const auto second = scoped_git_repo::read_file(s.at(page_path));
    CHECK(id_after(second, "") == id_after(first, ""));
    CHECK(id_after(second, "*** Run 1") == id_after(first, "*** Run 1"));
    CHECK_THAT(second, ContainsSubstring("*** TODO Note " +
        std::to_string(note) + " on [[id:SC-1][Test Scenario: A]], step 2\n"));
}

TEST_CASE("test export of a story that has no campaign fails and writes "
    "nothing, and of an environment that does not exist fails",
    "[app][test_export]") {
    campaign_repo s;
    const auto none = s.command({"test", "export", "--environment", "main",
        "--story", "STORY-2"});
    CHECK(none.status == app::exit_failure);
    CHECK_THAT(none.err, ContainsSubstring("no test campaign of story "
        "STORY-2 on main"));
    CHECK_FALSE(fs::exists(s.at(page_path)));
    const auto missing = s.command({"test", "export", "--environment",
        "nowhere"});
    CHECK(missing.status == app::exit_failure);
    CHECK_THAT(missing.err, ContainsSubstring("no environment named nowhere"));
}

TEST_CASE("test export --story writes only that story's campaign",
    "[app][test_export]") {
    campaign_repo s;
    const std::string other = "doc/agile/versions/v0/sprint_01/s2";
    s.repo.write(other + "/story.org", ":PROPERTIES:\n:ID: STORY-2\n:END:\n"
        "#+title: Story: Two\n#+type: story\n");
    s.repo.write(other + "/scenario_b.org", ":PROPERTIES:\n:ID: SC-2\n"
        ":END:\n#+title: Test Scenario: B\n#+type: test_scenario\n\n"
        "* Scenario Info\n\n| Field | Value |\n|-------+-------|\n"
        "| Parent story | [[id:STORY-2][Story: Two]] |\n\n"
        "* Steps\n\n** Look\n\n- Look at it.\n");
    REQUIRE(s.command({"sync", "--environment", "main"}).status == 0);
    messages::start_run_request start;
    start.environment = "main";
    start.scenario_id = "SC-2";
    REQUIRE(writes::start_run(s.c, all, as("ben"), start).campaign == 2);

    const auto r = s.command({"test", "export", "--environment", "main",
        "--story", "STORY-2"});
    CHECK(r.status == app::exit_success);
    CHECK_THAT(r.out, ContainsSubstring("exported 1 test campaigns of main: "
        "1 files written"));
    CHECK(fs::exists(s.at(other + "/test_campaign_2.org")));
    CHECK_FALSE(fs::exists(s.at(page_path)));
    CHECK(s.c.exec("SELECT id FROM activity.campaign "
        "WHERE exported_at IS NOT NULL").value(0, 0) == "2");
}

TEST_CASE("test export of a campaign whose story page is gone warns, "
    "writes nothing and leaves it unexported", "[app][test_export]") {
    campaign_repo s;
    fs::remove(s.at(story_folder + "/story.org"));
    REQUIRE(s.command({"sync", "--environment", "main"}).status == 0);
    const auto r = s.export_main();
    CHECK(r.status == app::exit_findings);
    CHECK_THAT(r.err, ContainsSubstring("compass: warning: the campaign of "
        "story STORY-1 was not exported: main no longer holds the story's "
        "page"));
    CHECK_THAT(r.out, ContainsSubstring("exported 0 test campaigns"));
    CHECK_FALSE(fs::exists(s.at(page_path)));
    CHECK_FALSE(fs::exists(s.at(story_folder + "/test_campaign_1")));
    CHECK(s.c.exec("SELECT exported_at IS NULL FROM activity.campaign")
              .value(0, 0) == "t");
}

TEST_CASE("test export refuses a story page outside the checkout",
    "[app][test_export]") {
    campaign_repo s;
    s.c.exec("UPDATE corpus.placement SET path = '../outside/story.org' "
        "WHERE path = $1", {story_folder + "/story.org"});
    const auto r = s.export_main();
    CHECK(r.status == app::exit_failure);
    CHECK_THAT(r.err, ContainsSubstring("outside the checkout"));
    CHECK_FALSE(fs::exists(s.repo.checkout().parent_path() / "outside"));
    CHECK(s.c.exec("SELECT exported_at IS NULL FROM activity.campaign")
              .value(0, 0) == "t");
}

TEST_CASE("an export marks its campaigns exported at the time of its "
    "snapshot, before a note recorded after it", "[app][test_export]") {
    campaign_repo s;
    const auto snapshot = compass::db::query::read_campaigns(s.c, "main",
        std::nullopt);
    REQUIRE(snapshot.campaigns.size() == 1);
    messages::add_note_request n;
    n.environment = "main";
    n.campaign = s.campaign;
    n.kind = "defect";
    n.text = "Recorded after the snapshot.";
    static_cast<void>(writes::add_note(s.c, all, as("ben"), {"defect"}, n));
    const std::vector<std::int64_t> ids{s.campaign};
    compass::db::query::mark_exported(s.c, ids, snapshot.taken_at);
    CHECK(s.c.exec("SELECT exported_at = $1::timestamptz "
        "FROM activity.campaign", {snapshot.taken_at}).value(0, 0) == "t");
    CHECK(s.c.exec("SELECT c.exported_at < n.created_at "
        "FROM activity.campaign c JOIN activity.note n ON n.campaign = c.id")
              .value(0, 0) == "t");
}

TEST_CASE("test export names the agent beside the person on each run and "
    "note an agent touched, and no agent where the person acted",
    "[app][test_export]") {
    campaign_repo s;
    messages::add_note_request n;
    n.environment = "main";
    n.campaign = s.campaign;
    n.kind = "defect";
    n.text = "Found by an agent.";
    const auto note = writes::add_note(s.c, all,
        as("ben", "mcp:claude-code"), {"defect"}, n).note;
    messages::address_note_request a;
    a.environment = "main";
    a.note = note;
    writes::address_note(s.c, all, as("ana", "agent:G-7"), a);
    messages::add_note_request own = n;
    own.text = "Found by the person.";
    static_cast<void>(writes::add_note(s.c, all, as("ana", "ana"), {"defect"},
        own));

    REQUIRE(s.export_main().status == app::exit_success);
    const auto page = scoped_git_repo::read_file(s.at(page_path));
    const auto agent_note = page.substr(page.find("Note " +
        std::to_string(note) + " on"));
    CHECK_THAT(agent_note.substr(0, agent_note.find("#+begin_example")),
        ContainsSubstring("| Agent        | mcp\xE2\x80\x8B:claude-code      |\n"
                          "| Agent        | agent\xE2\x80\x8B:G-7            |\n"));
    const auto run = page.substr(page.find("*** Run 1"));
    CHECK_THAT(run.substr(0, run.find("\n*** ", 1)), !ContainsSubstring("| Agent"));
    const auto person = page.substr(page.find("Note " +
        std::to_string(note + 1) + " on"));
    CHECK_THAT(person, !ContainsSubstring("| Agent"));
}
