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
#include "compass.db/query/testing.hpp"

#include <algorithm>
#include <chrono>
#include <deque>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/ops/extract.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.store/ops/blob_hash.hpp"
#include "database.hpp"

namespace {

using namespace compass::db;
using types::scenario_state;

class documents final {
public:
    types::corpus_document add(std::string source) {
        auto& text = sources_.emplace_back(std::move(source));
        auto& t = tables_.emplace_back();
        compass::ingest::org::parse(text, t);
        return ops::extract(compass::store::ops::blob_id_of(text), text,
            compass::org::types::view(t));
    }

private:
    std::deque<std::string> sources_;
    std::deque<compass::org::types::tables> tables_;
};

std::string sprint_page(std::string_view id, std::string_view title,
    std::string_view state, std::string_view created) {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n#+title: " +
        std::string(title) + "\n#+type: sprint\n#+created: " +
        std::string(created) + "\n\nThis page documents a sprint.\n\n"
        "* Status\n\n| Field | Value |\n|-------+-------|\n| State | " +
        std::string(state) + " |\n";
}

std::string work_page(std::string_view id, std::string_view type,
    std::string_view title, std::string_view parent, std::string_view state,
    std::string_view audience = "") {
    std::string out = ":PROPERTIES:\n:ID: " + std::string(id) +
        "\n:END:\n#+title: " + std::string(title) + "\n#+type: " +
        std::string(type) + "\n";
    if (!audience.empty())
        out += "#+audience: " + std::string(audience) + "\n";
    return out + "\nThis page documents a " + std::string(type) +
        " in [[id:" + std::string(parent) + "][its parent]].\n\n"
        "* Status\n\n| Field | Value |\n|-------+-------|\n| State | " +
        std::string(state) + " |\n";
}

/**
 * @brief A test_scenario page of @p story whose second step reads
 * @p step_two, with @p result written into its first step and its State
 * row, as older tooling records results in the page.
 */
std::string scenario_page(std::string_view id, std::string_view story,
    std::string_view step_two = "Open the widget.",
    std::string_view result = "", std::string_view state = "PENDING") {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n"
        "#+title: Test Scenario: " + std::string(id) + "\n"
        "#+type: test_scenario\n\n"
        "This page documents a test scenario in [[id:" + std::string(story) +
        "][its story]].\n\n* Scenario Info\n\n"
        "| Field         | Value |\n|---------------+-------|\n"
        "| Verifies task | [[id:TASK-1][Paint]] |\n"
        "| Parent story  | [[id:" + std::string(story) + "][Story]] |\n"
        "| State         | " + std::string(state) + " |\n\n"
        "* Steps\n\n** Log in\n\n- Sign in.\n\n*** Result\n\n"
        "| Field  | Value |\n|--------+-------|\n| Status | " +
        std::string(result) + " |\n\n** Open\n\n- " + std::string(step_two) +
        "\n";
}

types::environment worktree(std::string name) {
    types::environment e;
    e.name = std::move(name);
    e.root = "/work/" + e.name;
    return e;
}

io::connection fresh() {
    io::connection c(tests::fresh_database());
    io::init(c, "english");
    return c;
}

/**
 * @brief Places @p pages in the environment @p environment, named so that
 * path order is the order given.
 */
void place(io::connection& c, const std::string& environment,
    const std::vector<types::corpus_document>& pages) {
    std::vector<types::placement> placed;
    for (std::size_t i = 0; i < pages.size(); ++i)
        placed.push_back({"p" + std::to_string(10 + i) + "/page.org",
            pages[i].hash});
    io::write_environment(c, worktree(environment), pages, placed);
}

/*
 * Sprint 2 is STARTED and holds STORY-1, with scenarios SC-1 and SC-2, and
 * STORY-2, with none. Sprint 1 is DONE and holds STORY-OLD and SC-OLD.
 */
std::vector<types::corpus_document> sprint_corpus(documents& docs,
    std::string_view sc1_step_two = "Open the widget.",
    std::string_view sc1_result = "") {
    return {
        docs.add(sprint_page("SPRINT-1", "Sprint 1", "DONE", "2026-10-01")),
        docs.add(sprint_page("SPRINT-2", "Sprint 2", "STARTED",
            "2026-11-01")),
        docs.add(work_page("STORY-1", "story", "Build the widget", "SPRINT-2",
            "STARTED")),
        docs.add(work_page("STORY-2", "story", "Ship the widget", "SPRINT-2",
            "BACKLOG")),
        docs.add(work_page("STORY-OLD", "story", "Draw the widget",
            "SPRINT-1", "DONE")),
        docs.add(work_page("TASK-1", "task", "Paint the widget", "STORY-1",
            "DONE")),
        docs.add(work_page("TASK-2", "task", "Oil the widget", "STORY-1",
            "STARTED")),
        docs.add(scenario_page("SC-1", "STORY-1", sc1_step_two, sc1_result)),
        docs.add(scenario_page("SC-2", "STORY-1")),
        docs.add(scenario_page("SC-OLD", "STORY-OLD")),
    };
}

const types::view_filter everything{"true"};

types::sprint_request present(std::string environment = "main") {
    types::sprint_request r;
    r.environment = std::move(environment);
    return r;
}

/**
 * @brief Records a finished run of @p scenario in @p environment with
 * @p outcome, against the definition the environment holds now, as the
 * campaign writes will; outcome empty leaves the run unfinished.
 */
void record_run(io::connection& c, const std::string& environment,
    const std::string& scenario, const std::string& outcome) {
    c.exec(R"sql(
INSERT INTO activity.campaign (environment, story_id)
SELECT $1, s.story_id FROM test.scenario s
JOIN corpus.placement p ON p.hash = s.hash
JOIN corpus.environment e ON e.id = p.environment AND e.name = $1
WHERE s.org_id = $2
ON CONFLICT DO NOTHING
)sql", {environment, scenario});
    c.exec(R"sql(
INSERT INTO activity.run (campaign, scenario_id, definition, scenario_hash,
    tester, finished_at, outcome)
SELECT ca.id, s.org_id, s.definition, s.hash, 'ana',
       CASE WHEN $3 = '' THEN NULL ELSE clock_timestamp() END,
       nullif($3, '')
FROM test.scenario s
JOIN corpus.placement p ON p.hash = s.hash
JOIN corpus.environment e ON e.id = p.environment AND e.name = $1
JOIN activity.campaign ca ON ca.environment = $1
    AND ca.story_id = s.story_id
WHERE s.org_id = $2
)sql", {environment, scenario, outcome});
}

void add_note(io::connection& c, const std::string& environment,
    const std::string& story, const std::optional<std::string>& scenario,
    const std::string& state = "open") {
    c.exec(R"sql(
INSERT INTO activity.campaign (environment, story_id) VALUES ($1, $2)
ON CONFLICT DO NOTHING
)sql", {environment, story});
    c.exec(R"sql(
INSERT INTO activity.note (campaign, scenario_id, kind, text, author, state)
SELECT id, $3, 'bug', 'It squeaks.', 'ana', $4 FROM activity.campaign
WHERE environment = $1 AND story_id = $2
)sql", {environment, story, scenario, state});
}

const types::scenario_status& scenario(const types::testing_response& r,
    std::string_view id) {
    for (const auto& story : r.stories)
        for (const auto& s : story.scenarios)
            if (s.org_id == id)
                return s;
    FAIL("no scenario " << id);
    static const types::scenario_status none;
    return none;
}

scenario_state state(io::connection& c, std::string_view id,
    const std::string& environment = "main") {
    return scenario(query::what_needs_testing(c, everything,
        present(environment)), id).state;
}

}

