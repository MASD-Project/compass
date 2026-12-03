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
 * Template: masd_cpp_http_routes.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_HTTP_ROUTES_AGENT_SESSIONS_ROUTES_HPP
#define COMPASS_HTTP_ROUTES_AGENT_SESSIONS_ROUTES_HPP

#include <functional>
#include "compass.http/domain/caller.hpp"
#include "compass.http/messages/agent_sessions_protocol.hpp"
#include "compass.http/net/router.hpp"

namespace compass::http::routes {

/**
 * @brief What answers create_agent_session: Create a conversation with the compass agent.
 */
using create_agent_session_handler = std::function<compass::http::messages::create_agent_session_response(
    const domain::caller&, const compass::http::messages::create_agent_session_request&)>;

/**
 * @brief Adds POST /v1/{environment}/agent/sessions, the tool create_agent_session, to @p r, answered by
 * @p h.
 */
void add_create_agent_session(net::router& r, create_agent_session_handler h);

/**
 * @brief What answers list_agent_sessions: List the caller's conversations with the compass agent.
 */
using list_agent_sessions_handler = std::function<compass::http::messages::list_agent_sessions_response(
    const domain::caller&, const compass::http::messages::list_agent_sessions_request&)>;

/**
 * @brief Adds GET /v1/{environment}/agent/sessions, the tool list_agent_sessions, to @p r, answered by
 * @p h.
 */
void add_list_agent_sessions(net::router& r, list_agent_sessions_handler h);

/**
 * @brief What answers get_agent_session: Read a conversation with the compass agent.
 */
using get_agent_session_handler = std::function<compass::http::messages::get_agent_session_response(
    const domain::caller&, const compass::http::messages::get_agent_session_request&)>;

/**
 * @brief Adds GET /v1/{environment}/agent/sessions/{session}, the tool get_agent_session, to @p r, answered by
 * @p h.
 */
void add_get_agent_session(net::router& r, get_agent_session_handler h);

/**
 * @brief What answers delete_agent_session: Delete a conversation with the compass agent.
 */
using delete_agent_session_handler = std::function<void(
    const domain::caller&, const compass::http::messages::delete_agent_session_request&)>;

/**
 * @brief Adds DELETE /v1/{environment}/agent/sessions/{session}, the tool delete_agent_session, to @p r, answered by
 * @p h.
 */
void add_delete_agent_session(net::router& r, delete_agent_session_handler h);

/**
 * @brief What answers ask_agent_session: Ask the compass agent in a conversation.
 */
using ask_agent_session_handler = std::function<domain::http_response(
    const domain::caller&, const compass::http::messages::agent_session_ask_request&)>;

/**
 * @brief Adds POST /v1/{environment}/agent/sessions/{session}/ask, the tool ask_agent_session, to @p r, answered by
 * @p h.
 */
void add_ask_agent_session(net::router& r, ask_agent_session_handler h);

}

#endif
