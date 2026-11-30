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
#include <cctype>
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

/**
 * @brief Which lines of a top-level section hold its rows, as ORE Studio's
 * readers at 9211336f take them.
 */
enum class section_reach {
    /**
     * Up to the next heading of any level: agile-charts.ts reads a story's
     * Tasks through findSection, whose body ends there.
     */
    own_body,
    /**
     * Its own body and the bodies of its ** groups: parseSprint in
     * agile-model.ts reads a sprint's Stories from the tables of its
     * sectionChildren.
     */
    through_groups
};

constexpr std::string_view text_line =
    R"((?:[^*\n][^\n]*|\*+(?:[^* \t\n][^\n]*)?)?\n)";

std::string any_case(std::string_view word) {
    std::string out;
    for (const char ch : word)
        out += std::format("[{}{}]", static_cast<char>(std::toupper(ch)),
            static_cast<char>(std::tolower(ch)));
    return out;
}

/**
 * @brief The lines of the top-level section @p heading of @p source that
 * @p reach takes, carriage returns dropped. The heading's title matches in
 * any case; it may carry tags, and a TODO keyword the document's #+todo:
 * lines declare, or TODO or DONE when it has none.
 */
std::string section_body(std::string_view source, std::string_view heading,
    section_reach reach) {
    const bool groups = reach == section_reach::through_groups;
    const auto kept = groups
        ? std::format(R"((?:{}|\*\*+[ \t][^\n]*\n))", text_line)
        : std::string(text_line);
    const auto body = std::format(R"sql((regexp_match(s.text,
        '(?:^|\n)\*[ \t]+(?:(?:' || s.keywords || ')[ \t]+)?{0}(?:[ \t]+:[[:alnum:]_@#%:]+:)?[ \t]*\n((?:{1})*)'))[1])sql",
        any_case(heading), kept);
    const auto reached = groups
        ? std::format(R"sql(regexp_replace({0},
        '(^|\n)\*{{3,}}[ \t][^\n]*\n(?:{1})*', '\1', 'g'))sql", body, text_line)
        : body;
    return std::format(R"sql((SELECT {0} FROM (SELECT t.text, coalesce((
        SELECT string_agg(regexp_replace(w, '(\W)', '\\\1', 'g'), '|')
        FROM regexp_matches(t.text, '(?:^|\n)#\+todo:([^\n]*)', 'gi') k(m),
             regexp_split_to_table(
                 regexp_replace((k.m)[1], '\([^)]*\)', '', 'g'), '[ \t|]+') w
        WHERE w <> ''), 'TODO|DONE') AS keywords
        FROM (SELECT replace({1}, E'\r', '') || E'\n' AS text) t) s))sql",
        reached, source);
}

std::string first_row_linking(std::string_view text, std::string_view id) {
    return std::format(R"sql((regexp_match({0}, '(?:^|\n)([ \t]*\|[ \t]*\[\[id:'
        || regexp_replace({1}, '(\W)', '\\\1', 'g') || '\][^\n]*)', 'i'))[1])sql",
        text, id);
}

/**
 * @brief The day @p text names as YYYY-MM-DD, or NULL when it names none,
 * so 2026-13-45 and 2026-02-30 are NULL rather than an error. The month is
 * checked before the day is added to its first, so no cast can fail.
 */
std::string day_of(const std::string& text) {
    const auto first = "(left(" + text + ", 8) || '01')::date + right(" +
        text + ", 2)::int - 1";
    return "CASE WHEN " + text +
        " ~ '^[1-9][0-9]{3}-(0[1-9]|1[0-2])-[0-3][0-9]$' THEN CASE WHEN "
        "to_char(" + first + ", 'YYYY-MM-DD') = " + text + " THEN " + first +
        " END END";
}

/**
 * @brief @p text trimmed when it names a day on the calendar, else empty.
 */
std::string calendar_day_or_empty(std::string_view text) {
    return std::format(R"sql(coalesce((SELECT to_char({1}, 'YYYY-MM-DD')
        FROM (SELECT btrim({0}) AS x) c), ''))sql", text, day_of("c.x"));
}

std::string row_cell(std::string_view rows, std::string_view id,
    row_column column) {
    return calendar_day_or_empty(std::format("split_part({0}, '|', {1})",
        first_row_linking(rows, id), std::to_underlying(column)));
}