TEST_CASE("the present sprint's stories carry their scenarios, untested "
    "until a run finishes", "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));
    const auto r = query::what_needs_testing(c, everything, present());
    CHECK(r.sprint.org_id == "SPRINT-2");
    CHECK(r.sprint.title == "Sprint 2");
    CHECK(r.sprint.state == "STARTED");
    CHECK_FALSE(r.synced_at.empty());
    REQUIRE(r.stories.size() == 2);
    CHECK(r.stories[0].org_id == "STORY-1");
    CHECK(r.stories[0].state == "STARTED");
    CHECK_FALSE(r.stories[0].campaign);
    REQUIRE(r.stories[0].scenarios.size() == 2);
    CHECK(r.stories[0].scenarios[0].org_id == "SC-1");
    CHECK(r.stories[0].scenarios[0].task_id == "TASK-1");
    CHECK(r.stories[0].scenarios[1].org_id == "SC-2");
    for (const auto& s : r.stories[0].scenarios) {
        CHECK(s.state == scenario_state::untested);
        CHECK_FALSE(s.latest_run);
    }
    CHECK(r.stories[1].org_id == "STORY-2");
    CHECK(r.stories[1].scenarios.empty());

    record_run(c, "main", "SC-1", "");
    CHECK(state(c, "SC-1") == scenario_state::untested);
}

TEST_CASE("a scenario's state follows its latest finished run",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));

    record_run(c, "main", "SC-1", "passed");
    CHECK(state(c, "SC-1") == scenario_state::passed);
    CHECK(state(c, "SC-2") == scenario_state::untested);

    record_run(c, "main", "SC-1", "failed");
    CHECK(state(c, "SC-1") == scenario_state::failed);

    record_run(c, "main", "SC-1", "passed");
    CHECK(state(c, "SC-1") == scenario_state::passed);

    record_run(c, "main", "SC-1", "blocked");
    const auto r = query::what_needs_testing(c, everything, present());
    const auto& s = scenario(r, "SC-1");
    CHECK(s.state == scenario_state::failed);
    REQUIRE(s.latest_run);
    CHECK(s.latest_run->outcome == "blocked");
    CHECK(s.latest_run->tester == "ana");
    CHECK_FALSE(s.latest_run->finished_at.empty());
    CHECK(r.stories[0].campaign);

    record_run(c, "main", "SC-1", "");
    CHECK(state(c, "SC-1") == scenario_state::failed);
}

TEST_CASE("a pass against an earlier definition is changed; results written "
    "into the page do not change it", "[query][testing]") {
    auto c = fresh();
    {
        documents docs;
        place(c, "main", sprint_corpus(docs));
    }
    record_run(c, "main", "SC-1", "passed");
    CHECK(state(c, "SC-1") == scenario_state::passed);

    {
        documents docs;
        place(c, "main", sprint_corpus(docs, "Open the widget.", "PASS"));
    }
    const auto unchanged = query::what_needs_testing(c, everything,
        present());
    CHECK(scenario(unchanged, "SC-1").state == scenario_state::passed);
    CHECK(scenario(unchanged, "SC-1").latest_run->current_definition);

    {
        documents docs;
        place(c, "main", sprint_corpus(docs, "Open the widget twice."));
    }
    const auto changed = query::what_needs_testing(c, everything, present());
    CHECK(scenario(changed, "SC-1").state == scenario_state::changed);
    CHECK_FALSE(scenario(changed, "SC-1").latest_run->current_definition);
    CHECK(scenario(changed, "SC-2").state == scenario_state::untested);

    record_run(c, "main", "SC-1", "failed");
    CHECK(state(c, "SC-1") == scenario_state::failed);
    record_run(c, "main", "SC-1", "passed");
    CHECK(state(c, "SC-1") == scenario_state::passed);
}

TEST_CASE("runs and notes of one environment do not reach another",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    const auto pages = sprint_corpus(docs);
    place(c, "main", pages);
    place(c, "release", pages);

    record_run(c, "main", "SC-1", "passed");
    record_run(c, "release", "SC-2", "failed");
    add_note(c, "main", "STORY-1", "SC-1");

    const auto main = query::what_needs_testing(c, everything, present());
    CHECK(scenario(main, "SC-1").state == scenario_state::passed);
    CHECK(scenario(main, "SC-2").state == scenario_state::untested);
    CHECK(scenario(main, "SC-1").open_notes == 1);

    const auto release = query::what_needs_testing(c, everything,
        present("release"));
    CHECK(scenario(release, "SC-1").state == scenario_state::untested);
    CHECK(scenario(release, "SC-2").state == scenario_state::failed);
    CHECK(scenario(release, "SC-1").open_notes == 0);
    CHECK(release.stories[0].open_notes == 0);
    CHECK(release.stories[0].campaign != main.stories[0].campaign);
}

TEST_CASE("open notes are counted per scenario and per campaign",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));
    add_note(c, "main", "STORY-1", "SC-1");
    add_note(c, "main", "STORY-1", "SC-1");
    add_note(c, "main", "STORY-1", "SC-1", "addressed");
    add_note(c, "main", "STORY-1", "SC-2");
    add_note(c, "main", "STORY-1", std::nullopt);
    add_note(c, "main", "STORY-1", std::nullopt, "addressed");

    const auto r = query::what_needs_testing(c, everything, present());
    CHECK(r.stories[0].open_notes == 4);
    CHECK(scenario(r, "SC-1").open_notes == 2);
    CHECK(scenario(r, "SC-2").open_notes == 1);
    CHECK(r.stories[1].open_notes == 0);
}

