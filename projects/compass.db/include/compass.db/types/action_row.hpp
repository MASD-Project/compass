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
#ifndef COMPASS_DB_TYPES_ACTION_ROW_HPP
#define COMPASS_DB_TYPES_ACTION_ROW_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include "compass.store/types/blob_id.hpp"

namespace compass::db::types {

/**
 * @brief The values of activity.action.operation.
 */
enum class action_operation : std::uint8_t { start_run, record_step_result, clear_step_result, attach_screenshot, add_note, address_note, finish_run, sync_environment };

/**
 * @brief Each value of action_operation as activity.action stores it.
 */
[[nodiscard]] constexpr std::string_view to_string(action_operation v) noexcept {
    switch (v) {
    case action_operation::start_run: return "start_run";
    case action_operation::record_step_result: return "record_step_result";
    case action_operation::clear_step_result: return "clear_step_result";
    case action_operation::attach_screenshot: return "attach_screenshot";
    case action_operation::add_note: return "add_note";
    case action_operation::address_note: return "address_note";
    case action_operation::finish_run: return "finish_run";
    case action_operation::sync_environment: return "sync_environment";
    }
    return "start_run";
}

/**
 * @brief The action_operation @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<action_operation> action_operation_of(
    std::string_view text) noexcept {
    if (text == "start_run")
        return action_operation::start_run;
    if (text == "record_step_result")
        return action_operation::record_step_result;
    if (text == "clear_step_result")
        return action_operation::clear_step_result;
    if (text == "attach_screenshot")
        return action_operation::attach_screenshot;
    if (text == "add_note")
        return action_operation::add_note;
    if (text == "address_note")
        return action_operation::address_note;
    if (text == "finish_run")
        return action_operation::finish_run;
    if (text == "sync_environment")
        return action_operation::sync_environment;
    return std::nullopt;
}

/**
 * @brief One write of the service: who made it and what it touched.
 *
 * A row of activity.action.
 */
struct action_row {
    action_operation operation = action_operation::start_run;
    std::string subject;
    std::optional<std::string> actor;
    std::optional<std::int64_t> run;
    std::optional<std::int64_t> note;
    std::optional<std::int32_t> step_ord;
    std::optional<store::types::blob_id> attachment;
    std::optional<std::string> environment;

    bool operator==(const action_row&) const = default;
};

}

#endif
