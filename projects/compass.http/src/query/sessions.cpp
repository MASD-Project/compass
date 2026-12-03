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
#include "compass.http/query/sessions.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <utility>
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.http/query/writes.hpp"

namespace compass::http::query {

namespace {

namespace io = db::io;
using reason = rejected_write::reason;

constexpr std::string_view utc_time = "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'";

std::string utc(std::string_view column) {
    return "coalesce(to_char(" + std::string(column) + " AT TIME ZONE 'UTC', " +
        std::string(utc_time) + "), '')";
}

bool blank(std::string_view s) {
    return s.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

void require_subject(const domain::caller& who) {
    if (blank(who.subject))
        throw rejected_write(reason::no_subject,
                             "The request names no subject in Compass-Subject.");
}

[[noreturn]] void reject(reason why, const std::string& what) {
    throw rejected_write(why, what);
}

std::string number(std::int64_t v) {
    return std::to_string(v);
}

std::int64_t to_id(std::string_view text) {
    std::int64_t v = 0;
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}

std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

/**
 * @brief @p text cut to @p limit code points, on a UTF-8 character's
 * boundary. Every byte that starts no continuation byte starts a character.
 */
std::string clip_code_points(std::string_view text, std::size_t limit) {
    std::size_t at = 0;
    for (std::size_t points = 0; at < text.size() && points < limit; ++points) {
        ++at;
        while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80)
            ++at;
    }
    return std::string(text.substr(0, at));
}

std::optional<std::string> title_given(const std::optional<std::string>& given) {
    if (!given)
        return std::nullopt;
    const auto text = trimmed(*given);
    if (text.empty())
        return std::nullopt;
    return clip_code_points(text, 200);
}

std::optional<std::string> title_asked(std::string_view question) {
    const auto text = trimmed(question);
    if (text.empty())
        return std::nullopt;
    return clip_code_points(text, 80);
}

template <typename Event>
Event read_event(std::string_view text, std::string_view what, std::int64_t turn) {
    try {
        return db::codec::wire_traits<Event>::read_json(text);
    } catch (const std::exception& e) {
        throw io::error("agent.agent_turn " + std::to_string(turn) + " holds a " +
                            std::string(what) + " that is not the event compass wrote: " + e.what(),
                        "");
    }
}

std::string status_of(agent::turn_end end) {
    switch (end) {
    case agent::turn_end::done: return "done";
    case agent::turn_end::failed: return "failed";
    case agent::turn_end::stopped: return "stopped";
    }
    return "stopped";
}

}

messages::create_agent_session_response create_agent_session(
    io::connection& c, const domain::caller& who,
    const messages::create_agent_session_request& r) {
    require_subject(who);
    static_cast<void>(db::query::find_environment(c, r.environment));
    const auto title = title_given(r.title);
    const auto rows = c.exec(
        "INSERT INTO agent.agent_session (environment, subject, actor, view_name, title)\n"
        "VALUES ($1, $2, $3, $4, $5)\nRETURNING id, " + utc("created_at"),
        {r.environment, who.subject, who.actor, who.view, title});
    messages::create_agent_session_response out;
    out.session = to_id(rows.value(0, 0));
    out.created_at = std::string(rows.value(0, 1));
    return out;
}

messages::list_agent_sessions_response list_agent_sessions(
    io::connection& c, const domain::caller& who,
    const messages::list_agent_sessions_request& r) {
    require_subject(who);
    const auto rows = c.exec(
        "SELECT s.id, coalesce(s.title, ''), " + utc("s.created_at") + ", " +
            utc("s.updated_at") + ", count(t.id)\n"
            "FROM agent.agent_session s\n"
            "LEFT JOIN agent.agent_turn t ON t.session_id = s.id\n"
            "WHERE s.environment = $1 AND s.subject = $2 AND s.view_name = $3\n"
            "GROUP BY s.id\n"
            "ORDER BY s.updated_at DESC, s.id DESC\n"
            "LIMIT $4::bigint OFFSET $5::bigint",
        {r.environment, who.subject, who.view, std::to_string(r.limit),
         std::to_string(r.offset)});
    messages::list_agent_sessions_response out;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        messages::agent_session_summary s;
        s.session = to_id(rows.value(row, 0));
        s.title = std::string(rows.value(row, 1));
        s.created_at = std::string(rows.value(row, 2));
        s.updated_at = std::string(rows.value(row, 3));
        std::uint32_t turns = 0;
        const auto count = rows.value(row, 4);
        std::from_chars(count.data(), count.data() + count.size(), turns);
        s.turns = turns;
        out.sessions.push_back(std::move(s));
    }
    return out;
}