TEST_CASE("an earlier sprint is asked for by id, title or directory",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));
    for (const auto* name : {"SPRINT-1", "Sprint 1", "p10"}) {
        auto r = present();
        r.sprint = name;
        const auto out = query::what_needs_testing(c, everything, r);
        CHECK(out.sprint.org_id == "SPRINT-1");
        CHECK(out.sprint.state == "DONE");
        REQUIRE(out.stories.size() == 1);
        CHECK(out.stories[0].org_id == "STORY-OLD");
        REQUIRE(out.stories[0].scenarios.size() == 1);
        CHECK(out.stories[0].scenarios[0].org_id == "SC-OLD");
    }
    auto r = present();
    r.sprint = "Sprint 9";
    CHECK_THROWS_AS(query::what_needs_testing(c, everything, r),
        query::unknown_sprint);
    CHECK_THROWS_AS(query::what_needs_testing(c, everything,
        present("nowhere")), query::unknown_environment);
}

TEST_CASE("the present sprint is the latest created of those STARTED, and "
    "there may be none", "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(sprint_page("SPRINT-A", "Sprint A", "STARTED",
            "2026-10-01")),
        docs.add(sprint_page("SPRINT-B", "Sprint B", "STARTED",
            "2026-11-01")),
        docs.add(sprint_page("SPRINT-C", "Sprint C", "DONE", "2026-12-01")),
    });
    CHECK(query::what_needs_testing(c, everything, present()).sprint.org_id ==
        "SPRINT-B");

    place(c, "quiet", {
        docs.add(sprint_page("SPRINT-C", "Sprint C", "DONE", "2026-12-01")),
    });
    CHECK_THROWS_AS(query::what_needs_testing(c, everything,
        present("quiet")), query::unknown_sprint);
}

TEST_CASE("the caller's view hides stories and scenarios",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(sprint_page("SPRINT-2", "Sprint 2", "STARTED",
            "2026-11-01")),
        docs.add(work_page("STORY-1", "story", "Public story", "SPRINT-2",
            "STARTED", "user")),
        docs.add(work_page("STORY-2", "story", "Team story", "SPRINT-2",
            "STARTED")),
        docs.add(scenario_page("SC-1", "STORY-1")),
    });
    const types::view_filter team_only{"d.type <> 'test_scenario'"};
    const auto r = query::what_needs_testing(c, team_only, present());
    REQUIRE(r.stories.size() == 2);
    CHECK(r.stories[0].scenarios.empty());

    const types::view_filter users{"d.audience = 'user' OR d.type = 'sprint'"};
    const auto u = query::what_needs_testing(c, users, present());
    REQUIRE(u.stories.size() == 1);
    CHECK(u.stories[0].org_id == "STORY-1");
}

TEST_CASE("sprint state lists each story's tasks and their states",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));
    const auto r = query::sprint_state(c, everything, present());
    CHECK(r.sprint.org_id == "SPRINT-2");
    REQUIRE(r.stories.size() == 2);
    CHECK(r.stories[0].story.org_id == "STORY-1");
    CHECK(r.stories[0].story.state == "STARTED");
    CHECK(r.stories[0].story.title == "Build the widget");
    REQUIRE(r.stories[0].tasks.size() == 2);
    CHECK(r.stories[0].tasks[0].org_id == "TASK-1");
    CHECK(r.stories[0].tasks[0].state == "DONE");
    CHECK(r.stories[0].tasks[1].org_id == "TASK-2");
    CHECK(r.stories[0].tasks[1].state == "STARTED");
    CHECK(r.stories[1].story.state == "BACKLOG");
    CHECK(r.stories[1].tasks.empty());

    auto earlier = present();
    earlier.sprint = "Sprint 1";
    const auto old = query::sprint_state(c, everything, earlier);
    REQUIRE(old.stories.size() == 1);
    CHECK(old.stories[0].story.org_id == "STORY-OLD");
    CHECK(old.stories[0].tasks.empty());
}

namespace {

void place_at(io::connection& c, const std::string& environment,
    const std::vector<std::pair<std::string, types::corpus_document>>& pages) {
    std::vector<types::corpus_document> docs;
    std::vector<types::placement> placed;
    for (const auto& [path, doc] : pages) {
        docs.push_back(doc);
        placed.push_back({path, doc.hash});
    }
    io::write_environment(c, worktree(environment), docs, placed);
}

std::vector<types::corpus_document> dated_corpus(documents& docs) {
    return {
        docs.add(":PROPERTIES:\n:ID: SPRINT-3\n:END:\n#+title: Sprint 3\n"
            "#+type: sprint\n#+created: 2026-11-01\n#+start_date: 2026-11-01\n"
            "#+end_date: 2026-11-14\n\nThis page documents a sprint.\n\n"
            "* Status\n\n| Field | Value |\n|-------+-------|\n"
            "| State | STARTED |\n\n* Stories\n\n"
            "| Story | State | Start | End | Description |\n"
            "|-------+-------+-------+-----+-------------|\n"
            "| [[id:STORY-3][Dated]] | STARTED | 2026-11-02 |  | Dated. |\n"),
        docs.add(":PROPERTIES:\n:ID: STORY-3\n:END:\n#+title: Dated\n"
            "#+type: story\n\nThis page documents a story in "
            "[[id:SPRINT-3][Sprint 3]].\n\n* Status\n\n| Field | Value |\n"
            "|-------+-------|\n| State | STARTED |\n\n* Tasks\n\n"
            "| Task | State | Start | End | Description |\n"
            "|------+-------+-------+-----+-------------|\n"
            "| [[id:task-3][Paint]] | DONE | 2026-11-03 | 2026-11-05 | P. |\n"),
        docs.add(":PROPERTIES:\n:ID: TASK-3\n:END:\n#+title: Paint\n"
            "#+type: task\n#+branch: feature/paint\n#+pr: 12\n#+blocked_on:\n\n"
            "This page documents a task in [[id:STORY-3][Dated]].\n\n"
            "* Status\n\n| Field | Value |\n|-------+-------|\n"
            "| State | DONE |\n"),
        docs.add(work_page("TASK-4", "task", "Oil", "STORY-3", "BLOCKED")),
    };
}

types::work_item_request item(std::string id,
    std::string environment = "main") {
    return {std::move(environment), std::move(id)};
}

}

TEST_CASE("a sprint carries its dates, and a work item its branch, pull "
    "request and the dates of its row in its parent's table",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", dated_corpus(docs));
    const auto r = query::sprint_state(c, everything, present());
    CHECK(r.sprint.start_date == "2026-11-01");
    CHECK(r.sprint.end_date == "2026-11-14");
    REQUIRE(r.stories.size() == 1);
    const auto& story = r.stories[0].story;
    CHECK(story.start_date == "2026-11-02");
    CHECK(story.end_date.empty());
    REQUIRE(r.stories[0].tasks.size() == 2);
    const auto& paint = r.stories[0].tasks[0];
    CHECK(paint.org_id == "TASK-3");
    CHECK(paint.branch == "feature/paint");
    CHECK(paint.pr == "12");
    CHECK(paint.blocked_on.empty());
    CHECK(paint.start_date == "2026-11-03");
    CHECK(paint.end_date == "2026-11-05");
    const auto& oil = r.stories[0].tasks[1];
    CHECK(oil.org_id == "TASK-4");
    CHECK(oil.start_date.empty());
    CHECK(oil.end_date.empty());
    CHECK(oil.branch.empty());

    CHECK(query::what_needs_testing(c, everything, present()).sprint.end_date ==
        "2026-11-14");
}

