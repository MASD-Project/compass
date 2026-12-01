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
#ifndef COMPASS_HTTP_ROUTES_AGENT_ROUTES_HPP
#define COMPASS_HTTP_ROUTES_AGENT_ROUTES_HPP

#include <functional>
#include "compass.http/domain/caller.hpp"
#include "compass.http/messages/agent_protocol.hpp"
#include "compass.http/net/router.hpp"

namespace compass::http::routes {

/**
 * @brief What answers get_agent_answer: Ask the compass agent.
 */
using get_agent_answer_handler = std::function<domain::http_response(
    const domain::caller&, const compass::http::messages::agent_request&)>;

/**
 * @brief Adds GET /v1/{environment}/agent, the tool get_agent_answer, to @p r, answered by
 * @p h.
 */
void add_get_agent_answer(net::router& r, get_agent_answer_handler h);

/**
 * @brief What answers get_agent: Show the compass agent's model.
 */
using get_agent_handler = std::function<compass::http::messages::agent_status_response(
    const domain::caller&, const compass::http::messages::agent_status_request&)>;

/**
 * @brief Adds GET /v1/agent, the tool get_agent, to @p r, answered by
 * @p h.
 */
void add_get_agent(net::router& r, get_agent_handler h);

}

#endif
