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
#ifndef COMPASS_DB_TYPES_TESTING_HPP
#define COMPASS_DB_TYPES_TESTING_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace compass::db::types {

/**
 * @brief Where a scenario stands in an environment, from its latest
 * finished run there. Untested, failed and changed need testing; passed
 * is done.
 *
 * - untested: no run of it has finished.
 * - failed: the latest run failed or was blocked.
 * - passed: the latest run passed against the scenario's current
 *   definition.
 * - changed: the latest run passed against an earlier definition.
 */
enum class scenario_state { untested, failed, passed, changed };

/**
 * @brief The state's name as this header spells it.
 */
[[nodiscard]] std::string_view to_string(scenario_state s) noexcept;

/**
 * @brief A sprint: its :ID:, title and the State row of its Status table.
 */
struct sprint_summary {
    std::string org_id;
    std::string title;
    std::string state;
    std::string start_date;
    std::string end_date;
};

/**
 * @brief Which sprint of an environment a request is about. sprint is a
 * sprint page's :ID:, its title or the name of the directory that holds
 * it; when it is not set, the sprint is the present one, the sprint whose
 * state is STARTED, the latest created when several are.
 */
struct sprint_request {
    std::string environment;
    std::optional<std::string> sprint;
};

/**
 * @brief The latest finished run of a scenario in an environment: who ran
 * it, when it finished, its outcome (passed, failed or blocked) and
 * whether it ran the scenario's current definition.
 */
struct run_summary {
    std::int64_t id = 0;
    std::string tester;
    std::string finished_at;
    std::string outcome;
    bool current_definition = false;
};

/**
 * @brief One scenario of a story: its page, the task it verifies, its
 * state, its latest finished run when it has one and how many notes
 * naming it are open in the environment.
 */
struct scenario_status {
    std::string org_id;
    std::string title;
    std::string path;
    std::string task_id;
    scenario_state state = scenario_state::untested;
    std::optional<run_summary> latest_run;
    std::uint64_t open_notes = 0;
};

/**
 * @brief One story of the sprint and its scenarios. campaign is the id of
 * the story's campaign in the environment, once a run has opened one;
 * open_notes counts every open note of that campaign, those that name no
 * scenario included.
 */
struct story_testing {
    std::string org_id;
    std::string title;
    std::string state;
    std::string path;
    std::optional<std::int64_t> campaign;
    std::uint64_t open_notes = 0;
    std::vector<scenario_status> scenarios;
};

/**
 * @brief What needs testing in a sprint: its stories in path order, each
 * with its scenarios in path order, and when the environment was last
 * synced.
 */
struct testing_response {
    sprint_summary sprint;
    std::vector<story_testing> stories;
    std::string synced_at;
};

/**
 * @brief A story or task: its page and the State row of its Status table,
 * empty when it has none.
 */
struct work_item {
    std::string org_id;
    std::string title;
    std::string state;
    std::string path;
    std::string branch;
    std::string pr;
    std::string blocked_on;
    std::string start_date;
    std::string end_date;
};

/**
 * @brief A story of the sprint and, in path order, the tasks whose
 * preamble names it.
 */
struct story_state {
    work_item story;
    std::vector<work_item> tasks;
};

/**
 * @brief A sprint's stories in path order, with their tasks, and when the
 * environment was last synced.
 */
struct sprint_state_response {
    sprint_summary sprint;
    std::vector<story_state> stories;
    std::string synced_at;
};

struct work_item_request {
    std::string environment;
    std::string id;
};

struct work_item_response {
    std::optional<sprint_summary> sprint;
    story_state story;
    std::string synced_at;
};

struct backlog_request {
    std::string environment;
};

struct backlog_item {
    std::string org_id;
    std::string title;
    std::string type;
    std::string description;
    std::string path;
    std::string updated;
    std::uint64_t tasks = 0;
};

struct backlog_bucket {
    std::string name;
    std::vector<backlog_item> items;
};

struct backlog_response {
    std::vector<backlog_bucket> buckets;
    std::string synced_at;
};

/**
 * @brief How many stories of a sprint are DONE.
 */
struct velocity_point {
    std::string org_id;
    std::string title;
    std::uint64_t done = 0;
};

/**
 * @brief How many tasks the sprint's story tables give as DONE on or
 * before a date.
 */
struct burnup_point {
    std::string date;
    std::uint64_t done = 0;
};

/**
 * @brief The tasks the story tables give as DONE on one day of the sprint,
 * counted from one; future when the day is after today.
 */
struct day_point {
    std::string date;
    std::uint64_t day = 0;
    std::uint64_t done = 0;
    bool future = false;
};

struct state_count {
    std::string state;
    std::uint64_t count = 0;
};

/**
 * @brief Where a story's * Tasks table and its task pages disagree, so a
 * chart that reads one of them leaves the task out of the other's count.
 *
 * - row_without_document: a row names no task page of the story.
 * - document_without_row: a task page of the story has no row.
 * - done_without_end_date: a DONE row has no End date, so the burn-up
 *   cannot place it.
 * - done_before_start: a DONE row's End date is before the sprint's
 *   start, so the burn-up leaves it out.
 * - row_state_differs: the row's State is not the page's.
 */
enum class disagreement_kind {
    row_without_document,
    document_without_row,
    done_without_end_date,
    done_before_start,
    row_state_differs
};

[[nodiscard]] std::string_view to_string(disagreement_kind k) noexcept;

/**
 * @brief One task the two sources disagree on: its story, the task's
 * :ID: and title (the row's text when it has no page), the row's State
 * and the page's, each empty when there is none.
 */
struct disagreement {
    disagreement_kind kind = disagreement_kind::row_without_document;
    std::string story_id;
    std::string story;
    std::string task_id;
    std::string task;
    std::string row_state;
    std::string document_state;
};

/**
 * @brief The four sprint charts of a sprint, computed from what sync
 * stored when asked, as ORE Studio's agile-charts.ts defines them: the
 * burn-up and the days read the End dates of the DONE rows of each
 * story's * Tasks table, on or after the sprint's start; the scope and
 * the states read the task pages. today is the day in UTC. per_day holds
 * at most 366 days, the most recent up to today or the sprint's end;
 * per_day_truncated says the sprint runs longer than them.
 */
struct sprint_charts_response {
    sprint_summary sprint;
    std::string today;
    std::vector<velocity_point> velocity;
    std::vector<burnup_point> burnup;
    std::uint64_t scope = 0;
    std::vector<day_point> per_day;
    bool per_day_truncated = false;
    std::vector<state_count> by_state;
    std::vector<disagreement> disagreements;
    std::string synced_at;
};

}

#endif
