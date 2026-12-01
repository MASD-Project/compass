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
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "compass.db/query/scope.hpp"

namespace compass::db::types {

std::string_view to_string(scenario_state s) noexcept {
    switch (s) {
    case scenario_state::untested: return "untested";
    case scenario_state::failed: return "failed";
    case scenario_state::passed: return "passed";
    case scenario_state::changed: return "changed";
    }
    return "untested";
}

}

namespace compass::db::query {

namespace {

constexpr std::string_view utc_time =
    "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'";

constexpr std::string_view sprint_columns =
    "d.org_id, coalesce(d.title, ''), coalesce(d.state, ''), "
    "coalesce(d.keywords->'start_date'->>0, ''), "
    "coalesce(d.keywords->'end_date'->>0, '')";

types::sprint_summary sprint_of(const io::result& r, std::size_t row) {
    return {std::string(r.value(row, 0)), std::string(r.value(row, 1)),
        std::string(r.value(row, 2)), std::string(r.value(row, 3)),
        std::string(r.value(row, 4))};
}

struct environment_scope {
    std::string id;
    std::string synced_at;
};

environment_scope environment_of(io::connection& c,
    const std::string& name) {
    const auto e = c.exec(std::string(R"sql(
SELECT id, coalesce(to_char(synced_at AT TIME ZONE 'UTC', )sql") +
        std::string(utc_time) + R"sql(), '')
FROM corpus.environment WHERE name = $1
)sql", {name});
    if (e.rows() == 0)
        throw unknown_environment(name);
    return {std::string(e.value(0, 0)), std::string(e.value(0, 1))};
}

struct sprint_scope {
    std::string environment_id;
    std::string synced_at;
    types::sprint_summary sprint;
};

/**
 * @brief The environment and the sprint @p r names inside @p v: by :ID:,
 * else by title, else by the name of its directory; or, when it names
 * none, the latest created of the STARTED sprints.
 */
sprint_scope find_sprint(io::connection& c, const types::view_filter& v,
    const types::sprint_request& r) {
    const auto e = environment_of(c, r.environment);
    sprint_scope out;
    out.environment_id = e.id;
    out.synced_at = e.synced_at;

    const auto s = c.exec(select_sprint(v, "$1::bigint", "$2::text",
        std::string(sprint_columns)), {out.environment_id, r.sprint});
    if (s.rows() == 0)
        throw unknown_sprint(r.sprint
            ? "no sprint named " + *r.sprint + " in " + r.environment
            : "no sprint is STARTED in " + r.environment);
    out.sprint = sprint_of(s, 0);
    return out;
}

/**
 * @brief The stories of the sprint $2 in the environment $1 inside the
 * view, as a WITH clause named story.
 */
std::string stories_of_sprint(const types::view_filter& v) {
    return R"sql(
story AS (
    SELECT DISTINCT ON (d.org_id) d.org_id, coalesce(d.title, '') AS title,
           coalesce(d.state, '') AS state, p.path
    FROM corpus.sprint_members($1::bigint, $2) m(hash)
    JOIN corpus.document d ON d.hash = m.hash
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE d.type = 'story' AND d.org_id IS NOT NULL AND ()sql" +
        v.condition + R"sql()
    ORDER BY d.org_id, p.path
))sql";
}

enum class row_column { start = 4, end = 5 };

std::string section_body(std::string_view source, std::string_view heading) {
    return std::format(R"sql((regexp_match({0} || E'\n',
        '(?:^|\n)\*[ \t]+{1}[ \t]*\n((?:(?:[^*\n]|\*[^ \t\n])[^\n]*\n|\*?\n)*)'
        ))[1])sql", source, heading);
}

std::string first_row_linking(std::string_view text, std::string_view id) {
    return std::format(R"sql((regexp_match({0}, '(?:^|\n)([ \t]*\|[ \t]*\[\[id:'
        || regexp_replace({1}, '(\W)', '\\\1', 'g') || '\][^\n]*)', 'i'))[1])sql",
        text, id);
}

std::string iso_date_or_empty(std::string_view text) {
    return std::format(
        R"sql(coalesce(substring(btrim({0}) from '^\d{{4}}-\d{{2}}-\d{{2}}$'), ''))sql",
        text);
}

std::string row_cell(std::string_view source, std::string_view section,
    std::string_view id, row_column column) {
    return iso_date_or_empty(std::format("split_part({0}, '|', {1})",
        first_row_linking(section_body(source, section), id),
        std::to_underlying(column)));
}

