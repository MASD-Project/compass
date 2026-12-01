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
#include "compass.http/query/writes.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <string_view>
#include <utility>
#include "compass.db/ops/run_outcome.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.db/query/search.hpp"
#include "compass.db/types/action_row.hpp"
#include "compass.http/query/convert.hpp"
#include "compass.http/query/reads.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::http::query {

namespace {

namespace io = db::io;
using reason = rejected_write::reason;
using db::types::action_operation;

constexpr std::string_view utc_time = "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'";

/**
 * @brief The media types a screenshot may have: those a browser shows.
 */
constexpr std::array<std::string_view, 4> image_types{"image/png", "image/jpeg", "image/gif",
                                                      "image/webp"};

/**
 * @brief Whether @p bytes begin as an image of @p media_type does: the
 * format's signature, so a page stored as an image is refused.
 */
bool shows_as(std::string_view media_type, std::string_view bytes) {
    using namespace std::string_view_literals;
    if (media_type == "image/png")
        return bytes.starts_with("\x89PNG\r\n\x1a\n"sv);
    if (media_type == "image/jpeg")
        return bytes.starts_with("\xff\xd8\xff"sv);
    if (media_type == "image/gif")
        return bytes.starts_with("GIF87a"sv) || bytes.starts_with("GIF89a"sv);
    if (media_type == "image/webp")
        return bytes.size() >= 12 && bytes.starts_with("RIFF"sv) &&
            bytes.substr(8, 4) == "WEBP"sv;
    return false;
}

[[noreturn]] void reject(reason why, const std::string& what) {
    throw rejected_write(why, what);
}

bool blank(std::string_view s) {
    return s.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

void require_subject(const domain::caller& who) {
    if (blank(who.subject))
        reject(reason::no_subject, "The request names no subject in Compass-Subject.");
}

std::string number(std::int64_t v) {
    return std::to_string(v);
}

template <typename T>
std::optional<std::string> number(std::optional<T> v) {
    if (!v)
        return std::nullopt;
    return std::to_string(*v);
}

std::int64_t to_id(std::string_view text) {
    std::int64_t v = 0;
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}

/**
 * @brief @p bytes in bytea's text input form, \x and two hex digits a
 * byte.
 */
std::string bytea_text(std::string_view bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out = "\\x";
    out.reserve(2 + 2 * bytes.size());
    for (const auto b : bytes) {
        const auto u = static_cast<unsigned char>(b);
        out += digits[u >> 4];
        out += digits[u & 0xF];
    }
    return out;
}

/**
 * @brief Records @p a, made by @p who, in activity.action.
 */
void record(io::connection& c, const domain::caller& who, db::types::action_row a) {
    a.subject = who.subject;
    a.actor = who.actor;
    std::optional<std::string> attachment;
    if (a.attachment)
        attachment = store::ops::to_hex(*a.attachment);
    c.exec(R"sql(
INSERT INTO activity.action (operation, subject, actor, run, note, step_ord, attachment,
                             environment)
VALUES ($1, $2, $3, $4::bigint, $5::bigint, $6::integer, decode($7, 'hex'), $8)
)sql",
           {std::string(db::types::to_string(a.operation)), a.subject, a.actor, number(a.run),
            number(a.note), number(a.step_ord), attachment, a.environment});
}

db::types::action_row action(action_operation op) {
    db::types::action_row a;
    a.operation = op;
    return a;
}

/**
 * @brief What a write sees: the rows of one environment, by name and id,
 * inside one view.
 */
struct scope {
    const db::types::view_filter& view;
    std::string name;
    std::string id;
};

scope scope_of(io::connection& c, const db::types::view_filter& v, const std::string& name) {
    return {v, name, db::query::find_environment(c, name).id};
}

/**
 * @brief The scenario document of run @p run, locked against a concurrent
 * write to the run, and whether the run has finished.
 */
struct locked_run {
    std::string scenario_hash;
    bool finished = false;
};

locked_run lock_run(io::connection& c, const scope& s, std::int64_t run) {
    const auto r = c.exec("SELECT encode(r.scenario_hash, 'hex'), r.finished_at IS NOT NULL\n"
                          "FROM activity.run r JOIN activity.campaign ca ON ca.id = r.campaign\n"
                          "WHERE r.id = $1::bigint AND ca.environment = $2\n"
                          "  AND " + sees_document(s.view, "$3", "r.scenario_id") +
                              "\nFOR UPDATE OF r",
                          {number(run), s.name, s.id});
    if (r.rows() == 0)
        reject(reason::not_found,
               "the environment " + s.name + " has no run " + number(run) + " in this view");
    return {std::string(r.value(0, 0)), r.value(0, 1) == "t"};
}

locked_run lock_unfinished_run(io::connection& c, const scope& s, std::int64_t run) {
    auto out = lock_run(c, s, run);
    if (out.finished)
        reject(reason::conflict, "run " + number(run) + " has finished");
    return out;
}

/**
 * @brief Locks note @p note and answers whether it is open.
 */
bool lock_note(io::connection& c, const scope& s, std::int64_t note) {
    const auto r = c.exec(
        "SELECT n.state = 'open'\n"
        "FROM activity.note n JOIN activity.campaign ca ON ca.id = n.campaign\n"
        "WHERE n.id = $1::bigint AND ca.environment = $2\n"
        "  AND " + sees_document(s.view, "$3", "ca.story_id") +
            "\n  AND (n.scenario_id IS NULL OR " + sees_document(s.view, "$3", "n.scenario_id") +
            ")\nFOR UPDATE OF n",
        {number(note), s.name, s.id});
    if (r.rows() == 0)
        reject(reason::not_found,
               "the environment " + s.name + " has no note " + number(note) + " in this view");
    return r.value(0, 0) == "t";
}

void require_step(io::connection& c, const std::string& scenario_hash, std::int32_t step_ord) {
    const auto r = c.exec("SELECT 1 FROM test.step WHERE hash = "
                          "decode($1, 'hex') AND ord = $2::integer",
                          {scenario_hash, std::to_string(step_ord)});
    if (r.rows() == 0)
        reject(reason::invalid, "the scenario has no step " + std::to_string(step_ord) +
                                    "; steps count from 0");
}

db::types::step_outcome step_outcome_of(std::string_view s) {
    if (const auto o = db::types::step_outcome_of(s))
        return *o;
    throw io::error("activity.step_result holds an unknown outcome " + std::string(s), "");
}

}