std::optional<messages::get_agent_session_response> get_agent_session(
    io::connection& c, const domain::caller& who,
    const messages::get_agent_session_request& r) {
    require_subject(who);
    io::transaction tx(c, io::transaction::snapshot);
    const auto session = c.exec(
        "SELECT s.id, s.environment, coalesce(s.title, ''), " + utc("s.created_at") + ", " +
            utc("s.updated_at") + "\n"
            "FROM agent.agent_session s\n"
            "WHERE s.id = $1::bigint AND s.environment = $2 AND s.subject = $3\n"
            "  AND s.view_name = $4",
        {number(r.session), r.environment, who.subject, who.view});
    if (session.rows() == 0)
        return std::nullopt;
    messages::get_agent_session_response out;
    out.session = to_id(session.value(0, 0));
    out.environment = std::string(session.value(0, 1));
    out.title = std::string(session.value(0, 2));
    out.created_at = std::string(session.value(0, 3));
    out.updated_at = std::string(session.value(0, 4));
    const auto turns = c.exec(
        "SELECT id, ord, question, " + utc("asked_at") +
            ", retrieval::text, answer, thought, status, done::text, failure::text\n"
            "FROM agent.agent_turn\n"
            "WHERE session_id = $1::bigint\n"
            "ORDER BY ord",
        {number(out.session)});
    for (std::size_t row = 0; row < turns.rows(); ++row) {
        messages::agent_turn t;
        t.id = to_id(turns.value(row, 0));
        std::from_chars(turns.value(row, 1).data(),
                        turns.value(row, 1).data() + turns.value(row, 1).size(), t.ord);
        t.question = std::string(turns.value(row, 2));
        t.asked_at = std::string(turns.value(row, 3));
        t.retrieval = read_event<messages::agent_passages_event>(
            turns.value(row, 4), "retrieval", t.id);
        t.answer = std::string(turns.value(row, 5));
        t.thought = std::string(turns.value(row, 6));
        t.status = messages::agent_turn_status_of(turns.value(row, 7))
                       .value_or(messages::agent_turn_status::streaming);
        if (!turns.is_null(row, 8))
            t.done = read_event<messages::agent_done_event>(
                turns.value(row, 8), "done event", t.id);
        if (!turns.is_null(row, 9))
            t.failure = read_event<messages::agent_failure_event>(
                turns.value(row, 9), "failure event", t.id);
        out.turns.push_back(std::move(t));
    }
    return out;
}

void delete_agent_session(io::connection& c, const domain::caller& who,
                          const messages::delete_agent_session_request& r) {
    require_subject(who);
    io::transaction tx(c);
    const auto deleted = c.exec(
        "DELETE FROM agent.agent_session\n"
        "WHERE id = $1::bigint AND environment = $2 AND subject = $3 AND view_name = $4",
        {number(r.session), r.environment, who.subject, who.view});
    if (deleted.affected() == 0) {
        const auto elsewhere =
            c.exec("SELECT 1 FROM agent.agent_session WHERE id = $1::bigint",
                   {number(r.session)});
        if (elsewhere.rows() > 0)
            reject(reason::not_found, "the caller owns no session " + number(r.session) +
                                          " in the environment " + r.environment);
    }
    tx.commit();
}