TEST_CASE("a work item is its story with its tasks and the sprint the "
    "story names", "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", sprint_corpus(docs));

    const auto story = query::work_item(c, everything, item("STORY-1"));
    REQUIRE(story);
    REQUIRE(story->sprint);
    CHECK(story->sprint->org_id == "SPRINT-2");
    CHECK(story->story.story.org_id == "STORY-1");
    REQUIRE(story->story.tasks.size() == 2);
    CHECK(story->story.tasks[1].state == "STARTED");

    const auto task = query::work_item(c, everything, item("TASK-2"));
    REQUIRE(task);
    CHECK(task->story.story.org_id == "STORY-1");
    CHECK(task->sprint->org_id == "SPRINT-2");

    const auto old = query::work_item(c, everything, item("STORY-OLD"));
    REQUIRE(old);
    CHECK(old->sprint->org_id == "SPRINT-1");
    CHECK(old->sprint->state == "DONE");

    CHECK_FALSE(query::work_item(c, everything, item("SPRINT-2")));
    CHECK_FALSE(query::work_item(c, everything, item("SC-1")));
    CHECK_FALSE(query::work_item(c, everything, item("NOTHING")));
    CHECK_THROWS_AS(
        query::work_item(c, everything, item("STORY-1", "nowhere")),
        query::unknown_environment);

    const types::view_filter no_tasks{"d.type <> 'task'"};
    CHECK_FALSE(query::work_item(c, no_tasks, item("TASK-1")));
    const auto bare = query::work_item(c, no_tasks, item("STORY-1"));
    REQUIRE(bare);
    CHECK(bare->story.tasks.empty());
    const types::view_filter no_sprints{"d.type <> 'sprint'"};
    const auto unplanned = query::work_item(c, no_sprints, item("STORY-1"));
    REQUIRE(unplanned);
    CHECK_FALSE(unplanned->sprint);
}

TEST_CASE("a work item's dates come only from date cells of its row in "
    "its parent's Stories or Tasks section", "[query][testing]") {
    auto c = fresh();
    documents docs;
    const std::string decoy = "* Notes\n\n"
        "| [[id:STORY-5][Painted]] | slipped | because it slipped | soon | |\n"
        "| [[id:TASK-5][Paint]] | slipped | because it slipped | soon | |\n"
        "| [[id:TASK-6][Fence]] | slipped | because it slipped | soon | |\n\n";
    place(c, "main", {
        docs.add(":PROPERTIES:\n:ID: SPRINT-5\n:END:\n#+title: Sprint 5\n"
            "#+type: sprint\n\nThis page documents a sprint.\n\n* Status\n\n"
            "| Field | Value |\n|-------+-------|\n| State | STARTED |\n\n" +
            decoy + "* Stories\n\n| Story | State | Start | End | Description |\n"
            "|-------+-------+-------+-----+-------------|\n"
            "| [[id:STORY-5][Painted]] | STARTED | 2026-11-02 |  | P. |\n"
            "| [[id:STORY-6][Fenced]] | STARTED | 2026-11-04 |  | F. |\n"),
        docs.add(":PROPERTIES:\n:ID: STORY-5\n:END:\n#+title: Painted\n"
            "#+type: story\n\nThis page documents a story in "
            "[[id:SPRINT-5][Sprint 5]].\n\n" + decoy + "* Tasks\n\n"
            "| Task | State | Start | End | Description |\n"
            "|------+-------+-------+-----+-------------|\n"
            "| [[id:TASK-5][Paint]] | DONE | 2026-11-03 | 2026-11-05 | P. |\n"),
        docs.add(":PROPERTIES:\n:ID: STORY-6\n:END:\n#+title: Fenced\n"
            "#+type: story\n\nThis page documents a story in "
            "[[id:SPRINT-5][Sprint 5]].\n\n* Tasks\n\n"
            "| Task | State | Description |\n|------+-------+-------------|\n"
            "| [[id:TASK-6][Fence]] | DONE | Paint the fence |\n\n"
            "* Later\n\n"
            "| [[id:TASK-6][Fence]] | DONE | 2026-11-07 | 2026-11-08 | F. |\n"),
        docs.add(work_page("TASK-5", "task", "Paint", "STORY-5", "DONE")),
        docs.add(work_page("TASK-6", "task", "Fence", "STORY-6", "DONE")),
    });
    const auto r = query::sprint_state(c, everything, present());
    REQUIRE(r.stories.size() == 2);
    CHECK(r.stories[0].story.start_date == "2026-11-02");
    CHECK(r.stories[0].story.end_date.empty());
    REQUIRE(r.stories[0].tasks.size() == 1);
    CHECK(r.stories[0].tasks[0].start_date == "2026-11-03");
    CHECK(r.stories[0].tasks[0].end_date == "2026-11-05");
    CHECK(r.stories[1].story.start_date == "2026-11-04");
    REQUIRE(r.stories[1].tasks.size() == 1);
    CHECK(r.stories[1].tasks[0].start_date.empty());
    CHECK(r.stories[1].tasks[0].end_date.empty());
}

TEST_CASE("a story's dates come from its row under a ** group of the "
    "sprint's Stories, as ORE Studio's sprint pages keep them, and not from "
    "a deeper heading", "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(":PROPERTIES:\n:ID: SPRINT-G\n:END:\n#+title: Sprint G\n"
            "#+type: sprint\n\nThis page documents a sprint.\n\n* Status\n\n"
            "| Field | Value |\n|-------+-------|\n| State | STARTED |\n\n"
            "* Stories\n\n** Product\n\n"
            "| Story | State | Start | End | Description |\n"
            "|-------+-------+-------+-----+-------------|\n"
            "| [[id:STORY-G1][Built]] | DONE | 2026-11-02 | 2026-11-06 | B. |\n\n"
            "*** Detail\n\n"
            "| [[id:STORY-G2][Shipped]] | DONE | 2026-11-03 | 2026-11-07 | S. |\n\n"
            "** Infrastructure\n\n"
            "| Story | State | Start | End | Description |\n"
            "|-------+-------+-------+-----+-------------|\n"
            "| [[id:STORY-G2][Shipped]] | STARTED | 2026-11-04 |  | S. |\n\n"
            "* Release Notes\n\n"
            "| [[id:STORY-G3][Noted]] | DONE | 2026-11-05 | 2026-11-08 | N. |\n"),
        docs.add(work_page("STORY-G1", "story", "Built", "SPRINT-G", "DONE")),
        docs.add(work_page("STORY-G2", "story", "Shipped", "SPRINT-G",
            "STARTED")),
        docs.add(work_page("STORY-G3", "story", "Noted", "SPRINT-G", "DONE")),
    });
    const auto r = query::sprint_state(c, everything, present());
    std::vector<std::string> dates;
    for (const auto& st : r.stories)
        dates.push_back(st.story.org_id + " " + st.story.start_date + " " +
            st.story.end_date);
    std::ranges::sort(dates);
    CHECK(dates == std::vector<std::string>{
        "STORY-G1 2026-11-02 2026-11-06", "STORY-G2 2026-11-04 ",
        "STORY-G3  "});
}