messages::start_run_response start_run(io::connection& c, const db::types::view_filter& v,
                                       const domain::caller& who,
                                       const messages::start_run_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    const auto found = c.exec(
        "SELECT encode(sc.hash, 'hex'), encode(sc.definition, 'hex'), sc.story_id\n"
        "FROM test.scenario sc\n"
        "JOIN corpus.placement p ON p.hash = sc.hash AND p.environment = $1::bigint\n"
        "JOIN corpus.document d ON d.hash = sc.hash\n"
        "WHERE sc.org_id = $2 AND (" + v.condition + ")\n"
        "  AND (sc.story_id IS NULL OR " + sees_document(v, "$1", "sc.story_id") + ")\n"
        "ORDER BY p.path LIMIT 1",
        {s.id, r.scenario_id});
    if (found.rows() == 0)
        reject(reason::not_found,
               "the environment " + r.environment + " has no scenario " + r.scenario_id +
                   " in this view");
    if (found.is_null(0, 2))
        reject(reason::invalid, "scenario " + r.scenario_id +
                                    " names no parent story, so it has no campaign; fix: link "
                                    "its story in the Parent story row of its Scenario Info "
                                    "table");
    const std::string hash(found.value(0, 0));
    const std::string definition(found.value(0, 1));
    const std::string story(found.value(0, 2));

    c.exec(R"sql(
INSERT INTO activity.campaign (environment, story_id, sprint_id)
VALUES ($1, $2, (
    SELECT l.target_id FROM corpus.document st
    JOIN corpus.placement sp ON sp.hash = st.hash
        AND sp.environment = $3::bigint
    JOIN corpus.link l ON l.hash = st.hash AND l.heading_ord IS NULL
    JOIN corpus.document sd ON sd.org_id = l.target_id
        AND sd.type = 'sprint'
    WHERE st.org_id = $2
    ORDER BY l.ord LIMIT 1))
ON CONFLICT (environment, story_id) DO NOTHING
)sql",
           {r.environment, story, s.id});
    const auto campaign = c.exec("SELECT id FROM activity.campaign "
                                 "WHERE environment = $1 AND story_id = $2",
                                 {r.environment, story});

    messages::start_run_response out;
    out.campaign = to_id(campaign.value(0, 0));
    out.definition = definition;
    out.scenario_hash = hash;
    const auto run = c.exec(std::string(R"sql(
INSERT INTO activity.run (campaign, scenario_id, definition, scenario_hash,
    tester)
VALUES ($1::bigint, $2, decode($3, 'hex'), decode($4, 'hex'), $5)
RETURNING id, to_char(started_at AT TIME ZONE 'UTC', )sql") +
                                std::string(utc_time) + ")",
                            {number(out.campaign), r.scenario_id, definition, hash, who.subject});
    out.run = to_id(run.value(0, 0));
    out.started_at = run.value(0, 1);

    const auto steps = c.exec("SELECT ord, title, body FROM test.step "
                              "WHERE hash = decode($1, 'hex') ORDER BY ord",
                              {hash});
    for (std::size_t row = 0; row < steps.rows(); ++row) {
        messages::run_step step;
        step.ord = static_cast<std::int32_t>(to_id(steps.value(row, 0)));
        step.title = steps.value(row, 1);
        step.body = steps.value(row, 2);
        out.steps.push_back(std::move(step));
    }
    auto a = action(action_operation::start_run);
    a.run = out.run;
    record(c, who, std::move(a));
    tx.commit();
    return out;
}

