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
 * Template: masd_cpp_http_service_mcp_tools.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_SERVE_MCP_TOOLS_HPP
#define COMPASS_SERVE_MCP_TOOLS_HPP

#include "compass.serve/domain/http_request.hpp"
#include "compass.db/codec/json_document.hpp"
#include <boost/asio/awaitable.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace compass::serve::mcp {

/**
 * @brief A tool as MCP's tools/list states it.
 *
 * The input schema is a JSON Schema object, as text, so a tool can take its
 * schema from a route's declared input without a second description of it.
 * Empty, the tool takes an object of any shape. The three hints are MCP's
 * annotations, each always stated, because MCP reads a hint left out as the
 * cautious value.
 */
struct tool final {
    std::string name;
    std::string title;
    std::string description;
    std::string input_schema;
    bool read_only = true;
    bool destructive = false;
    bool idempotent = true;
};

/**
 * @brief What a tool answers: text for the model, and whether the call failed.
 *
 * A failure the model can act on, such as a refused write, is a result with
 * is_error set, not a protocol error, so the model sees why. When structured
 * is set the text is a JSON object, answered as structuredContent too.
 */
struct tool_result final {
    std::string text;
    bool is_error = false;
    bool structured = false;
};

/**
 * @brief The tools one MCP endpoint serves.
 *
 * Both calls take the request that carries the call, so a provider answers
 * for the caller its headers name.
 */
class tool_provider {
public:
    tool_provider() = default;
    tool_provider(const tool_provider&) = delete;
    tool_provider& operator=(const tool_provider&) = delete;
    tool_provider(tool_provider&&) = delete;
    tool_provider& operator=(tool_provider&&) = delete;
    virtual ~tool_provider() = default;

    [[nodiscard]] virtual std::vector<tool> list(const domain::http_request& caller) const = 0;

    /**
     * @brief Calls a tool by name. Answers nothing when no tool has the name.
     *
     * The arguments are a view, taken by value, so the coroutine holds no
     * reference to a value that dies before it resumes.
     */
    virtual boost::asio::awaitable<std::optional<tool_result>>
    call(const domain::http_request& caller,
         std::string name,
         compass::db::codec::json_value arguments) const = 0;
};

}

#endif