TEST_CASE("a task linking a story outside any sprint before its sprint's "
    "story is that story's, on the board and as a work item",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    auto pages = sprint_corpus(docs);
    pages.push_back(docs.add(":PROPERTIES:\n:ID: STORY-NS\n:END:\n"
        "#+title: Unplanned\n#+type: story\n\nThis page documents a story.\n"));
    pages.push_back(docs.add(":PROPERTIES:\n:ID: TASK-NS\n:END:\n"
        "#+title: Follow\n#+type: task\n\nThis task follows "
        "[[id:STORY-NS][Unplanned]], in [[id:STORY-1][Build the widget]].\n"));
    place(c, "main", pages);

    const auto board = query::sprint_state(c, everything, present());
    REQUIRE(board.stories[0].story.org_id == "STORY-1");
    REQUIRE(board.stories[0].tasks.size() == 3);
    CHECK(board.stories[0].tasks[2].org_id == "TASK-NS");

    const auto task = query::work_item(c, everything, item("TASK-NS"));
    REQUIRE(task);
    CHECK(task->story.story.org_id == "STORY-1");
    REQUIRE(task->sprint);
    CHECK(task->sprint->org_id == "SPRINT-2");
}

TEST_CASE("a story naming several sprints belongs to the STARTED one",
    "[query][testing]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(sprint_page("SPRINT-7", "Sprint 7", "STARTED", "2026-11-01")),
        docs.add(sprint_page("SPRINT-8", "Sprint 8", "BACKLOG", "2026-12-01")),
        docs.add(sprint_page("SPRINT-9", "Sprint 9", "BACKLOG", "2026-12-15")),
        docs.add(":PROPERTIES:\n:ID: STORY-7\n:END:\n#+title: Carried\n"
            "#+type: story\n\nThis story runs in [[id:SPRINT-8][Sprint 8]] "
            "and [[id:SPRINT-7][Sprint 7]].\n"),
        docs.add(":PROPERTIES:\n:ID: STORY-8\n:END:\n#+title: Planned\n"
            "#+type: story\n\nThis story runs in [[id:SPRINT-8][Sprint 8]] "
            "and [[id:SPRINT-9][Sprint 9]].\n"),
    });
    const auto carried = query::work_item(c, everything, item("STORY-7"));
    REQUIRE(carried);
    REQUIRE(carried->sprint);
    CHECK(carried->sprint->org_id == "SPRINT-7");
    const auto planned = query::work_item(c, everything, item("STORY-8"));
    REQUIRE(planned);
    REQUIRE(planned->sprint);
    CHECK(planned->sprint->org_id == "SPRINT-9");
}

TEST_CASE("the backlog is its four buckets' captures and stories, last "
    "updated first", "[query][testing]") {
    auto c = fresh();
    documents docs;
    const auto capture = [&](std::string id, std::string updated) {
        return docs.add(":PROPERTIES:\n:ID: " + id + "\n:END:\n#+title: " +
            id + "\n#+type: capture\n#+description: About " + id +
            ".\n#+updated: " + updated + "\n\nA capture.\n");
    };
    const std::string root = "doc/agile/product_backlog/";
    place_at(c, "main", {
        {root + "inbox/old.org", capture("CAP-OLD", "2026-10-01")},
        {root + "inbox/new.org", capture("CAP-NEW", "2026-11-01")},
        {root + "deferred/later.org", capture("CAP-LATER", "2026-09-01")},
        {root + "inbox/big/story.org", docs.add(":PROPERTIES:\n:ID: BIG\n"
            ":END:\n#+title: Big\n#+type: story\n#+updated: 2026-10-15\n\n"
            "A story.\n")},
        {root + "inbox/big/task_one.org",
            docs.add(work_page("BIG-1", "task", "One", "BIG", "BACKLOG"))},
        {root + "inbox/big/task_two.org",
            docs.add(work_page("BIG-2", "task", "Two", "BIG", "BACKLOG"))},
        {root + "inbox/big/notes.org", capture("CAP-DEEP", "2026-11-02")},
        {root + "inbox.org", docs.add(":PROPERTIES:\n:ID: INBOX\n:END:\n"
            "#+title: Inbox\n#+type: capture\n\nThe index.\n")},
        {root + "someday/odd.org", capture("CAP-ODD", "2026-11-03")},
        {"doc/elsewhere/stray.org", capture("CAP-STRAY", "2026-11-04")},
    });
    const auto r = query::backlog(c, everything, {"main"});
    REQUIRE(r.buckets.size() == 4);
    CHECK(r.buckets[0].name == "inbox");
    CHECK(r.buckets[1].name == "next");
    CHECK(r.buckets[2].name == "deferred");
    CHECK(r.buckets[3].name == "discarded");
    const auto& inbox = r.buckets[0].items;
    REQUIRE(inbox.size() == 3);
    CHECK(inbox[0].org_id == "CAP-NEW");
    CHECK(inbox[0].description == "About CAP-NEW.");
    CHECK(inbox[0].tasks == 0);
    CHECK(inbox[1].org_id == "BIG");
    CHECK(inbox[1].type == "story");
    CHECK(inbox[1].tasks == 2);
    CHECK(inbox[2].org_id == "CAP-OLD");
    CHECK(r.buckets[1].items.empty());
    REQUIRE(r.buckets[2].items.size() == 1);
    CHECK(r.buckets[2].items[0].path == root + "deferred/later.org");
    CHECK(r.buckets[3].items.empty());

    const types::view_filter no_tasks{"d.type <> 'task'"};
    CHECK(query::backlog(c, no_tasks, {"main"}).buckets[0].items[1].tasks == 0);
    CHECK_THROWS_AS(query::backlog(c, everything, {"nowhere"}),
        query::unknown_environment);
}

TEST_CASE("each scenario state has its name", "[query][testing]") {
    CHECK(types::to_string(scenario_state::untested) == "untested");
    CHECK(types::to_string(scenario_state::failed) == "failed");
    CHECK(types::to_string(scenario_state::passed) == "passed");
    CHECK(types::to_string(scenario_state::changed) == "changed");
}