void record_step_result(io::connection& c, const db::types::view_filter& v,
                        const domain::caller& who, const messages::step_result_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    const auto run = lock_unfinished_run(c, s, r.run);
    require_step(c, run.scenario_hash, r.step_ord);
    c.exec(R"sql(
INSERT INTO activity.step_result (run, step_ord, outcome, notes)
VALUES ($1::bigint, $2::integer, $3, $4)
ON CONFLICT (run, step_ord)
DO UPDATE SET outcome = excluded.outcome, notes = excluded.notes
)sql",
           {number(r.run), std::to_string(r.step_ord), text_of(r.outcome), r.notes});
    auto a = action(action_operation::record_step_result);
    a.run = r.run;
    a.step_ord = r.step_ord;
    record(c, who, std::move(a));
    tx.commit();
}

void clear_step_result(io::connection& c, const db::types::view_filter& v,
                       const domain::caller& who,
                       const messages::clear_step_result_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    const auto run = lock_unfinished_run(c, s, r.run);
    require_step(c, run.scenario_hash, r.step_ord);
    const auto cleared = c.exec("DELETE FROM activity.step_result "
                                "WHERE run = $1::bigint AND step_ord = $2::integer RETURNING 1",
                                {number(r.run), std::to_string(r.step_ord)});
    if (cleared.rows() != 0) {
        auto a = action(action_operation::clear_step_result);
        a.run = r.run;
        a.step_ord = r.step_ord;
        record(c, who, std::move(a));
    }
    tx.commit();
}

