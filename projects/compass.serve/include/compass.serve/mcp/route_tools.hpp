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
 * Template: masd_cpp_http_service_mcp_route_tools.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_SERVE_MCP_ROUTE_TOOLS_HPP
#define COMPASS_SERVE_MCP_ROUTE_TOOLS_HPP

#include "compass.serve/mcp/tools.hpp"
#include "compass.serve/net/router.hpp"

namespace compass::serve::mcp {

/**
 * @brief One direct tool per route of a router: the route's tool name, its
 * summary as the title, its description, its input schema and MCP's hints
 * from whether it writes, is destructive and is idempotent.
 *
 * A call reads the caller the route needs from the request, as the route
 * does, and runs the route's tool call, which runs the route's own handler.
 * A refusal answers a result with is_error set whose text is the refusal's
 * body, the one HTTP answers. The tools are the routes the router holds when
 * asked, so a route added later is listed without a change here; a transport
 * is no tool.
 */
class route_tools final : public tool_provider {
public:
    /// The router must outlive the provider.
    explicit route_tools(const net::router& r);

    [[nodiscard]] std::vector<tool> list(const domain::http_request& caller) const override;

    boost::asio::awaitable<std::optional<tool_result>>
    call(const domain::http_request& caller,
         std::string name,
         compass::db::codec::json_value arguments) const override;

private:
    const net::router& router_;
};

}

#endif