namespace {

std::string dated_sprint(std::string_view id, std::string_view title,
    std::string_view state, std::string_view created, std::string_view start,
    std::string_view end) {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n#+title: " +
        std::string(title) + "\n#+type: sprint\n#+created: " +
        std::string(created) + "\n#+start_date: " + std::string(start) +
        "\n#+end_date: " + std::string(end) +
        "\n\nThis page documents a sprint.\n\n* Status\n\n"
        "| Field | Value |\n|-------+-------|\n| State | " +
        std::string(state) + " |\n";
}

std::string story_with_tasks(std::string_view id, std::string_view sprint,
    std::string_view state, std::string_view rows) {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n#+title: " +
        "Story: " + std::string(id) + "\n#+type: story\n\n"
        "This page documents a story in [[id:" + std::string(sprint) +
        "][its sprint]].\n\n* Status\n\n| Field | Value |\n|-------+-------|\n"
        "| State | " + std::string(state) + " |\n\n* Tasks\n\n"
        "| Task | State | Start | End | Description |\n"
        "|------+-------+-------+-----+-------------|\n" + std::string(rows) +
        "\n* Notes\n\n| Task | State | Start | End |\n|---|---|---|---|\n"
        "| [[id:T1][One]] | DONE | 2026-11-01 | 2026-11-01 |\n";
}

std::string day_after(int days) {
    const auto today = std::chrono::floor<std::chrono::days>(
        std::chrono::system_clock::now());
    return std::format("{:%F}", today + std::chrono::days(days));
}

}

TEST_CASE("the charts read the End dates of the story tables' DONE rows, "
    "the states of the task pages, and name where the two disagree",
    "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(dated_sprint("OLD", "Sprint 1", "DONE", "2026-10-01",
            "2026-10-01", "2026-10-14")),
        docs.add(story_with_tasks("STORY-B", "OLD", "DONE", "")),
        docs.add(story_with_tasks("STORY-C", "OLD", "STARTED", "")),
        docs.add(dated_sprint("NOW", "Sprint 2", "STARTED", "2026-11-01",
            "2026-11-01", "2026-11-05")),
        docs.add(story_with_tasks("STORY-A", "NOW", "DONE",
            "| [[id:T1][One]] | DONE | 2026-11-02 | 2026-11-02 | |\n"
            "| [[id:t2][Two]] | done | 2026-11-01 | 2026-11-04 | |\n"
            "| [[id:T3][Three]] | DONE | 2026-10-20 | 2026-10-30 | |\n"
            "| [[id:T4][Four]] | DONE | 2026-11-01 | | |\n"
            "| [[id:T5][Five]] | STARTED | 2026-11-01 | | |\n"
            "| [[id:GHOST][Ghost]] | DONE | 2026-11-01 | 2026-11-02 | |\n"
            "| [[id:T8][Eight]] | DONE | 2026-11-01 | 2026-02-30 | |\n"
            "| Sweep | BACKLOG | | | |\n"
            "|  |  |  |  |  |\n")),
        docs.add(work_page("T1", "task", "Task: One", "STORY-A", "DONE")),
        docs.add(work_page("T2", "task", "Task: Two", "STORY-A", "DONE")),
        docs.add(work_page("T3", "task", "Task: Three", "STORY-A", "DONE")),
        docs.add(work_page("T4", "task", "Task: Four", "STORY-A", "DONE")),
        docs.add(work_page("T5", "task", "Task: Five", "STORY-A", "BLOCKED")),
        docs.add(work_page("T6", "task", "Task: Six", "STORY-A", "BACKLOG")),
        docs.add(work_page("T7", "task", "Task: Seven", "STORY-A", "WAITING")),
        docs.add(work_page("T8", "task", "Task: Eight", "STORY-A", "DONE")),
    });
    const auto r = query::sprint_charts(c, everything, present());
    CHECK(r.sprint.org_id == "NOW");
    CHECK(r.today == day_after(0));

    REQUIRE(r.velocity.size() == 2);
    CHECK(r.velocity[0].title == "Sprint 1");
    CHECK(r.velocity[0].done == 1);
    CHECK(r.velocity[1].org_id == "NOW");
    CHECK(r.velocity[1].done == 1);

    REQUIRE(r.burnup.size() == 2);
    CHECK(r.burnup[0].date == "2026-11-02");
    CHECK(r.burnup[0].done == 2);
    CHECK(r.burnup[1].date == "2026-11-04");
    CHECK(r.burnup[1].done == 3);

    REQUIRE(r.per_day.size() == 5);
    CHECK(r.per_day[0].date == "2026-11-01");
    CHECK(r.per_day[0].day == 1);
    CHECK(r.per_day[4].date == "2026-11-05");
    CHECK(r.per_day[4].day == 5);
    std::vector<std::uint64_t> done;
    for (const auto& d : r.per_day) {
        done.push_back(d.done);
        CHECK_FALSE(d.future);
    }
    CHECK(done == std::vector<std::uint64_t>{0, 2, 0, 1, 0});

    CHECK(r.scope == 8);
    REQUIRE(r.by_state.size() == 4);
    CHECK(r.by_state[0].state == "BACKLOG");
    CHECK(r.by_state[0].count == 1);
    CHECK(r.by_state[1].state == "BLOCKED");
    CHECK(r.by_state[2].state == "DONE");
    CHECK(r.by_state[2].count == 5);
    CHECK(r.by_state[3].state == "UNKNOWN");
    CHECK(r.by_state[3].count == 1);

    using enum types::disagreement_kind;
    std::vector<std::string> named;
    for (const auto& d : r.disagreements)
        named.push_back(std::string(types::to_string(d.kind)) + " " +
            d.task_id + " " + d.task + " " + d.row_state + "/" +
            d.document_state);
    CHECK(named == std::vector<std::string>{
        "row_without_document GHOST Ghost DONE/",
        "row_without_document  Sweep BACKLOG/",
        "document_without_row T6 Task: Six /BACKLOG",
        "document_without_row T7 Task: Seven /WAITING",
        "done_without_end_date T4 Task: Four DONE/DONE",
        "done_without_end_date T8 Task: Eight DONE/DONE",
        "done_before_start T3 Task: Three DONE/DONE",
        "row_state_differs T5 Task: Five STARTED/BLOCKED"});
    CHECK(r.disagreements.front().story_id == "STORY-A");
    CHECK(r.disagreements.front().story == "Story: STORY-A");
}