messages::attach_response attach_screenshot(io::connection& c, const db::types::view_filter& v,
                                            const domain::caller& who,
                                            const messages::attach_request& r) {
    require_subject(who);
    if (r.run.has_value() == r.note.has_value())
        reject(reason::invalid, "a screenshot is attached to a run or to a note, and to one "
                                "only");
    if (r.step_ord && !r.run)
        reject(reason::invalid, "a screenshot names a step only on a run");
    if (!std::ranges::contains(image_types, r.media_type))
        reject(reason::invalid, "a screenshot is an image: image/png, image/jpeg, image/gif "
                                "or image/webp, not '" +
                                    r.media_type + "'");
    if (r.bytes.bytes.empty())
        reject(reason::invalid, "the screenshot is empty");
    if (!shows_as(r.media_type, r.bytes.bytes))
        reject(reason::invalid, "the screenshot's bytes are not " + r.media_type +
                                    "; fix: send the media type of the image's format");

    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    if (r.run) {
        const auto run = lock_unfinished_run(c, s, *r.run);
        if (r.step_ord)
            require_step(c, run.scenario_hash, *r.step_ord);
    } else {
        static_cast<void>(lock_note(c, s, *r.note));
    }

    const auto blob = store::ops::blob_id_of(r.bytes.bytes);
    messages::attach_response out;
    out.attachment = store::ops::to_hex(blob);
    c.exec("INSERT INTO activity.attachment (hash, media_type, bytes) "
           "VALUES (decode($1, 'hex'), $2, $3::bytea) ON CONFLICT DO NOTHING",
           {out.attachment, r.media_type, bytea_text(r.bytes.bytes)});
    const std::vector<io::parameter> place{out.attachment, number(r.run), number(r.note),
                                           number(r.step_ord)};
    const auto found = c.exec(R"sql(
SELECT id FROM activity.attached
WHERE attachment = decode($1, 'hex') AND run IS NOT DISTINCT FROM $2::bigint
  AND note IS NOT DISTINCT FROM $3::bigint
  AND step_ord IS NOT DISTINCT FROM $4::integer
)sql",
                              place);
    if (found.rows() != 0) {
        out.attached = to_id(found.value(0, 0));
        if (r.caption)
            c.exec("UPDATE activity.attached SET caption = $2 "
                   "WHERE id = $1::bigint",
                   {number(out.attached), r.caption});
    } else {
        auto values = place;
        values.push_back(r.caption);
        out.attached = to_id(c.exec(R"sql(
INSERT INTO activity.attached (attachment, run, note, step_ord, caption)
VALUES (decode($1, 'hex'), $2::bigint, $3::bigint, $4::integer, $5)
RETURNING id
)sql",
                                    values)
                                 .value(0, 0));
    }
    auto a = action(action_operation::attach_screenshot);
    a.run = r.run;
    a.note = r.note;
    a.step_ord = r.step_ord;
    a.attachment = blob;
    record(c, who, std::move(a));
    tx.commit();
    return out;
}

messages::add_note_response add_note(io::connection& c, const db::types::view_filter& v,
                                     const domain::caller& who,
                                     const std::vector<std::string>& kinds,
                                     const messages::add_note_request& r) {
    require_subject(who);
    if (!std::ranges::contains(kinds, r.kind)) {
        std::string known;
        for (const auto& k : kinds)
            known += (known.empty() ? "" : ", ") + k;
        reject(reason::invalid, "no note kind '" + r.kind + "'; the project's kinds are: " +
                                    (known.empty() ? "none; fix: list them under * Note "
                                                     "kinds in .compass.org"
                                                   : known));
    }
    if (blank(r.text))
        reject(reason::invalid, "a note has text");
    if (r.step_ord && !r.scenario_id)
        reject(reason::invalid, "a note names a step only with its scenario");

    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    const auto campaign = c.exec("SELECT ca.story_id FROM activity.campaign ca\n"
                                 "WHERE ca.id = $1::bigint AND ca.environment = $2\n"
                                 "  AND " + sees_document(v, "$3", "ca.story_id"),
                                 {number(r.campaign), r.environment, s.id});
    if (campaign.rows() == 0)
        reject(reason::not_found, "the environment " + r.environment + " has no campaign " +
                                      number(r.campaign) + " in this view");
    const std::string story(campaign.value(0, 0));
    if (r.scenario_id) {
        const auto found =
            c.exec("SELECT encode(sc.hash, 'hex') FROM test.scenario sc\n"
                   "JOIN corpus.placement p ON p.hash = sc.hash AND p.environment = $1::bigint\n"
                   "JOIN corpus.document d ON d.hash = sc.hash\n"
                   "WHERE sc.org_id = $3 AND sc.story_id = $2 AND (" + v.condition + ")\n"
                   "ORDER BY p.path LIMIT 1",
                   {s.id, story, *r.scenario_id});
        if (found.rows() == 0)
            reject(reason::invalid, "scenario " + *r.scenario_id +
                                        " is not a scenario of the campaign's story " + story +
                                        " in " + r.environment);
        if (r.step_ord)
            require_step(c, std::string(found.value(0, 0)), *r.step_ord);
    }
    const auto id = c.exec(R"sql(
INSERT INTO activity.note (campaign, scenario_id, step_ord, kind, text,
    author)
VALUES ($1::bigint, $2, $3::integer, $4, $5, $6)
RETURNING id
)sql",
                           {number(r.campaign), r.scenario_id, number(r.step_ord), r.kind, r.text,
                            who.subject});
    messages::add_note_response out;
    out.note = to_id(id.value(0, 0));
    auto a = action(action_operation::add_note);
    a.note = out.note;
    record(c, who, std::move(a));
    tx.commit();
    return out;
}