std::string item_columns(std::string_view parent_rows) {
    return std::format(R"sql(d.org_id, coalesce(d.title, '') AS title,
           coalesce(d.state, '') AS state, p.path,
           coalesce(d.keywords->'branch'->>0, '') AS branch,
           coalesce(d.keywords->'pr'->>0, '') AS pr,
           coalesce(d.keywords->'blocked_on'->>0, '') AS blocked_on,
           {0} AS start_date, {1} AS end_date)sql",
        row_cell(parent_rows, "d.org_id", row_column::start),
        row_cell(parent_rows, "d.org_id", row_column::end));
}

constexpr std::size_t item_width = 9;

/**
 * @brief The WITH clauses story and task. Each parent's section is read
 * once: the sprint's Stories in sprint_rows, a story's Tasks in its
 * tasks_rows.
 */
std::string stories_and_tasks(const types::view_filter& v,
    std::string_view which) {
    const std::string sprint_source = R"sql((SELECT sd.source
        FROM corpus.document sd JOIN corpus.placement sp ON sp.hash = sd.hash
        WHERE sp.environment = $1::bigint AND sd.org_id = $2
          AND sd.type = 'sprint' ORDER BY sp.path LIMIT 1))sql";
    return std::format(R"sql(
sprint_rows AS (
    SELECT {0} AS rows
),
story AS (
    SELECT DISTINCT ON (d.org_id) {1}, {2} AS tasks_rows
    FROM corpus.document d
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    CROSS JOIN sprint_rows sr
    WHERE d.type = 'story' AND d.org_id IS NOT NULL AND ({3}) AND ({4})
    ORDER BY d.org_id, p.path
),
task AS (
    SELECT DISTINCT ON (d.org_id) {5}, st.org_id AS story_id
    FROM corpus.link l
    JOIN story st ON st.org_id = l.target_id
    JOIN corpus.document d ON d.hash = l.hash
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE l.heading_ord IS NULL AND d.type = 'task' AND d.org_id IS NOT NULL
      AND ({3})
    ORDER BY d.org_id, p.path, l.ord
))sql",
        section_body(sprint_source, "Stories", section_reach::through_groups),
        item_columns("sr.rows"),
        section_body("d.source", "Tasks", section_reach::own_body),
        v.condition, which, item_columns("st.tasks_rows"));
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

namespace compass::db::types {

std::string_view to_string(disagreement_kind k) noexcept {
    switch (k) {
    case disagreement_kind::row_without_document: return "row_without_document";
    case disagreement_kind::document_without_row: return "document_without_row";
    case disagreement_kind::done_without_end_date: return "done_without_end_date";
    case disagreement_kind::done_before_start: return "done_before_start";
    case disagreement_kind::row_state_differs: return "row_state_differs";
    }
    return "row_without_document";
}

}

namespace compass::db::query {

namespace {

std::string chart_sources(const types::view_filter& v) {
    return "WITH" + stories_and_tasks(v,
        "d.hash IN (SELECT corpus.sprint_members($1::bigint, $2))") +
        R"sql(,
table_line AS (
    SELECT st.org_id AS story_id, st.title AS story, st.path AS story_path,
           l.n, l.line,
           l.n - row_number() OVER (PARTITION BY st.org_id ORDER BY l.n)
               AS table_of
    FROM story st,
         regexp_split_to_table(st.tasks_rows, '\n') WITH ORDINALITY l(line, n)
    WHERE l.line ~ '^[ \t]*\|'
),
table_cell AS (
    SELECT tl.*, row_number() OVER t AS at, lead(tl.line) OVER t AS below,
           btrim(split_part(tl.line, '|', 5)) AS end_text
    FROM table_line tl
    WINDOW t AS (PARTITION BY tl.story_id, tl.table_of ORDER BY tl.n)
),
table_row AS (
    SELECT tl.story_id, tl.story, tl.story_path, tl.n,
           (regexp_match(split_part(tl.line, '|', 2),
               '\[\[id:([^]]+)\]'))[1] AS task_id,
           btrim(regexp_replace(split_part(tl.line, '|', 2),
               '\[\[[^]]*\]\[([^]]*)\]\]', '\1', 'g')) AS task,
           upper(btrim(split_part(tl.line, '|', 3))) AS state,
           )sql" + day_of("tl.end_text") + R"sql( AS end_day
    FROM table_cell tl
    WHERE tl.line !~ '^[ \t]*\|-'
      AND NOT (tl.at = 1 AND coalesce(tl.below ~ '^[ \t]*\|-', false))
      AND btrim(split_part(tl.line, '|', 2)) <> ''
),
task_row AS (
    SELECT DISTINCT ON (coalesce(upper(r.task_id), r.story_id || ' ' || r.n))
           r.*
    FROM table_row r
    LEFT JOIN task t ON upper(t.org_id) = upper(r.task_id)
    ORDER BY coalesce(upper(r.task_id), r.story_id || ' ' || r.n),
             r.story_id IS DISTINCT FROM t.story_id, r.story_path, r.n
))sql";
}

constexpr std::array<std::string_view, 6> task_states{
    "DISCOVERED", "BACKLOG", "STARTED", "BLOCKED", "DONE", "ABANDONED"};

constexpr std::array<types::disagreement_kind, 5> disagreement_kinds{
    types::disagreement_kind::row_without_document,
    types::disagreement_kind::document_without_row,
    types::disagreement_kind::done_without_end_date,
    types::disagreement_kind::done_before_start,
    types::disagreement_kind::row_state_differs};

constexpr int max_chart_days = 366;

}