TEST_CASE("a day after today is future, and a sprint with no end date runs "
    "to today", "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(dated_sprint("ENDS", "Ends", "STARTED", "2026-11-02",
            day_after(-2), day_after(2))),
        docs.add(dated_sprint("OPEN", "Open", "STARTED", "2026-11-01",
            day_after(-1), "")),
        docs.add(dated_sprint("NONE", "None", "STARTED", "2026-10-01", "", "")),
    });
    const auto ends = query::sprint_charts(c, everything, present());
    REQUIRE(ends.per_day.size() == 5);
    CHECK_FALSE(ends.per_day[2].future);
    CHECK(ends.per_day[2].date == ends.today);
    CHECK(ends.per_day[3].future);
    CHECK(ends.per_day[4].future);
    CHECK(ends.burnup.empty());
    CHECK(ends.scope == 0);
    CHECK(ends.by_state.empty());

    auto open = present();
    open.sprint = "Open";
    const auto to_today = query::sprint_charts(c, everything, open);
    REQUIRE(to_today.per_day.size() == 2);
    CHECK(to_today.per_day[1].date == to_today.today);

    CHECK_FALSE(ends.per_day_truncated);
    CHECK_FALSE(to_today.per_day_truncated);

    auto none = present();
    none.sprint = "NONE";
    CHECK(query::sprint_charts(c, everything, none).per_day.empty());
    auto missing = present();
    missing.sprint = "Sprint 9";
    CHECK_THROWS_AS(query::sprint_charts(c, everything, missing),
        query::unknown_sprint);
}

TEST_CASE("a sprint longer than 366 days shows its most recent 366 days "
    "up to today or its end, and the answer says they stop",
    "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(dated_sprint("TYPO", "Typo", "STARTED", "2026-11-01",
            "1026-11-01", "")),
        docs.add(story_with_tasks("STORY-T", "TYPO", "STARTED",
            "| [[id:T1][One]] | DONE | 2026-11-02 | 2026-11-02 | |\n")),
        docs.add(work_page("T1", "task", "Task: One", "STORY-T", "DONE")),
        docs.add(dated_sprint("LONG", "Long", "STARTED", "2026-10-01",
            day_after(-500), day_after(500))),
        docs.add(dated_sprint("PAST", "Past", "DONE", "2026-09-01",
            "2020-01-01", "2022-12-31")),
        docs.add(dated_sprint("AHEAD", "Ahead", "STARTED", "2026-09-15",
            day_after(-10), day_after(700))),
    });
    const auto r = query::sprint_charts(c, everything, present());
    REQUIRE(r.per_day.size() == 366);
    CHECK(r.per_day.back().date == r.today);
    CHECK(r.per_day.front().date == day_after(-365));
    CHECK(r.per_day.front().day + 365 == r.per_day.back().day);
    CHECK(r.per_day.back().day > 365000);
    CHECK(r.per_day_truncated);
    REQUIRE(r.burnup.size() == 1);
    CHECK(r.burnup[0].date == "2026-11-02");

    const auto charts_of = [&](std::string title) {
        auto request = present();
        request.sprint = std::move(title);
        return query::sprint_charts(c, everything, request);
    };
    const auto long_one = charts_of("Long");
    REQUIRE(long_one.per_day.size() == 366);
    CHECK(long_one.per_day.back().date == long_one.today);
    CHECK(long_one.per_day.back().day == 501);
    CHECK(long_one.per_day_truncated);

    const auto past = charts_of("Past");
    REQUIRE(past.per_day.size() == 366);
    CHECK(past.per_day.back().date == "2022-12-31");
    CHECK(past.per_day.front().date == "2021-12-31");
    CHECK(past.per_day_truncated);

    const auto ahead = charts_of("Ahead");
    REQUIRE(ahead.per_day.size() == 366);
    CHECK(ahead.per_day.front().day == 1);
    CHECK(ahead.per_day.front().date == day_after(-10));
    CHECK(ahead.per_day_truncated);
}

TEST_CASE("each table of a story's Tasks section drops its own header, a "
    "table under a sub-heading is not the section's, and a task with rows "
    "in two stories is counted once", "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    const std::string story_page = ":PROPERTIES:\n:ID: STORY-A\n:END:\n"
        "#+title: Story: STORY-A\n#+type: story\n\nThis page documents a "
        "story in [[id:NOW][its sprint]].\n\n* Tasks\n\n"
        "| Task | State | Start | End | Description |\n"
        "|------+-------+-------+-----+-------------|\n"
        "| [[id:T1][One]] | DONE | 2026-11-01 | 2026-11-02 | |\n"
        "| [[id:T1][One again]] | DONE | 2026-11-01 | 2026-11-01 | |\n\n"
        "| Task | State | Start | End | Description |\n"
        "|------+-------+-------+-----+-------------|\n\n"
        "Later work:\n\n"
        "| Task | STATE | Start | End | Description |\n"
        "|------+-------+-------+-----+-------------|\n"
        "| [[id:T2][Two]] | DONE | 2026-11-01 | 2026-11-03 | |\n"
        "|------+-------+-------+-----+-------------|\n"
        "| [[id:T3][Three]] | DONE | 2026-11-01 | 2026-11-03 | |\n\n"
        "** Follow-ups\n\n"
        "| [[id:T4][Four]] | DONE | 2026-11-01 | 2026-11-04 | |\n";
    place(c, "main", {
        docs.add(dated_sprint("NOW", "Sprint 2", "STARTED", "2026-11-01",
            "2026-11-01", "2026-11-05")),
        docs.add(story_page),
        docs.add(story_with_tasks("STORY-B", "NOW", "STARTED",
            "| [[id:T2][Two]] | DONE | 2026-11-01 | 2026-11-04 | |\n")),
        docs.add(work_page("T1", "task", "Task: One", "STORY-A", "DONE")),
        docs.add(work_page("T2", "task", "Task: Two", "STORY-A", "DONE")),
        docs.add(work_page("T3", "task", "Task: Three", "STORY-A", "DONE")),
        docs.add(work_page("T4", "task", "Task: Four", "STORY-A", "DONE")),
    });
    const auto r = query::sprint_charts(c, everything, present());
    std::vector<std::string> named;
    for (const auto& d : r.disagreements)
        named.push_back(std::string(types::to_string(d.kind)) + " " +
            d.task_id + " " + d.row_state + "/" + d.document_state);
    CHECK(named == std::vector<std::string>{
        "document_without_row T4 /DONE"});

    REQUIRE(r.burnup.size() == 2);
    CHECK(r.burnup[0].date == "2026-11-02");
    CHECK(r.burnup[0].done == 1);
    CHECK(r.burnup[1].date == "2026-11-03");
    CHECK(r.burnup[1].done == 3);

    const auto board = query::sprint_state(c, everything, present());
    const auto story = std::ranges::find_if(board.stories,
        [](const auto& s) { return s.story.org_id == "STORY-A"; });
    REQUIRE(story != board.stories.end());
    const auto four = std::ranges::find_if(story->tasks,
        [](const auto& t) { return t.org_id == "T4"; });
    REQUIRE(four != story->tasks.end());
    CHECK(four->end_date.empty());
    const auto one = std::ranges::find_if(story->tasks,
        [](const auto& t) { return t.org_id == "T1"; });
    REQUIRE(one != story->tasks.end());
    CHECK(one->end_date == "2026-11-02");
}