std::string item_columns(std::string_view parent_source,
    std::string_view section) {
    return std::format(R"sql(d.org_id, coalesce(d.title, '') AS title,
           coalesce(d.state, '') AS state, p.path,
           coalesce(d.keywords->'branch'->>0, '') AS branch,
           coalesce(d.keywords->'pr'->>0, '') AS pr,
           coalesce(d.keywords->'blocked_on'->>0, '') AS blocked_on,
           {0} AS start_date, {1} AS end_date)sql",
        row_cell(parent_source, section, "d.org_id", row_column::start),
        row_cell(parent_source, section, "d.org_id", row_column::end));
}

constexpr std::size_t item_width = 9;

std::string stories_and_tasks(const types::view_filter& v,
    std::string_view which) {
    const std::string sprint_source = R"sql((SELECT sd.source
        FROM corpus.document sd JOIN corpus.placement sp ON sp.hash = sd.hash
        WHERE sp.environment = $1::bigint AND sd.org_id = $2
          AND sd.type = 'sprint' ORDER BY sp.path LIMIT 1))sql";
    return std::format(R"sql(
story AS (
    SELECT DISTINCT ON (d.org_id) {0}, d.source
    FROM corpus.document d
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE d.type = 'story' AND d.org_id IS NOT NULL AND ({1}) AND ({2})
    ORDER BY d.org_id, p.path
),
task AS (
    SELECT DISTINCT ON (d.org_id) {3}, st.org_id AS story_id
    FROM corpus.link l
    JOIN story st ON st.org_id = l.target_id
    JOIN corpus.document d ON d.hash = l.hash
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE l.heading_ord IS NULL AND d.type = 'task' AND d.org_id IS NOT NULL
      AND ({1})
    ORDER BY d.org_id, p.path, l.ord
))sql", item_columns(sprint_source, "Stories"), v.condition, which,
        item_columns("st.source", "Tasks"));
}

std::vector<types::story_state> read_stories(const io::result& rows) {
    const auto item = [&](std::size_t row, std::size_t at) {
        types::work_item w;
        w.org_id = rows.value(row, at);
        w.title = rows.value(row, at + 1);
        w.state = rows.value(row, at + 2);
        w.path = rows.value(row, at + 3);
        w.branch = rows.value(row, at + 4);
        w.pr = rows.value(row, at + 5);
        w.blocked_on = rows.value(row, at + 6);
        w.start_date = rows.value(row, at + 7);
        w.end_date = rows.value(row, at + 8);
        return w;
    };
    std::vector<types::story_state> out;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        if (out.empty() || out.back().story.org_id != rows.value(row, 0)) {
            types::story_state s;
            s.story = item(row, 0);
            out.push_back(std::move(s));
        }
        if (!rows.is_null(row, item_width))
            out.back().tasks.push_back(item(row, item_width));
    }
    return out;
}

constexpr std::string_view select_stories_and_tasks = R"sql(
SELECT st.org_id, st.title, st.state, st.path, st.branch, st.pr,
       st.blocked_on, st.start_date, st.end_date,
       t.org_id, t.title, t.state, t.path, t.branch, t.pr,
       t.blocked_on, t.start_date, t.end_date
FROM story st LEFT JOIN task t ON t.story_id = st.org_id
ORDER BY st.path, st.org_id, t.path, t.org_id
)sql";

std::uint64_t to_number(std::string_view text) {
    std::uint64_t v = 0;
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}

std::int64_t to_id(std::string_view text) {
    std::int64_t v = 0;
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}

types::scenario_state state_of(const std::optional<types::run_summary>& r) {
    if (!r)
        return types::scenario_state::untested;
    if (r->outcome != "passed")
        return types::scenario_state::failed;
    return r->current_definition ? types::scenario_state::passed
                                 : types::scenario_state::changed;
}

}

