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
#ifndef COMPASS_CLI_CONFIG_SERVE_SETTINGS_HPP
#define COMPASS_CLI_CONFIG_SERVE_SETTINGS_HPP

#include <expected>
#include <string>
#include <string_view>
#include "compass.cli/config/local_settings.hpp"
#include "compass.http/app/http_server.hpp"
#include "compass.http/types/settings.hpp"

namespace compass::cli::config {

/**
 * @brief Everything compass serve runs with: the service's settings, the
 * server's address and the database it reads.
 */
struct serve_settings {
    http::types::settings service;
    http::app::server_options server;
    std::string database;
};

/**
 * @brief Sets @p into's host and port from @p server, written host:port.
 * @return why it is not an address, when it is not.
 */
[[nodiscard]] std::expected<void, std::string> parse_agent_server(
    std::string_view server, http::types::agent_settings& into);

/**
 * @brief The settings of compass serve, from the configuration page
 * @p repository_text and this machine's @p local settings, with
 * @p listen, the --listen flag, over both.
 *
 * The page's =* Serve= table, | setting | value |, may set listen,
 * agent_server, the host:port of the agent's llama-server, and agent_model,
 * the model file it is started with; its
 * =* Views= table, | view | documents |, the views, else the default views,
 * and its =* Note kinds= table, | kind | meaning |, the kinds a note may
 * have. The local settings give the database, the gateway's secret, and a
 * listen address over the page's. With no secret there is no gateway, and a
 * request that names no view reads as @p local_subject through the team
 * view.
 * @return why the settings do not fit together, when they do not.
 */
[[nodiscard]] std::expected<serve_settings, std::string> read_serve_settings(
    std::string_view repository_text, const local_settings& local,
    std::string_view listen, std::string_view local_subject);

}

#endif