TEST_CASE("the board and the charts read a Tasks heading with a TODO "
    "keyword, tags or another case, and CRLF line ends, and take only "
    "calendar days as dates", "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    const auto story = [](std::string_view id, std::string_view heading,
                           std::string_view task, std::string_view end,
                           bool crlf) {
        std::string out = ":PROPERTIES:\n:ID: " + std::string(id) +
            "\n:END:\n#+title: Story: " + std::string(id) +
            "\n#+type: story\n\nThis page documents a story in "
            "[[id:NOW][its sprint]].\n\n" + std::string(heading) + "\n\n"
            "| Task | State | Start | End | Description |\n"
            "|------+-------+-------+-----+-------------|\n"
            "| [[id:" + std::string(task) + "][" + std::string(task) +
            "]] | DONE | 2026-11-01 | " + std::string(end) + " | |\n";
        if (!crlf)
            return out;
        std::string crlf_out;
        for (const char ch : out)
            crlf_out += ch == '\n' ? std::string("\r\n") : std::string(1, ch);
        return crlf_out;
    };
    place(c, "main", {
        docs.add(dated_sprint("NOW", "Sprint 2", "STARTED", "2026-11-01",
            "2026-11-01", "2026-11-05")),
        docs.add(story("S-TAG", "* Tasks :work:", "T1", "2026-11-02", false)),
        docs.add(story("S-TODO", "* TODO Tasks", "T2", "2026-11-02", false)),
        docs.add(story("S-CASE", "* tasks", "T3", "2026-11-02", false)),
        docs.add(story("S-CRLF", "* Tasks", "T4", "2026-11-02", true)),
        docs.add(story("S-BAD", "* Tasks", "T5", "2026-02-30", false)),
        docs.add(work_page("T1", "task", "Task: T1", "S-TAG", "DONE")),
        docs.add(work_page("T2", "task", "Task: T2", "S-TODO", "DONE")),
        docs.add(work_page("T3", "task", "Task: T3", "S-CASE", "DONE")),
        docs.add(work_page("T4", "task", "Task: T4", "S-CRLF", "DONE")),
        docs.add(work_page("T5", "task", "Task: T5", "S-BAD", "DONE")),
    });
    const auto board = query::sprint_state(c, everything, present());
    std::vector<std::string> ends;
    for (const auto& st : board.stories)
        for (const auto& t : st.tasks)
            ends.push_back(t.org_id + " " + t.end_date);
    std::ranges::sort(ends);
    CHECK(ends == std::vector<std::string>{"T1 2026-11-02", "T2 2026-11-02",
        "T3 2026-11-02", "T4 2026-11-02", "T5 "});

    const auto r = query::sprint_charts(c, everything, present());
    REQUIRE(r.burnup.size() == 1);
    CHECK(r.burnup[0].done == 4);
    REQUIRE(r.disagreements.size() == 1);
    CHECK(r.disagreements[0].kind ==
        types::disagreement_kind::done_without_end_date);
    CHECK(r.disagreements[0].task_id == "T5");
}

TEST_CASE("a task whose only row is in another story's table is named on "
    "both sides: a row with no page, and a page with no row",
    "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add(dated_sprint("NOW", "Sprint 2", "STARTED", "2026-11-01",
            "2026-11-01", "2026-11-05")),
        docs.add(story_with_tasks("STORY-A", "NOW", "STARTED", "")),
        docs.add(story_with_tasks("STORY-B", "NOW", "STARTED",
            "| [[id:T9][Nine]] | DONE | 2026-11-01 | 2026-11-02 | |\n")),
        docs.add(work_page("T9", "task", "Task: Nine", "STORY-A", "DONE")),
    });
    const auto r = query::sprint_charts(c, everything, present());
    std::vector<std::string> named;
    for (const auto& d : r.disagreements)
        named.push_back(std::string(types::to_string(d.kind)) + " " +
            d.story_id + " " + d.task_id);
    CHECK(named == std::vector<std::string>{
        "row_without_document STORY-B T9",
        "document_without_row STORY-A T9"});
    REQUIRE(r.burnup.size() == 1);
    CHECK(r.burnup[0].done == 1);
}

TEST_CASE("a Tasks heading's keyword is one the page's #+todo: declares, "
    "or TODO or DONE, so * Done tasks is not the Tasks section",
    "[query][testing][charts]") {
    auto c = fresh();
    documents docs;
    const auto story = [](std::string_view id, std::string_view todo,
                           std::string_view heading, std::string_view task) {
        return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n"
            "#+title: Story: " + std::string(id) + "\n#+type: story\n" +
            std::string(todo) + "\nThis page documents a story in "
            "[[id:NOW][its sprint]].\n\n" + std::string(heading) + "\n\n"
            "| Task | State | Start | End | Description |\n"
            "|------+-------+-------+-----+-------------|\n"
            "| [[id:" + std::string(task) + "][" + std::string(task) +
            "]] | DONE | 2026-11-01 | 2026-11-02 | |\n";
    };
    place(c, "main", {
        docs.add(dated_sprint("NOW", "Sprint 2", "STARTED", "2026-11-01",
            "2026-11-01", "2026-11-05")),
        docs.add(story("S-DECL", "#+todo: TODO STARTED(s) | DONE\n",
            "* STARTED Tasks", "T1")),
        docs.add(story("S-DONE", "", "* Done tasks", "T2")),
        docs.add(story("S-UNDECL", "", "* STARTED Tasks", "T3")),
        docs.add(story("S-LOWER", "", "* todo Tasks", "T4")),
        docs.add(work_page("T1", "task", "Task: T1", "S-DECL", "DONE")),
        docs.add(work_page("T2", "task", "Task: T2", "S-DONE", "DONE")),
        docs.add(work_page("T3", "task", "Task: T3", "S-UNDECL", "DONE")),
        docs.add(work_page("T4", "task", "Task: T4", "S-LOWER", "DONE")),
    });
    const auto board = query::sprint_state(c, everything, present());
    std::vector<std::string> ends;
    for (const auto& st : board.stories)
        for (const auto& t : st.tasks)
            ends.push_back(t.org_id + " " + t.end_date);
    std::ranges::sort(ends);
    CHECK(ends == std::vector<std::string>{"T1 2026-11-02", "T2 ", "T3 ",
        "T4 "});

    const auto r = query::sprint_charts(c, everything, present());
    REQUIRE(r.burnup.size() == 1);
    CHECK(r.burnup[0].done == 1);
}

TEST_CASE("each disagreement has its name", "[query][testing][charts]") {
    using enum types::disagreement_kind;
    CHECK(types::to_string(row_without_document) == "row_without_document");
    CHECK(types::to_string(document_without_row) == "document_without_row");
    CHECK(types::to_string(done_without_end_date) ==
        "done_without_end_date");
    CHECK(types::to_string(done_before_start) == "done_before_start");
    CHECK(types::to_string(row_state_differs) == "row_state_differs");
}