types::testing_response what_needs_testing(io::connection& c,
    const types::view_filter& v, const types::sprint_request& r) {
    const auto scope = find_sprint(c, v, r);
    const auto rows = c.exec("WITH" + stories_of_sprint(v) + R"sql(,
scenario AS (
    SELECT DISTINCT ON (s.org_id) s.org_id, coalesce(s.title, '') AS title,
           s.story_id, coalesce(s.task_id, '') AS task_id, s.definition,
           p.path
    FROM test.scenario s
    JOIN corpus.placement p ON p.hash = s.hash AND p.environment = $1::bigint
    JOIN corpus.document d ON d.hash = s.hash
    WHERE s.org_id IS NOT NULL AND s.story_id IN (SELECT org_id FROM story)
      AND ()sql" + v.condition + R"sql()
    ORDER BY s.org_id, p.path
),
campaign AS (
    SELECT ca.id, ca.story_id,
           (SELECT count(*) FROM activity.note n
            WHERE n.campaign = ca.id AND n.state = 'open') AS open_notes
    FROM activity.campaign ca
    WHERE ca.environment = $3 AND ca.story_id IN (SELECT org_id FROM story)
),
latest AS (
    SELECT DISTINCT ON (r.scenario_id) r.scenario_id, r.id, r.tester,
           to_char(r.finished_at AT TIME ZONE 'UTC', )sql" +
        std::string(utc_time) + R"sql() AS finished_at,
           r.outcome, r.definition
    FROM activity.run r JOIN activity.campaign ca ON ca.id = r.campaign
    WHERE ca.environment = $3 AND r.outcome IS NOT NULL
      AND r.scenario_id IN (SELECT org_id FROM scenario)
    ORDER BY r.scenario_id, r.finished_at DESC, r.id DESC
),
scenario_notes AS (
    SELECT n.scenario_id, count(*) AS open_notes
    FROM activity.note n JOIN activity.campaign ca ON ca.id = n.campaign
    WHERE ca.environment = $3 AND n.state = 'open'
      AND n.scenario_id IN (SELECT org_id FROM scenario)
    GROUP BY n.scenario_id
)
SELECT st.org_id, st.title, st.state, st.path, ca.id,
       coalesce(ca.open_notes, 0), sc.org_id, sc.title, sc.path, sc.task_id,
       coalesce(sn.open_notes, 0), l.id, l.tester, l.finished_at, l.outcome,
       l.definition = sc.definition
FROM story st
LEFT JOIN campaign ca ON ca.story_id = st.org_id
LEFT JOIN scenario sc ON sc.story_id = st.org_id
LEFT JOIN latest l ON l.scenario_id = sc.org_id
LEFT JOIN scenario_notes sn ON sn.scenario_id = sc.org_id
ORDER BY st.path, st.org_id, sc.path, sc.org_id
)sql", {scope.environment_id, scope.sprint.org_id, r.environment});

    types::testing_response out;
    out.sprint = scope.sprint;
    out.synced_at = scope.synced_at;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        if (out.stories.empty() ||
            out.stories.back().org_id != rows.value(row, 0)) {
            types::story_testing s;
            s.org_id = rows.value(row, 0);
            s.title = rows.value(row, 1);
            s.state = rows.value(row, 2);
            s.path = rows.value(row, 3);
            if (!rows.is_null(row, 4))
                s.campaign = to_id(rows.value(row, 4));
            s.open_notes = to_number(rows.value(row, 5));
            out.stories.push_back(std::move(s));
        }
        if (rows.is_null(row, 6))
            continue;
        types::scenario_status sc;
        sc.org_id = rows.value(row, 6);
        sc.title = rows.value(row, 7);
        sc.path = rows.value(row, 8);
        sc.task_id = rows.value(row, 9);
        sc.open_notes = to_number(rows.value(row, 10));
        if (!rows.is_null(row, 11)) {
            types::run_summary run;
            run.id = to_id(rows.value(row, 11));
            run.tester = rows.value(row, 12);
            run.finished_at = rows.value(row, 13);
            run.outcome = rows.value(row, 14);
            run.current_definition = rows.value(row, 15) == "t";
            sc.latest_run = std::move(run);
        }
        sc.state = state_of(sc.latest_run);
        out.stories.back().scenarios.push_back(std::move(sc));
    }
    return out;
}

types::sprint_state_response sprint_state(io::connection& c,
    const types::view_filter& v, const types::sprint_request& r) {
    const auto scope = find_sprint(c, v, r);
    const auto rows = c.exec("WITH" + stories_and_tasks(v,
        "d.hash IN (SELECT corpus.sprint_members($1::bigint, $2))") +
        std::string(select_stories_and_tasks),
        {scope.environment_id, scope.sprint.org_id});
    types::sprint_state_response out;
    out.sprint = scope.sprint;
    out.synced_at = scope.synced_at;
    out.stories = read_stories(rows);
    return out;
}