types::sprint_charts_response sprint_charts(io::connection& c,
    const types::view_filter& v, const types::sprint_request& r) {
    const auto scope = find_sprint(c, v, r);
    types::sprint_charts_response out;
    out.sprint = scope.sprint;
    out.synced_at = scope.synced_at;
    const std::vector<io::parameter> sprint_of_scope{
        scope.environment_id, scope.sprint.org_id};

    const auto last_day = std::to_string(max_chart_days - 1);
    const auto days = c.exec(chart_sources(v) + R"sql(,
bounds AS (
    SELECT )sql" + day_of("$3::text") + R"sql( AS first,
           )sql" + day_of("$4::text") + R"sql( AS last,
           (now() AT TIME ZONE 'UTC')::date AS today
),
wanted AS (
    SELECT b.*, coalesce(b.last, b.today) AS wanted_until,
           least(coalesce(b.last, b.today),
                 greatest(b.today, b.first + )sql" + last_day + R"sql()) AS until
    FROM bounds b
),
window_of AS (
    SELECT w.*, CASE WHEN w.first IS NOT NULL
           THEN greatest(w.first, w.until - )sql" + last_day + R"sql() END AS since
    FROM wanted w
),
done AS (
    SELECT r.end_day AS day, count(*) AS n
    FROM task_row r, bounds b
    WHERE r.state = 'DONE' AND r.end_day IS NOT NULL
      AND (b.first IS NULL OR r.end_day >= b.first)
    GROUP BY r.end_day
)
SELECT 'burnup', to_char(d.day, 'YYYY-MM-DD'),
       (sum(d.n) OVER (ORDER BY d.day))::bigint, 0::bigint, false
FROM done d
UNION ALL
SELECT 'day', to_char(g.day, 'YYYY-MM-DD'), coalesce(d.n, 0),
       (g.day - b.first + 1)::bigint, g.day > b.today
FROM window_of b
CROSS JOIN LATERAL (SELECT generate_series(b.since, b.until,
    interval '1 day')::date AS day) g
LEFT JOIN done d ON d.day = g.day
UNION ALL
SELECT 'today', to_char(b.today, 'YYYY-MM-DD'), 0, 0,
       b.since > b.first OR b.wanted_until > b.until
FROM window_of b
ORDER BY 1, 2
)sql", {scope.environment_id, scope.sprint.org_id, scope.sprint.start_date,
        scope.sprint.end_date});
    for (std::size_t row = 0; row < days.rows(); ++row) {
        const auto series = days.value(row, 0);
        std::string date(days.value(row, 1));
        const auto done = to_number(days.value(row, 2));
        if (series == "today") {
            out.today = std::move(date);
            out.per_day_truncated = days.value(row, 4) == "t";
        } else if (series == "burnup") {
            out.burnup.push_back({std::move(date), done});
        } else {
            out.per_day.push_back({std::move(date),
                to_number(days.value(row, 3)), done,
                days.value(row, 4) == "t"});
        }
    }

    std::string known;
    for (const auto s : task_states)
        known += (known.empty() ? "'" : ", '") + std::string(s) + "'";
    const auto states = c.exec(chart_sources(v) + R"sql(
SELECT s.state, count(*)
FROM (SELECT CASE WHEN t.state IN ()sql" + known + R"sql() THEN t.state
             ELSE 'UNKNOWN' END AS state FROM task t) s
GROUP BY s.state
ORDER BY array_position(ARRAY[)sql" + known + R"sql(, 'UNKNOWN'], s.state)
)sql", sprint_of_scope);
    for (std::size_t row = 0; row < states.rows(); ++row) {
        const auto count = to_number(states.value(row, 1));
        out.by_state.push_back({std::string(states.value(row, 0)), count});
        out.scope += count;
    }

    const auto disagree = c.exec(chart_sources(v) + R"sql(,
named AS (
    SELECT r.*, t.org_id AS page_id, t.title AS page_title,
           t.state AS page_state, t.story_id AS page_story
    FROM task_row r
    LEFT JOIN task t ON upper(t.org_id) = upper(r.task_id)
)
SELECT 0, n.story_id, n.story, coalesce(n.task_id, ''), n.task, n.state, '',
       n.story_path, lpad(n.n::text, 8, '0')
FROM named n WHERE n.page_id IS NULL OR n.page_story <> n.story_id
UNION ALL
SELECT 1, t.story_id, st.title, t.org_id, t.title, '', t.state, st.path,
       t.path
FROM task t JOIN story st ON st.org_id = t.story_id
WHERE NOT EXISTS (SELECT 1 FROM task_row r
                  WHERE upper(r.task_id) = upper(t.org_id)
                    AND r.story_id = t.story_id)
UNION ALL
SELECT 2, n.story_id, n.story, coalesce(n.task_id, ''),
       coalesce(n.page_title, n.task), n.state, coalesce(n.page_state, ''),
       n.story_path, lpad(n.n::text, 8, '0')
FROM named n WHERE n.state = 'DONE' AND n.end_day IS NULL
UNION ALL
SELECT 3, n.story_id, n.story, coalesce(n.task_id, ''),
       coalesce(n.page_title, n.task), n.state, coalesce(n.page_state, ''),
       n.story_path, lpad(n.n::text, 8, '0')
FROM named n
WHERE n.state = 'DONE' AND n.end_day < )sql" + day_of("$3::text") + R"sql(
UNION ALL
SELECT 4, n.story_id, n.story, n.task_id, n.page_title, n.state,
       n.page_state, n.story_path, lpad(n.n::text, 8, '0')
FROM named n WHERE n.page_id IS NOT NULL AND n.state <> n.page_state
ORDER BY 1, 8, 9, 5
)sql", {scope.environment_id, scope.sprint.org_id,
        scope.sprint.start_date});
    for (std::size_t row = 0; row < disagree.rows(); ++row)
        out.disagreements.push_back({
            disagreement_kinds.at(to_number(disagree.value(row, 0))),
            std::string(disagree.value(row, 1)),
            std::string(disagree.value(row, 2)),
            std::string(disagree.value(row, 3)),
            std::string(disagree.value(row, 4)),
            std::string(disagree.value(row, 5)),
            std::string(disagree.value(row, 6))});

    const auto velocity = c.exec(R"sql(
WITH sprint AS (
    SELECT DISTINCT ON (d.org_id) d.org_id, coalesce(d.title, '') AS title,
           d.created, p.path
    FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash
    WHERE p.environment = $1::bigint AND d.type = 'sprint'
      AND d.org_id IS NOT NULL AND ()sql" + v.condition + R"sql()
    ORDER BY d.org_id, p.path
)
SELECT s.org_id, s.title, (
    SELECT count(DISTINCT d.org_id)
    FROM corpus.sprint_members($1::bigint, s.org_id) m(hash)
    JOIN corpus.document d ON d.hash = m.hash
    JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $1::bigint
    WHERE d.type = 'story' AND d.org_id IS NOT NULL AND d.state = 'DONE'
      AND ()sql" + v.condition + R"sql())
FROM sprint s
ORDER BY s.created NULLS LAST, s.title, s.path
)sql", {scope.environment_id});
    for (std::size_t row = 0; row < velocity.rows(); ++row)
        out.velocity.push_back({std::string(velocity.value(row, 0)),
            std::string(velocity.value(row, 1)),
            to_number(velocity.value(row, 2))});
    return out;
}

}
