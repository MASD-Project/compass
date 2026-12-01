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
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_protocol.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_HTTP_MESSAGES_TESTING_QUERIES_PROTOCOL_HPP
#define COMPASS_HTTP_MESSAGES_TESTING_QUERIES_PROTOCOL_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "compass.db/codec/base64.hpp"
#include "compass.db/codec/text_form.hpp"
#include "compass.db/codec/wire_fields.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"

namespace compass::http::messages {

#ifndef COMPASS_HTTP_MESSAGES_DISAGREEMENT_KIND_ENUM
/**
 * @brief The values :values: lists for disagreement_kind.
 */
enum class disagreement_kind { row_without_document, document_without_row, done_without_end_date, done_before_start, row_state_differs };

/**
 * @brief Each value of disagreement_kind as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(disagreement_kind v) {
    switch (v) {
    case disagreement_kind::row_without_document: return "row_without_document";
    case disagreement_kind::document_without_row: return "document_without_row";
    case disagreement_kind::done_without_end_date: return "done_without_end_date";
    case disagreement_kind::done_before_start: return "done_before_start";
    case disagreement_kind::row_state_differs: return "row_state_differs";
    }
    throw std::invalid_argument("Not a disagreement_kind: the value is not one of row_without_document, document_without_row, done_without_end_date, done_before_start, row_state_differs");
}

/**
 * @brief The disagreement_kind @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<disagreement_kind> disagreement_kind_of(
    std::string_view text) noexcept {
    if (text == "row_without_document")
        return disagreement_kind::row_without_document;
    if (text == "document_without_row")
        return disagreement_kind::document_without_row;
    if (text == "done_without_end_date")
        return disagreement_kind::done_without_end_date;
    if (text == "done_before_start")
        return disagreement_kind::done_before_start;
    if (text == "row_state_differs")
        return disagreement_kind::row_state_differs;
    return std::nullopt;
}
#endif

#ifndef COMPASS_HTTP_MESSAGES_RUN_OUTCOME_ENUM
/**
 * @brief The values :values: lists for run_outcome.
 */
enum class run_outcome { passed, failed, blocked };

/**
 * @brief Each value of run_outcome as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(run_outcome v) {
    switch (v) {
    case run_outcome::passed: return "passed";
    case run_outcome::failed: return "failed";
    case run_outcome::blocked: return "blocked";
    }
    throw std::invalid_argument("Not a run_outcome: the value is not one of passed, failed, blocked");
}

/**
 * @brief The run_outcome @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<run_outcome> run_outcome_of(
    std::string_view text) noexcept {
    if (text == "passed")
        return run_outcome::passed;
    if (text == "failed")
        return run_outcome::failed;
    if (text == "blocked")
        return run_outcome::blocked;
    return std::nullopt;
}
#endif

#ifndef COMPASS_HTTP_MESSAGES_SCENARIO_STATE_ENUM
/**
 * @brief The values :values: lists for scenario_state.
 */
enum class scenario_state { untested, failed, passed, changed };

/**
 * @brief Each value of scenario_state as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(scenario_state v) {
    switch (v) {
    case scenario_state::untested: return "untested";
    case scenario_state::failed: return "failed";
    case scenario_state::passed: return "passed";
    case scenario_state::changed: return "changed";
    }
    throw std::invalid_argument("Not a scenario_state: the value is not one of untested, failed, passed, changed");
}

/**
 * @brief The scenario_state @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<scenario_state> scenario_state_of(
    std::string_view text) noexcept {
    if (text == "untested")
        return scenario_state::untested;
    if (text == "failed")
        return scenario_state::failed;
    if (text == "passed")
        return scenario_state::passed;
    if (text == "changed")
        return scenario_state::changed;
    return std::nullopt;
}
#endif

#ifndef COMPASS_HTTP_MESSAGES_STEP_OUTCOME_ENUM
/**
 * @brief The values :values: lists for step_outcome.
 */
enum class step_outcome { pass, fail, blocked, skipped };

/**
 * @brief Each value of step_outcome as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(step_outcome v) {
    switch (v) {
    case step_outcome::pass: return "pass";
    case step_outcome::fail: return "fail";
    case step_outcome::blocked: return "blocked";
    case step_outcome::skipped: return "skipped";
    }
    throw std::invalid_argument("Not a step_outcome: the value is not one of pass, fail, blocked, skipped");
}

/**
 * @brief The step_outcome @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<step_outcome> step_outcome_of(
    std::string_view text) noexcept {
    if (text == "pass")
        return step_outcome::pass;
    if (text == "fail")
        return step_outcome::fail;
    if (text == "blocked")
        return step_outcome::blocked;
    if (text == "skipped")
        return step_outcome::skipped;
    return std::nullopt;
}
#endif

struct sprint_state_request {
    std::string environment;
    std::optional<std::string> sprint;

    friend bool operator==(const sprint_state_request&, const sprint_state_request&) = default;
};

/**
 * @brief The members of sprint_state_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sprint_state_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &sprint_state_request::environment},
        ::compass::db::codec::field{"sprint", &sprint_state_request::sprint},
    };
}

struct what_needs_testing_request {
    std::string environment;
    std::optional<std::string> sprint;

    friend bool operator==(const what_needs_testing_request&, const what_needs_testing_request&) = default;
};

/**
 * @brief The members of what_needs_testing_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<what_needs_testing_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &what_needs_testing_request::environment},
        ::compass::db::codec::field{"sprint", &what_needs_testing_request::sprint},
    };
}

struct sprint_summary {
    std::string org_id;
    std::string title;
    std::string state;
    std::string start_date;
    std::string end_date;

    friend bool operator==(const sprint_summary&, const sprint_summary&) = default;
};

/**
 * @brief The members of sprint_summary, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sprint_summary>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &sprint_summary::org_id},
        ::compass::db::codec::field{"title", &sprint_summary::title},
        ::compass::db::codec::field{"state", &sprint_summary::state},
        ::compass::db::codec::field{"start_date", &sprint_summary::start_date},
        ::compass::db::codec::field{"end_date", &sprint_summary::end_date},
    };
}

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

    friend bool operator==(const work_item&, const work_item&) = default;
};

/**
 * @brief The members of work_item, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<work_item>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &work_item::org_id},
        ::compass::db::codec::field{"title", &work_item::title},
        ::compass::db::codec::field{"state", &work_item::state},
        ::compass::db::codec::field{"path", &work_item::path},
        ::compass::db::codec::field{"branch", &work_item::branch},
        ::compass::db::codec::field{"pr", &work_item::pr},
        ::compass::db::codec::field{"blocked_on", &work_item::blocked_on},
        ::compass::db::codec::field{"start_date", &work_item::start_date},
        ::compass::db::codec::field{"end_date", &work_item::end_date},
    };
}

struct story_state {
    work_item story;
    std::vector<work_item> tasks;

    friend bool operator==(const story_state&, const story_state&) = default;
};

/**
 * @brief The members of story_state, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<story_state>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"story", &story_state::story, true},
        ::compass::db::codec::field{"tasks", &story_state::tasks, true},
    };
}

struct sprint_state_response {
    sprint_summary sprint;
    std::vector<story_state> stories;
    std::string synced_at;

    friend bool operator==(const sprint_state_response&, const sprint_state_response&) = default;
};

/**
 * @brief The members of sprint_state_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sprint_state_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"sprint", &sprint_state_response::sprint, true},
        ::compass::db::codec::field{"stories", &sprint_state_response::stories, true},
        ::compass::db::codec::field{"synced_at", &sprint_state_response::synced_at},
    };
}

struct work_item_request {
    std::string environment;
    std::string id;

    friend bool operator==(const work_item_request&, const work_item_request&) = default;
};

/**
 * @brief The members of work_item_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<work_item_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &work_item_request::environment},
        ::compass::db::codec::field{"id", &work_item_request::id},
    };
}

struct work_item_response {
    std::optional<sprint_summary> sprint;
    story_state story;
    std::string synced_at;

    friend bool operator==(const work_item_response&, const work_item_response&) = default;
};

/**
 * @brief The members of work_item_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<work_item_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"sprint", &work_item_response::sprint},
        ::compass::db::codec::field{"story", &work_item_response::story, true},
        ::compass::db::codec::field{"synced_at", &work_item_response::synced_at},
    };
}

struct backlog_request {
    std::string environment;

    friend bool operator==(const backlog_request&, const backlog_request&) = default;
};

/**
 * @brief The members of backlog_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlog_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &backlog_request::environment},
    };
}

struct backlog_item {
    std::string org_id;
    std::string title;
    std::string type;
    std::string description;
    std::string path;
    std::string updated;
    std::uint64_t tasks = 0;

    friend bool operator==(const backlog_item&, const backlog_item&) = default;
};

/**
 * @brief The members of backlog_item, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlog_item>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &backlog_item::org_id},
        ::compass::db::codec::field{"title", &backlog_item::title},
        ::compass::db::codec::field{"type", &backlog_item::type},
        ::compass::db::codec::field{"description", &backlog_item::description},
        ::compass::db::codec::field{"path", &backlog_item::path},
        ::compass::db::codec::field{"updated", &backlog_item::updated},
        ::compass::db::codec::field{"tasks", &backlog_item::tasks, true},
    };
}

struct backlog_bucket {
    std::string name;
    std::vector<backlog_item> items;

    friend bool operator==(const backlog_bucket&, const backlog_bucket&) = default;
};

/**
 * @brief The members of backlog_bucket, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlog_bucket>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"name", &backlog_bucket::name},
        ::compass::db::codec::field{"items", &backlog_bucket::items, true},
    };
}

struct backlog_response {
    std::vector<backlog_bucket> buckets;
    std::string synced_at;

    friend bool operator==(const backlog_response&, const backlog_response&) = default;
};

/**
 * @brief The members of backlog_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlog_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"buckets", &backlog_response::buckets, true},
        ::compass::db::codec::field{"synced_at", &backlog_response::synced_at},
    };
}

struct sprint_charts_request {
    std::string environment;
    std::optional<std::string> sprint;

    friend bool operator==(const sprint_charts_request&, const sprint_charts_request&) = default;
};

/**
 * @brief The members of sprint_charts_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sprint_charts_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &sprint_charts_request::environment},
        ::compass::db::codec::field{"sprint", &sprint_charts_request::sprint},
    };
}

struct velocity_point {
    std::string org_id;
    std::string title;
    std::uint64_t done = 0;

    friend bool operator==(const velocity_point&, const velocity_point&) = default;
};

/**
 * @brief The members of velocity_point, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<velocity_point>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &velocity_point::org_id},
        ::compass::db::codec::field{"title", &velocity_point::title},
        ::compass::db::codec::field{"done", &velocity_point::done, true},
    };
}

struct burnup_point {
    std::string date;
    std::uint64_t done = 0;

    friend bool operator==(const burnup_point&, const burnup_point&) = default;
};

/**
 * @brief The members of burnup_point, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<burnup_point>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"date", &burnup_point::date},
        ::compass::db::codec::field{"done", &burnup_point::done, true},
    };
}

struct day_point {
    std::string date;
    std::uint64_t day = 0;
    std::uint64_t done = 0;
    bool future = false;

    friend bool operator==(const day_point&, const day_point&) = default;
};

/**
 * @brief The members of day_point, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<day_point>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"date", &day_point::date},
        ::compass::db::codec::field{"day", &day_point::day, true},
        ::compass::db::codec::field{"done", &day_point::done, true},
        ::compass::db::codec::field{"future", &day_point::future, true},
    };
}

struct state_count {
    std::string state;
    std::uint64_t count = 0;

    friend bool operator==(const state_count&, const state_count&) = default;
};

/**
 * @brief The members of state_count, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<state_count>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"state", &state_count::state},
        ::compass::db::codec::field{"count", &state_count::count, true},
    };
}

struct disagreement {
    disagreement_kind kind = disagreement_kind::row_without_document;
    std::string story_id;
    std::string story;
    std::string task_id;
    std::string task;
    std::string row_state;
    std::string document_state;

    friend bool operator==(const disagreement&, const disagreement&) = default;
};

/**
 * @brief The members of disagreement, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<disagreement>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"kind", &disagreement::kind, true},
        ::compass::db::codec::field{"story_id", &disagreement::story_id},
        ::compass::db::codec::field{"story", &disagreement::story},
        ::compass::db::codec::field{"task_id", &disagreement::task_id},
        ::compass::db::codec::field{"task", &disagreement::task},
        ::compass::db::codec::field{"row_state", &disagreement::row_state},
        ::compass::db::codec::field{"document_state", &disagreement::document_state},
    };
}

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

    friend bool operator==(const sprint_charts_response&, const sprint_charts_response&) = default;
};

/**
 * @brief The members of sprint_charts_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sprint_charts_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"sprint", &sprint_charts_response::sprint, true},
        ::compass::db::codec::field{"today", &sprint_charts_response::today},
        ::compass::db::codec::field{"velocity", &sprint_charts_response::velocity, true},
        ::compass::db::codec::field{"burnup", &sprint_charts_response::burnup, true},
        ::compass::db::codec::field{"scope", &sprint_charts_response::scope, true},
        ::compass::db::codec::field{"per_day", &sprint_charts_response::per_day, true},
        ::compass::db::codec::field{"per_day_truncated", &sprint_charts_response::per_day_truncated, true},
        ::compass::db::codec::field{"by_state", &sprint_charts_response::by_state, true},
        ::compass::db::codec::field{"disagreements", &sprint_charts_response::disagreements, true},
        ::compass::db::codec::field{"synced_at", &sprint_charts_response::synced_at},
    };
}

struct run_summary {
    std::int64_t id = 0;
    std::string tester;
    std::string finished_at;
    run_outcome outcome{};
    bool current_definition = false;

    friend bool operator==(const run_summary&, const run_summary&) = default;
};

/**
 * @brief The members of run_summary, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<run_summary>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &run_summary::id, true},
        ::compass::db::codec::field{"tester", &run_summary::tester},
        ::compass::db::codec::field{"finished_at", &run_summary::finished_at},
        ::compass::db::codec::field{"outcome", &run_summary::outcome},
        ::compass::db::codec::field{"current_definition", &run_summary::current_definition, true},
    };
}

struct scenario_status {
    std::string org_id;
    std::string title;
    std::string path;
    std::string task_id;
    scenario_state state = scenario_state::untested;
    std::optional<run_summary> latest_run;
    std::uint64_t open_notes = 0;

    friend bool operator==(const scenario_status&, const scenario_status&) = default;
};

/**
 * @brief The members of scenario_status, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<scenario_status>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &scenario_status::org_id},
        ::compass::db::codec::field{"title", &scenario_status::title},
        ::compass::db::codec::field{"path", &scenario_status::path},
        ::compass::db::codec::field{"task_id", &scenario_status::task_id},
        ::compass::db::codec::field{"state", &scenario_status::state, true},
        ::compass::db::codec::field{"latest_run", &scenario_status::latest_run},
        ::compass::db::codec::field{"open_notes", &scenario_status::open_notes, true},
    };
}

struct story_testing {
    std::string org_id;
    std::string title;
    std::string state;
    std::string path;
    std::optional<std::int64_t> campaign;
    std::uint64_t open_notes = 0;
    std::vector<scenario_status> scenarios;

    friend bool operator==(const story_testing&, const story_testing&) = default;
};

/**
 * @brief The members of story_testing, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<story_testing>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &story_testing::org_id},
        ::compass::db::codec::field{"title", &story_testing::title},
        ::compass::db::codec::field{"state", &story_testing::state},
        ::compass::db::codec::field{"path", &story_testing::path},
        ::compass::db::codec::field{"campaign", &story_testing::campaign},
        ::compass::db::codec::field{"open_notes", &story_testing::open_notes, true},
        ::compass::db::codec::field{"scenarios", &story_testing::scenarios, true},
    };
}

struct testing_response {
    sprint_summary sprint;
    std::vector<story_testing> stories;
    std::string synced_at;

    friend bool operator==(const testing_response&, const testing_response&) = default;
};

/**
 * @brief The members of testing_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<testing_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"sprint", &testing_response::sprint, true},
        ::compass::db::codec::field{"stories", &testing_response::stories, true},
        ::compass::db::codec::field{"synced_at", &testing_response::synced_at},
    };
}

struct get_run_request {
    std::string environment;
    std::int64_t run = 0;

    friend bool operator==(const get_run_request&, const get_run_request&) = default;
};

/**
 * @brief The members of get_run_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_run_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_run_request::environment},
        ::compass::db::codec::field{"run", &get_run_request::run},
    };
}

struct run_finish {
    std::string at;
    run_outcome outcome{};

    friend bool operator==(const run_finish&, const run_finish&) = default;
};

/**
 * @brief The members of run_finish, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<run_finish>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"at", &run_finish::at},
        ::compass::db::codec::field{"outcome", &run_finish::outcome},
    };
}

struct step_result {
    std::int32_t ord = 0;
    std::string title;
    std::string body;
    std::optional<step_outcome> outcome;
    std::optional<std::string> notes;

    friend bool operator==(const step_result&, const step_result&) = default;
};

/**
 * @brief The members of step_result, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<step_result>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"ord", &step_result::ord, true},
        ::compass::db::codec::field{"title", &step_result::title},
        ::compass::db::codec::field{"body", &step_result::body},
        ::compass::db::codec::field{"outcome", &step_result::outcome},
        ::compass::db::codec::field{"notes", &step_result::notes},
    };
}

struct run_attachment {
    std::int64_t attached = 0;
    std::optional<std::int32_t> step_ord;
    std::string media_type;
    std::optional<std::string> caption;
    std::string attachment;
    std::string address;

    friend bool operator==(const run_attachment&, const run_attachment&) = default;
};

/**
 * @brief The members of run_attachment, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<run_attachment>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"attached", &run_attachment::attached, true},
        ::compass::db::codec::field{"step_ord", &run_attachment::step_ord},
        ::compass::db::codec::field{"media_type", &run_attachment::media_type},
        ::compass::db::codec::field{"caption", &run_attachment::caption},
        ::compass::db::codec::field{"attachment", &run_attachment::attachment},
        ::compass::db::codec::field{"address", &run_attachment::address},
    };
}

struct get_run_response {
    std::int64_t id = 0;
    std::int64_t campaign = 0;
    std::string scenario_id;
    std::string tester;
    std::string definition;
    std::string started_at;
    std::optional<run_finish> finished;
    std::vector<step_result> steps;
    std::vector<run_attachment> attachments;

    friend bool operator==(const get_run_response&, const get_run_response&) = default;
};

/**
 * @brief The members of get_run_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_run_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &get_run_response::id, true},
        ::compass::db::codec::field{"campaign", &get_run_response::campaign, true},
        ::compass::db::codec::field{"scenario_id", &get_run_response::scenario_id},
        ::compass::db::codec::field{"tester", &get_run_response::tester},
        ::compass::db::codec::field{"definition", &get_run_response::definition},
        ::compass::db::codec::field{"started_at", &get_run_response::started_at},
        ::compass::db::codec::field{"finished", &get_run_response::finished},
        ::compass::db::codec::field{"steps", &get_run_response::steps, true},
        ::compass::db::codec::field{"attachments", &get_run_response::attachments, true},
    };
}

struct list_notes_request {
    std::string environment;
    std::int64_t campaign = 0;

    friend bool operator==(const list_notes_request&, const list_notes_request&) = default;
};

/**
 * @brief The members of list_notes_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_notes_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &list_notes_request::environment},
        ::compass::db::codec::field{"campaign", &list_notes_request::campaign},
    };
}

struct note_address {
    std::string by;
    std::string at;
    std::optional<std::string> reply;

    friend bool operator==(const note_address&, const note_address&) = default;
};

/**
 * @brief The members of note_address, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<note_address>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"by", &note_address::by},
        ::compass::db::codec::field{"at", &note_address::at},
        ::compass::db::codec::field{"reply", &note_address::reply},
    };
}

struct campaign_note {
    std::int64_t id = 0;
    std::optional<std::string> scenario_id;
    std::optional<std::int32_t> step_ord;
    std::string kind;
    std::string text;
    std::string author;
    std::string created_at;
    std::optional<note_address> addressed;

    friend bool operator==(const campaign_note&, const campaign_note&) = default;
};

/**
 * @brief The members of campaign_note, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<campaign_note>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &campaign_note::id, true},
        ::compass::db::codec::field{"scenario_id", &campaign_note::scenario_id},
        ::compass::db::codec::field{"step_ord", &campaign_note::step_ord},
        ::compass::db::codec::field{"kind", &campaign_note::kind},
        ::compass::db::codec::field{"text", &campaign_note::text},
        ::compass::db::codec::field{"author", &campaign_note::author},
        ::compass::db::codec::field{"created_at", &campaign_note::created_at},
        ::compass::db::codec::field{"addressed", &campaign_note::addressed},
    };
}

struct list_notes_response {
    std::vector<campaign_note> notes;
    std::vector<std::string> kinds;

    friend bool operator==(const list_notes_response&, const list_notes_response&) = default;
};

/**
 * @brief The members of list_notes_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_notes_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"notes", &list_notes_response::notes, true},
        ::compass::db::codec::field{"kinds", &list_notes_response::kinds, true},
    };
}

struct get_attachment_request {
    std::string environment;
    std::int64_t attached = 0;

    friend bool operator==(const get_attachment_request&, const get_attachment_request&) = default;
};

/**
 * @brief The members of get_attachment_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_attachment_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_attachment_request::environment},
        ::compass::db::codec::field{"attached", &get_attachment_request::attached},
    };
}

struct get_attachment_response {
    std::string media_type;
    std::optional<std::string> caption;
    compass::db::codec::base64_bytes bytes;

    friend bool operator==(const get_attachment_response&, const get_attachment_response&) = default;
};

/**
 * @brief The members of get_attachment_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_attachment_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"media_type", &get_attachment_response::media_type},
        ::compass::db::codec::field{"caption", &get_attachment_response::caption},
        ::compass::db::codec::field{"bytes", &get_attachment_response::bytes},
    };
}

struct get_scenario_request {
    std::string environment;
    std::string id;

    friend bool operator==(const get_scenario_request&, const get_scenario_request&) = default;
};

/**
 * @brief The members of get_scenario_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_scenario_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_scenario_request::environment},
        ::compass::db::codec::field{"id", &get_scenario_request::id},
    };
}

struct scenario_run {
    std::int64_t id = 0;
    std::string tester;
    std::string started_at;
    std::optional<run_finish> finished;
    bool current_definition = false;

    friend bool operator==(const scenario_run&, const scenario_run&) = default;
};

/**
 * @brief The members of scenario_run, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<scenario_run>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &scenario_run::id, true},
        ::compass::db::codec::field{"tester", &scenario_run::tester},
        ::compass::db::codec::field{"started_at", &scenario_run::started_at},
        ::compass::db::codec::field{"finished", &scenario_run::finished},
        ::compass::db::codec::field{"current_definition", &scenario_run::current_definition, true},
    };
}

struct get_scenario_response {
    std::string org_id;
    std::string title;
    std::string path;
    std::string story_id;
    std::string story_title;
    std::string task_id;
    std::string target;
    std::uint64_t steps = 0;
    scenario_state state = scenario_state::untested;
    std::optional<std::int64_t> campaign;
    std::uint64_t open_notes = 0;
    std::vector<scenario_run> runs;
    std::string synced_at;

    friend bool operator==(const get_scenario_response&, const get_scenario_response&) = default;
};

/**
 * @brief The members of get_scenario_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_scenario_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &get_scenario_response::org_id},
        ::compass::db::codec::field{"title", &get_scenario_response::title},
        ::compass::db::codec::field{"path", &get_scenario_response::path},
        ::compass::db::codec::field{"story_id", &get_scenario_response::story_id},
        ::compass::db::codec::field{"story_title", &get_scenario_response::story_title},
        ::compass::db::codec::field{"task_id", &get_scenario_response::task_id},
        ::compass::db::codec::field{"target", &get_scenario_response::target},
        ::compass::db::codec::field{"steps", &get_scenario_response::steps, true},
        ::compass::db::codec::field{"state", &get_scenario_response::state, true},
        ::compass::db::codec::field{"campaign", &get_scenario_response::campaign},
        ::compass::db::codec::field{"open_notes", &get_scenario_response::open_notes, true},
        ::compass::db::codec::field{"runs", &get_scenario_response::runs, true},
        ::compass::db::codec::field{"synced_at", &get_scenario_response::synced_at},
    };
}

}

namespace compass::db::codec {

#ifndef COMPASS_HTTP_MESSAGES_DISAGREEMENT_KIND_ENUM
#define COMPASS_HTTP_MESSAGES_DISAGREEMENT_KIND_ENUM
/**
 * @brief disagreement_kind travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::disagreement_kind> {
    static constexpr std::string_view wire_name = "a disagreement_kind";

    static constexpr std::string_view names[] = { "row_without_document", "document_without_row", "done_without_end_date", "done_before_start", "row_state_differs" };

    static constexpr compass::http::messages::disagreement_kind values[] = { compass::http::messages::disagreement_kind::row_without_document, compass::http::messages::disagreement_kind::document_without_row, compass::http::messages::disagreement_kind::done_without_end_date, compass::http::messages::disagreement_kind::done_before_start, compass::http::messages::disagreement_kind::row_state_differs };

    static std::string to_text(compass::http::messages::disagreement_kind v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::disagreement_kind from_text(std::string_view text) {
        if (const auto v = compass::http::messages::disagreement_kind_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of row_without_document, document_without_row, done_without_end_date, done_before_start, row_state_differs");
    }
};
#endif

#ifndef COMPASS_HTTP_MESSAGES_RUN_OUTCOME_ENUM
#define COMPASS_HTTP_MESSAGES_RUN_OUTCOME_ENUM
/**
 * @brief run_outcome travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::run_outcome> {
    static constexpr std::string_view wire_name = "a run_outcome";

    static constexpr std::string_view names[] = { "passed", "failed", "blocked" };

    static constexpr compass::http::messages::run_outcome values[] = { compass::http::messages::run_outcome::passed, compass::http::messages::run_outcome::failed, compass::http::messages::run_outcome::blocked };

    static std::string to_text(compass::http::messages::run_outcome v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::run_outcome from_text(std::string_view text) {
        if (const auto v = compass::http::messages::run_outcome_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of passed, failed, blocked");
    }
};
#endif

#ifndef COMPASS_HTTP_MESSAGES_SCENARIO_STATE_ENUM
#define COMPASS_HTTP_MESSAGES_SCENARIO_STATE_ENUM
/**
 * @brief scenario_state travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::scenario_state> {
    static constexpr std::string_view wire_name = "a scenario_state";

    static constexpr std::string_view names[] = { "untested", "failed", "passed", "changed" };

    static constexpr compass::http::messages::scenario_state values[] = { compass::http::messages::scenario_state::untested, compass::http::messages::scenario_state::failed, compass::http::messages::scenario_state::passed, compass::http::messages::scenario_state::changed };

    static std::string to_text(compass::http::messages::scenario_state v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::scenario_state from_text(std::string_view text) {
        if (const auto v = compass::http::messages::scenario_state_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of untested, failed, passed, changed");
    }
};
#endif

#ifndef COMPASS_HTTP_MESSAGES_STEP_OUTCOME_ENUM
#define COMPASS_HTTP_MESSAGES_STEP_OUTCOME_ENUM
/**
 * @brief step_outcome travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::step_outcome> {
    static constexpr std::string_view wire_name = "a step_outcome";

    static constexpr std::string_view names[] = { "pass", "fail", "blocked", "skipped" };

    static constexpr compass::http::messages::step_outcome values[] = { compass::http::messages::step_outcome::pass, compass::http::messages::step_outcome::fail, compass::http::messages::step_outcome::blocked, compass::http::messages::step_outcome::skipped };

    static std::string to_text(compass::http::messages::step_outcome v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::step_outcome from_text(std::string_view text) {
        if (const auto v = compass::http::messages::step_outcome_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of pass, fail, blocked, skipped");
    }
};
#endif

template <>
struct wire_traits<compass::http::messages::sprint_state_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sprint_state_request& v);

    static compass::http::messages::sprint_state_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::what_needs_testing_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::what_needs_testing_request& v);

    static compass::http::messages::what_needs_testing_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sprint_summary> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sprint_summary& v);

    static compass::http::messages::sprint_summary read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::work_item> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::work_item& v);

    static compass::http::messages::work_item read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::story_state> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::story_state& v);

    static compass::http::messages::story_state read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sprint_state_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sprint_state_response& v);

    static compass::http::messages::sprint_state_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::work_item_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::work_item_request& v);

    static compass::http::messages::work_item_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::work_item_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::work_item_response& v);

    static compass::http::messages::work_item_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlog_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlog_request& v);

    static compass::http::messages::backlog_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlog_item> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlog_item& v);

    static compass::http::messages::backlog_item read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlog_bucket> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlog_bucket& v);

    static compass::http::messages::backlog_bucket read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlog_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlog_response& v);

    static compass::http::messages::backlog_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sprint_charts_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sprint_charts_request& v);

    static compass::http::messages::sprint_charts_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::velocity_point> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::velocity_point& v);

    static compass::http::messages::velocity_point read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::burnup_point> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::burnup_point& v);

    static compass::http::messages::burnup_point read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::day_point> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::day_point& v);

    static compass::http::messages::day_point read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::state_count> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::state_count& v);

    static compass::http::messages::state_count read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::disagreement> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::disagreement& v);

    static compass::http::messages::disagreement read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sprint_charts_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sprint_charts_response& v);

    static compass::http::messages::sprint_charts_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::run_summary> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::run_summary& v);

    static compass::http::messages::run_summary read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::scenario_status> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::scenario_status& v);

    static compass::http::messages::scenario_status read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::story_testing> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::story_testing& v);

    static compass::http::messages::story_testing read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::testing_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::testing_response& v);

    static compass::http::messages::testing_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_run_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_run_request& v);

    static compass::http::messages::get_run_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::run_finish> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::run_finish& v);

    static compass::http::messages::run_finish read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::step_result> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::step_result& v);

    static compass::http::messages::step_result read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::run_attachment> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::run_attachment& v);

    static compass::http::messages::run_attachment read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_run_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_run_response& v);

    static compass::http::messages::get_run_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_notes_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_notes_request& v);

    static compass::http::messages::list_notes_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::note_address> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::note_address& v);

    static compass::http::messages::note_address read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::campaign_note> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::campaign_note& v);

    static compass::http::messages::campaign_note read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_notes_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_notes_response& v);

    static compass::http::messages::list_notes_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_attachment_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_attachment_request& v);

    static compass::http::messages::get_attachment_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_attachment_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_attachment_response& v);

    static compass::http::messages::get_attachment_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_scenario_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_scenario_request& v);

    static compass::http::messages::get_scenario_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::scenario_run> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::scenario_run& v);

    static compass::http::messages::scenario_run read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_scenario_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_scenario_response& v);

    static compass::http::messages::get_scenario_response read_json(std::string_view text);
};

}

#endif
