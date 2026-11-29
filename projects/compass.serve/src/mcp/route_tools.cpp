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
 * Template: masd_cpp_http_service_mcp_route_tools_impl.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.serve/mcp/route_tools.hpp"

#include "compass.serve/domain/refusal.hpp"
#include "compass.serve/net/answer.hpp"
#include <algorithm>
#include <exception>
#include <iostream>

namespace compass::serve::mcp {

namespace {

tool_result refused(domain::http_status status, const std::string& code,
                    const std::string& message) {
    return {.text = domain::http_response::api_error(status, code, message).body,
            .is_error = true,
            .structured = true};
}

}

route_tools::route_tools(const net::router& r) : router_(r) {}

std::vector<tool> route_tools::list(const domain::http_request&) const {
    std::vector<tool> out;
    for (const auto& route : router_.routes()) {
        if (!route.tool_call)
            continue;
        const auto& c = route.catalogue;
        out.push_back({.name = c.tool,
                       .title = c.summary,
                       .description = c.description,
                       .input_schema = route.input_schema,
                       .read_only = !c.writes,
                       .destructive = c.writes && c.destructive,
                       .idempotent = !c.writes || c.idempotent});
    }
    return out;
}

boost::asio::awaitable<std::optional<tool_result>>
route_tools::call(const domain::http_request& caller,
                  std::string name,
                  compass::db::codec::json_value arguments) const {
    const auto& routes = router_.routes();
    const auto found = std::ranges::find_if(routes, [&](const domain::route& r) {
        return r.tool_call && r.catalogue.tool == name;
    });
    if (found == routes.end())
        co_return std::nullopt;
    tool_result out;
    try {
        const auto c = net::caller_of(caller, found->caller);
        out = {.text = found->tool_call(c, arguments.exists() ? arguments.write() : "{}"),
               .structured = true};
    } catch (const domain::refusal& r) {
        out = refused(r.status(), r.code(), r.what());
    } catch (const std::exception& e) {
        std::cerr << ("compass serve: " + found->catalogue.tool + " failed: " + e.what() + "\n")
                  << std::flush;
        out = refused(domain::http_status::internal_server_error, "internal",
                      "The service could not answer.");
    }
    co_return out;
}

}
