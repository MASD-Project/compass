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
#ifndef COMPASS_HTTP_QUERY_SESSIONS_HPP
#define COMPASS_HTTP_QUERY_SESSIONS_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.http/agent/turn.hpp"
#include "compass.http/domain/caller.hpp"
#include "compass.http/messages/agent_sessions_protocol.hpp"
#include "compass.http/ops/agent.hpp"

/**
 * @file sessions.hpp
 * @brief The conversations with the compass agent: their create, list, read
 * and delete, and the turns an ask writes. Every statement filters the
 * session by the triple the caller names, =environment=, =subject= and
 * =view_name=; a row of another triple is not found, as an absent row is.
 * All of a call's SQL runs in one short transaction, never while
 * llama-server answers.
 */
namespace compass::http::query {

/**
 * @brief A session as the ask reads it: its title, its done exchanges,
 * oldest first, and the last question asked in it, for a follow-up's
 * retrieval. The retrieval itself runs in the caller's view, in the same
 * snapshot.
 */
struct agent_session_state {
    std::string environment;
    std::string title;
    std::vector<ops::agent_exchange> history;
    std::string last_question;
    /// Every done exchange the session holds, including those the history
    /// window does not carry.
    std::uint32_t done_turns = 0;
};

/// The turn an ask opened: its row and its place in the session.
struct agent_begin_turn {
    std::int64_t turn = 0;
    std::int32_t ord = 0;
};

[[nodiscard]] messages::create_agent_session_response create_agent_session(
    db::io::connection& c, const domain::caller& who,
    const messages::create_agent_session_request& r);

[[nodiscard]] messages::list_agent_sessions_response list_agent_sessions(
    db::io::connection& c, const domain::caller& who,
    const messages::list_agent_sessions_request& r);

[[nodiscard]] std::optional<messages::get_agent_session_response> get_agent_session(
    db::io::connection& c, const domain::caller& who,
    const messages::get_agent_session_request& r);

/// Deletes the caller's session; another caller's answers not found, as a
/// create under its id did.
void delete_agent_session(db::io::connection& c, const domain::caller& who,
                          const messages::delete_agent_session_request& r);

/**
 * @brief The session and what an ask needs from it, or nothing when the
 * triple does not own it. @p max_turns bounds the done exchanges read.
 * @throws db::io::error when a stored event is not the JSON it should be.
 */
[[nodiscard]] std::optional<agent_session_state> load_agent_session(
    db::io::connection& c, const domain::caller& who, std::string_view environment,
    std::int64_t session, std::size_t max_turns);

/**
 * @brief Locks the session and inserts its next exchange as =streaming=,
 * with the retrieval event the stream will send, the model and the actor.
 * The session is titled from its first question when it has no title.
 * @throws query::rejected_write not_found when the triple does not own it.
 */
[[nodiscard]] agent_begin_turn begin_agent_turn(
    db::io::connection& c, const domain::caller& who, std::string_view environment,
    std::int64_t session, std::string_view question, std::string_view retrieval_json,
    std::string_view model);

/// Replaces the answer and reasoning of a streaming turn with the snapshot
/// taken so far.
void save_agent_partial(db::io::connection& c, std::int64_t turn,
                        std::string_view answer, std::string_view thought);

/**
 * @brief Settles a streaming turn with its answer and end. A turn already
 * settled, or deleted with its session, is left as it is, so a late record
 * changes nothing.
 */
void finish_agent_turn(db::io::connection& c, const agent::turn_record& r);

/**
 * @brief Marks every turn left =streaming= as =cut=: the answer of a
 * process that stopped without settling it. Meant for startup, before the
 * service answers. @returns how many rows it settled.
 */
[[nodiscard]] std::uint32_t recover_agent_turns(db::io::connection& c);

}

#endif