void address_note(io::connection& c, const db::types::view_filter& v, const domain::caller& who,
                  const messages::address_note_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    if (!lock_note(c, s, r.note))
        reject(reason::conflict, "note " + number(r.note) + " is already addressed");
    c.exec(R"sql(
UPDATE activity.note
SET state = 'addressed', reply = $2, addressed_by = $3, addressed_at = now()
WHERE id = $1::bigint
)sql",
           {number(r.note), r.reply, who.subject});
    auto a = action(action_operation::address_note);
    a.note = r.note;
    record(c, who, std::move(a));
    tx.commit();
}

messages::finish_run_response finish_run(io::connection& c, const db::types::view_filter& v,
                                         const domain::caller& who,
                                         const messages::finish_run_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto s = scope_of(c, v, r.environment);
    const auto run = lock_unfinished_run(c, s, r.run);
    const auto steps = c.exec(R"sql(
SELECT st.ord, sr.outcome FROM test.step st
LEFT JOIN activity.step_result sr ON sr.run = $2::bigint
    AND sr.step_ord = st.ord
WHERE st.hash = decode($1, 'hex')
ORDER BY st.ord
)sql",
                              {run.scenario_hash, number(r.run)});
    std::vector<std::int32_t> ords;
    std::vector<std::optional<db::types::step_outcome>> outcomes;
    for (std::size_t row = 0; row < steps.rows(); ++row) {
        ords.push_back(static_cast<std::int32_t>(to_id(steps.value(row, 0))));
        if (steps.is_null(row, 1))
            outcomes.emplace_back();
        else
            outcomes.emplace_back(step_outcome_of(steps.value(row, 1)));
    }
    const auto outcome = db::ops::derive_run_outcome(outcomes);
    if (!outcome) {
        std::string missing;
        for (const auto i : outcome.error())
            missing += (missing.empty() ? "" : ", ") +
                std::to_string(ords[static_cast<std::size_t>(i)]);
        reject(reason::invalid, "run " + number(r.run) +
                                    " has steps with no result and none failed or blocked: " +
                                    missing);
    }

    const std::string text(db::types::to_string(*outcome));
    messages::finish_run_response out;
    assign_text(out.outcome, text);
    const auto done = c.exec(std::string(R"sql(
UPDATE activity.run SET finished_at = now(), outcome = $2
WHERE id = $1::bigint
RETURNING to_char(finished_at AT TIME ZONE 'UTC', )sql") +
                                 std::string(utc_time) + ")",
                             {number(r.run), text});
    out.finished_at = done.value(0, 0);
    auto a = action(action_operation::finish_run);
    a.run = r.run;
    record(c, who, std::move(a));
    tx.commit();
    return out;
}

void record_sync(io::connection& c, const domain::caller& who, const std::string& environment) {
    require_subject(who);
    io::transaction tx(c);
    auto a = action(action_operation::sync_environment);
    a.environment = environment;
    record(c, who, std::move(a));
    tx.commit();
}

}
