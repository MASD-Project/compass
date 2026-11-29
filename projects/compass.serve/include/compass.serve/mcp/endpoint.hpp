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
 * Template: masd_cpp_http_service_mcp_endpoint.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_SERVE_MCP_ENDPOINT_HPP
#define COMPASS_SERVE_MCP_ENDPOINT_HPP

#include "compass.serve/domain/http_request.hpp"
#include "compass.serve/domain/http_response.hpp"
#include "compass.serve/mcp/session_registry.hpp"
#include "compass.serve/mcp/tools.hpp"
#include <boost/asio/awaitable.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace compass::serve::net {
class router;
}

namespace compass::serve::mcp {

/**
 * @brief What an MCP endpoint states about itself, and whom it serves.
 */
struct endpoint_options final {
    std::string server_name;
    std::string server_version;
    std::string instructions;
    /**
     * @brief The origins a browser may call from, beside this machine's own.
     *
     * A request that names any other origin is refused, against DNS rebinding;
     * a client that is not a browser names none.
     */
    std::vector<std::string> allowed_origins;
    /**
     * @brief Whether the service answers local callers, with no gateway.
     *
     * Only then does a tool call that names no Compass-Actor take the actor
     * mcp: and the client's name; behind a gateway the gateway names it.
     */
    bool local = false;
};

/**
 * @brief MCP's Streamable HTTP transport, served at one path.
 *
 * POST carries one JSON-RPC 2.0 message and is answered with JSON. GET is
 * answered with 405, because the server sends nothing unasked. DELETE ends a
 * session. The methods served are initialize, notifications/initialized, ping,
 * tools/list and tools/call; every other method is answered as not found.
 * The server admits a request before the endpoint sees it, so the caller its
 * headers name is the session's owner. A tool call takes the caller from the
 * headers and, when they name no agent, the actor mcp: and the client's name
 * from initialize.
 */
class endpoint final {
public:
    /// The latest protocol revision served, answered to a client that asks
    /// for one this endpoint does not serve.
    static constexpr std::string_view latest_version = "2025-11-25";

    endpoint(std::shared_ptr<const tool_provider> tools,
             endpoint_options options,
             std::shared_ptr<session_registry> sessions = std::make_shared<session_registry>());

    [[nodiscard]] boost::asio::awaitable<domain::http_response>
    post(const domain::http_request& req) const;

    [[nodiscard]] domain::http_response get(const domain::http_request& req) const;

    [[nodiscard]] domain::http_response remove(const domain::http_request& req) const;

    /**
     * @brief Whether a protocol revision is one this endpoint serves.
     */
    [[nodiscard]] static bool serves_version(std::string_view version);

private:
    [[nodiscard]] std::optional<domain::http_response>
    refusal(const domain::http_request& req) const;

    std::shared_ptr<const tool_provider> tools_;
    endpoint_options options_;
    std::shared_ptr<session_registry> sessions_;
};

/**
 * @brief Serves an endpoint at /mcp.
 *
 * The routes are MCP's transport: they change nothing themselves, and each
 * call they carry reaches its own route's handler, so they declare no tool
 * and write nothing.
 */
void register_routes(const std::shared_ptr<const endpoint>& served, net::router& router);

}

#endif
