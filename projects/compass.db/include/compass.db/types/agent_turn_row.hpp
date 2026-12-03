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
 * Template: masd_cpp_row.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_DB_TYPES_AGENT_TURN_ROW_HPP
#define COMPASS_DB_TYPES_AGENT_TURN_ROW_HPP

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace compass::db::types {

/**
 * @brief The values of agent.agent_turn.status.
 */
enum class agent_turn_status : std::uint8_t { streaming, done, failed, stopped, cut };

/**
 * @brief Each value of agent_turn_status as agent.agent_turn stores it.
 */
[[nodiscard]] constexpr std::string_view to_string(agent_turn_status v) noexcept {
    switch (v) {
    case agent_turn_status::streaming: return "streaming";
    case agent_turn_status::done: return "done";
    case agent_turn_status::failed: return "failed";
    case agent_turn_status::stopped: return "stopped";
    case agent_turn_status::cut: return "cut";
    }
    return "streaming";
}

/**
 * @brief The agent_turn_status @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<agent_turn_status> agent_turn_status_of(
    std::string_view text) noexcept {
    if (text == "streaming")
        return agent_turn_status::streaming;
    if (text == "done")
        return agent_turn_status::done;
    if (text == "failed")
        return agent_turn_status::failed;
    if (text == "stopped")
        return agent_turn_status::stopped;
    if (text == "cut")
        return agent_turn_status::cut;
    return std::nullopt;
}

/**
 * @brief One exchange of a conversation with the compass agent.
 *
 * A row of agent.agent_turn.
 */
struct agent_turn_row {
    std::int64_t session_id = 0;
    std::int32_t ord = 0;
    std::string question;
    std::chrono::sys_time<std::chrono::microseconds> asked_at;
    std::string retrieval;
    std::string answer;
    std::string thought;
    agent_turn_status status = agent_turn_status::streaming;
    std::optional<std::string> done;
    std::optional<std::string> failure;
    std::string model;
    std::optional<std::string> actor;
    std::chrono::sys_time<std::chrono::microseconds> updated_at;

    bool operator==(const agent_turn_row&) const = default;
};

}

#endif
