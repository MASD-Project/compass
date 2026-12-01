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
#ifndef COMPASS_HTTP_ROUTES_TESTING_QUERIES_ROUTES_HPP
#define COMPASS_HTTP_ROUTES_TESTING_QUERIES_ROUTES_HPP

#include <functional>
#include "compass.http/domain/caller.hpp"
#include "compass.http/messages/testing_queries_protocol.hpp"
#include "compass.http/net/router.hpp"

namespace compass::http::routes {

/**
 * @brief What answers get_sprint_state: Show a sprint's state.
 */
using get_sprint_state_handler = std::function<compass::http::messages::sprint_state_response(
    const domain::caller&, const compass::http::messages::sprint_state_request&)>;

/**
 * @brief Adds GET /v1/{environment}/sprint, the tool get_sprint_state, to @p r, answered by
 * @p h.
 */
void add_get_sprint_state(net::router& r, get_sprint_state_handler h);

/**
 * @brief What answers list_scenarios_to_test: Show what needs testing.
 */
using list_scenarios_to_test_handler = std::function<compass::http::messages::testing_response(
    const domain::caller&, const compass::http::messages::what_needs_testing_request&)>;

/**
 * @brief Adds GET /v1/{environment}/testing, the tool list_scenarios_to_test, to @p r, answered by
 * @p h.
 */
void add_list_scenarios_to_test(net::router& r, list_scenarios_to_test_handler h);

/**
 * @brief What answers get_work_item: Show a story or a task.
 */
using get_work_item_handler = std::function<compass::http::messages::work_item_response(
    const domain::caller&, const compass::http::messages::work_item_request&)>;

/**
 * @brief Adds GET /v1/{environment}/work_items/{id}, the tool get_work_item, to @p r, answered by
 * @p h.
 */
void add_get_work_item(net::router& r, get_work_item_handler h);

/**
 * @brief What answers list_backlog: Show the product backlog.
 */
using list_backlog_handler = std::function<compass::http::messages::backlog_response(
    const domain::caller&, const compass::http::messages::backlog_request&)>;

/**
 * @brief Adds GET /v1/{environment}/backlog, the tool list_backlog, to @p r, answered by
 * @p h.
 */
void add_list_backlog(net::router& r, list_backlog_handler h);

/**
 * @brief What answers get_sprint_charts: Show a sprint's charts.
 */
using get_sprint_charts_handler = std::function<compass::http::messages::sprint_charts_response(
    const domain::caller&, const compass::http::messages::sprint_charts_request&)>;

/**
 * @brief Adds GET /v1/{environment}/sprint/charts, the tool get_sprint_charts, to @p r, answered by
 * @p h.
 */
void add_get_sprint_charts(net::router& r, get_sprint_charts_handler h);

/**
 * @brief What answers get_run: Read a test run.
 */
using get_run_handler = std::function<compass::http::messages::get_run_response(
    const domain::caller&, const compass::http::messages::get_run_request&)>;

/**
 * @brief Adds GET /v1/{environment}/runs/{run}, the tool get_run, to @p r, answered by
 * @p h.
 */
void add_get_run(net::router& r, get_run_handler h);

/**
 * @brief What answers list_notes: List a campaign's notes.
 */
using list_notes_handler = std::function<compass::http::messages::list_notes_response(
    const domain::caller&, const compass::http::messages::list_notes_request&)>;

/**
 * @brief Adds GET /v1/{environment}/campaigns/{campaign}/notes, the tool list_notes, to @p r, answered by
 * @p h.
 */
void add_list_notes(net::router& r, list_notes_handler h);

/**
 * @brief What answers get_attachment: Read an attached screenshot.
 */
using get_attachment_handler = std::function<compass::http::messages::get_attachment_response(
    const domain::caller&, const compass::http::messages::get_attachment_request&)>;

/**
 * @brief Adds GET /v1/{environment}/attachments/{attached}, the tool get_attachment, to @p r, answered by
 * @p h.
 */
void add_get_attachment(net::router& r, get_attachment_handler h);

/**
 * @brief What answers get_scenario: Show a test scenario and its runs.
 */
using get_scenario_handler = std::function<compass::http::messages::get_scenario_response(
    const domain::caller&, const compass::http::messages::get_scenario_request&)>;

/**
 * @brief Adds GET /v1/{environment}/scenarios/{id}, the tool get_scenario, to @p r, answered by
 * @p h.
 */
void add_get_scenario(net::router& r, get_scenario_handler h);

}

#endif