std::optional<agent_session_state> load_agent_session(
    io::connection& c, const domain::caller& who, std::string_view environment,
    std::int64_t session, std::size_t max_turns) {
    require_subject(who);
    io::transaction tx(c, io::transaction::snapshot);
    const auto row = c.exec(
        "SELECT environment, coalesce(title, '')\n"
        "FROM agent.agent_session\n"
        "WHERE id = $1::bigint AND environment = $2 AND subject = $3 AND view_name = $4",
        {number(session), std::string(environment), who.subject, who.view});
    if (row.rows() == 0)
        return std::nullopt;
    agent_session_state out;
    out.environment = std::string(row.value(0, 0));
    out.title = std::string(row.value(0, 1));
    const auto history = c.exec(
        "SELECT question, answer FROM agent.agent_turn\n"
        "WHERE session_id = $1::bigint AND status = 'done'\n"
        "ORDER BY ord DESC LIMIT $2::bigint",
        {number(session), std::to_string(max_turns)});
    for (std::size_t r = history.rows(); r > 0; --r)
        out.history.push_back({std::string(history.value(r - 1, 0)),
                               std::string(history.value(r - 1, 1))});
    const auto last = c.exec(
        "SELECT question FROM agent.agent_turn\n"
        "WHERE session_id = $1::bigint\n"
        "ORDER BY ord DESC LIMIT 1",
        {number(session)});
    if (last.rows() > 0)
        out.last_question = std::string(last.value(0, 0));
    const auto done = c.exec(
        "SELECT count(*) FROM agent.agent_turn\n"
        "WHERE session_id = $1::bigint AND status = 'done'",
        {number(session)});
    if (done.rows() > 0)
        std::from_chars(done.value(0, 0).data(), done.value(0, 0).data() + done.value(0, 0).size(),
                        out.done_turns);
    return out;
}

agent_begin_turn begin_agent_turn(io::connection& c, const domain::caller& who,
                                  std::string_view environment, std::int64_t session,
                                  std::string_view question,
                                  std::string_view retrieval_json,
                                  std::string_view model) {
    require_subject(who);
    io::transaction tx(c);
    const auto owned = c.exec(
        "SELECT id FROM agent.agent_session\n"
        "WHERE id = $1::bigint AND environment = $2 AND subject = $3 AND view_name = $4\n"
        "FOR UPDATE",
        {number(session), std::string(environment), who.subject, who.view});
    if (owned.rows() == 0)
        reject(reason::not_found, "the caller owns no session " + number(session) +
                                      " in the environment " + std::string(environment));
    const auto next = c.exec(
        "SELECT coalesce(max(ord), 0) + 1 FROM agent.agent_turn WHERE session_id = $1::bigint",
        {number(session)});
    agent_begin_turn out;
    out.ord = static_cast<std::int32_t>(to_id(next.value(0, 0)));
    c.exec("UPDATE agent.agent_session\n"
           "SET title = coalesce(title, $2), updated_at = now()\n"
           "WHERE id = $1::bigint",
           {number(session), title_asked(question)});
    const auto inserted = c.exec(
        "INSERT INTO agent.agent_turn\n"
        "    (session_id, ord, question, asked_at, retrieval, model, actor)\n"
        "VALUES ($1::bigint, $2::integer, $3, now(), $4::jsonb, $5, $6)\n"
        "RETURNING id",
        {number(session), std::to_string(out.ord), std::string(question),
         std::string(retrieval_json), std::string(model), who.actor});
    out.turn = to_id(inserted.value(0, 0));
    tx.commit();
    return out;
}

void save_agent_partial(io::connection& c, std::int64_t turn, std::string_view answer,
                        std::string_view thought) {
    io::transaction tx(c);
    c.exec("UPDATE agent.agent_turn\n"
           "SET answer = $2, thought = $3, updated_at = now()\n"
           "WHERE id = $1::bigint AND status = 'streaming'",
           {number(turn), std::string(answer), std::string(thought)});
    tx.commit();
}

void finish_agent_turn(io::connection& c, const agent::turn_record& r) {
    std::optional<std::string> done;
    std::optional<std::string> failure;
    if (r.end == agent::turn_end::done && r.done)
        done = db::codec::wire_traits<messages::agent_done_event>::write_json(*r.done);
    if (r.end == agent::turn_end::failed && r.failure)
        failure = db::codec::wire_traits<messages::agent_failure_event>::write_json(*r.failure);
    io::transaction tx(c);
    c.exec("UPDATE agent.agent_turn\n"
           "SET answer = $2, thought = $3, status = $4, done = $5::jsonb, failure = $6::jsonb,\n"
           "    updated_at = now()\n"
           "WHERE id = $1::bigint AND status = 'streaming'",
           {number(r.turn), r.answer, r.thought, status_of(r.end), done, failure});
    tx.commit();
}

std::uint32_t recover_agent_turns(io::connection& c) {
    const auto settled = c.exec(
        "UPDATE agent.agent_turn SET status = 'cut', updated_at = now()\n"
        "WHERE status = 'streaming'");
    return static_cast<std::uint32_t>(settled.affected());
}

}