std::optional<types::work_item_response> work_item(io::connection& c,
    const types::view_filter& v, const types::work_item_request& r) {
    const auto e = environment_of(c, r.environment);
    const auto story = c.exec(R"sql(
SELECT CASE WHEN d.type = 'story' THEN d.org_id ELSE (
    SELECT s.org_id FROM corpus.link l
    JOIN corpus.document s ON s.org_id = l.target_id AND s.type = 'story'
    JOIN corpus.placement sp ON sp.hash = s.hash
        AND sp.environment = $1::bigint
    WHERE l.hash = d.hash AND l.heading_ord IS NULL
    ORDER BY EXISTS (
        SELECT 1 FROM corpus.link sl
        JOIN corpus.document sd ON sd.org_id = sl.target_id
            AND sd.type = 'sprint'
        JOIN corpus.placement spp ON spp.hash = sd.hash
            AND spp.environment = $1::bigint
        WHERE sl.hash = s.hash AND sl.heading_ord IS NULL) DESC, l.ord
    LIMIT 1) END
FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash
WHERE p.environment = $1::bigint AND d.org_id = $2
  AND d.type IN ('story', 'task') AND ()sql" + v.condition + R"sql()
ORDER BY p.path LIMIT 1
)sql", {e.id, r.id});
    if (story.rows() == 0 || story.is_null(0, 0))
        return std::nullopt;
    const std::string story_id(story.value(0, 0));

    types::work_item_response out;
    out.synced_at = e.synced_at;
    const auto sprint = c.exec(std::format(R"sql(
SELECT {0}
FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash
WHERE p.environment = $1::bigint AND d.type = 'sprint'
  AND d.org_id IS NOT NULL AND ({1})
  AND d.org_id IN (
    SELECT l.target_id FROM corpus.link l
    JOIN corpus.document s ON s.hash = l.hash
    JOIN corpus.placement sp ON sp.hash = s.hash
        AND sp.environment = $1::bigint
    WHERE s.org_id = $2 AND s.type = 'story' AND l.heading_ord IS NULL)
ORDER BY d.state IS NOT DISTINCT FROM 'STARTED' DESC, d.created DESC NULLS LAST, p.path
LIMIT 1
)sql", sprint_columns, v.condition), {e.id, story_id});
    std::optional<std::string> sprint_id;
    if (sprint.rows() != 0) {
        out.sprint = sprint_of(sprint, 0);
        sprint_id = out.sprint->org_id;
    }

    auto stories = read_stories(c.exec("WITH" + stories_and_tasks(v,
        "d.org_id = $3") + std::string(select_stories_and_tasks),
        {e.id, sprint_id, story_id}));
    if (stories.empty())
        return std::nullopt;
    out.story = std::move(stories.front());
    return out;
}

namespace {

constexpr std::array<std::string_view, 4> backlog_buckets{
    "inbox", "next", "deferred", "discarded"};

}

types::backlog_response backlog(io::connection& c,
    const types::view_filter& v, const types::backlog_request& r) {
    const auto e = environment_of(c, r.environment);
    const auto rows = c.exec(R"sql(
WITH item AS (
    SELECT DISTINCT ON (d.org_id) d.org_id, coalesce(d.title, '') AS title,
           coalesce(d.type, '') AS type,
           coalesce(d.description, '') AS description, p.path,
           coalesce(d.updated, '') AS updated,
           (regexp_match(p.path, '^doc/agile/product_backlog/([^/]+)/'))[1]
               AS bucket
    FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash
    WHERE p.environment = $1::bigint AND d.org_id IS NOT NULL
      AND ((d.type = 'capture'
            AND p.path ~ '^doc/agile/product_backlog/[^/]+/[^/]+\.org$')
        OR (d.type = 'story'
            AND p.path ~ '^doc/agile/product_backlog/[^/]+/[^/]+/story\.org$'))
      AND ()sql" + v.condition + R"sql()
    ORDER BY d.org_id, p.path
),
task AS (
    SELECT l.target_id AS story_id, count(DISTINCT d.org_id) AS tasks
    FROM corpus.link l
    JOIN corpus.document d ON d.hash = l.hash
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE l.heading_ord IS NULL AND d.type = 'task' AND d.org_id IS NOT NULL
      AND l.target_id IN (SELECT org_id FROM item WHERE type = 'story')
      AND ()sql" + v.condition + R"sql()
    GROUP BY l.target_id
)
SELECT i.bucket, i.org_id, i.title, i.type, i.description, i.path,
       i.updated, coalesce(t.tasks, 0)
FROM item i LEFT JOIN task t ON t.story_id = i.org_id
ORDER BY i.updated DESC, i.path
)sql", {e.id});

    types::backlog_response out;
    out.synced_at = e.synced_at;
    for (const auto name : backlog_buckets)
        out.buckets.push_back({std::string(name), {}});
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        const auto bucket = std::ranges::find(out.buckets,
            rows.value(row, 0), &types::backlog_bucket::name);
        if (bucket == out.buckets.end())
            continue;
        types::backlog_item item;
        item.org_id = rows.value(row, 1);
        item.title = rows.value(row, 2);
        item.type = rows.value(row, 3);
        item.description = rows.value(row, 4);
        item.path = rows.value(row, 5);
        item.updated = rows.value(row, 6);
        item.tasks = to_number(rows.value(row, 7));
        bucket->items.push_back(std::move(item));
    }
    return out;
}

}
