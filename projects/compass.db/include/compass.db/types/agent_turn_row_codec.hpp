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
 * Template: masd_cpp_json.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_DB_TYPES_AGENT_TURN_ROW_CODEC_HPP
#define COMPASS_DB_TYPES_AGENT_TURN_ROW_CODEC_HPP

#include "compass.db/codec/text_form.hpp"
#include "compass.db/codec/wire_fields.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/types/agent_turn_row.hpp"
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace compass::db::types {

/**
 * @brief The members of agent_turn_row, named as the wire names them and in the
 * order the type declares them.
 *
 * This is the one statement of the row's shape. The carriers find it by
 * argument-dependent lookup, so no caller passes a list, and a message whose
 * member is this type encodes it as its own object without knowing the type.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_turn_row>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"session_id", &agent_turn_row::session_id},
        ::compass::db::codec::field{"ord", &agent_turn_row::ord},
        ::compass::db::codec::field{"question", &agent_turn_row::question},
        ::compass::db::codec::field{"asked_at", &agent_turn_row::asked_at},
        ::compass::db::codec::field{"retrieval", &agent_turn_row::retrieval},
        ::compass::db::codec::field{"answer", &agent_turn_row::answer},
        ::compass::db::codec::field{"thought", &agent_turn_row::thought},
        ::compass::db::codec::field{"status", &agent_turn_row::status},
        ::compass::db::codec::field{"done", &agent_turn_row::done},
        ::compass::db::codec::field{"failure", &agent_turn_row::failure},
        ::compass::db::codec::field{"model", &agent_turn_row::model},
        ::compass::db::codec::field{"actor", &agent_turn_row::actor},
        ::compass::db::codec::field{"updated_at", &agent_turn_row::updated_at},
    };
}

}

namespace compass::db::codec {

/**
 * @brief agent_turn_status travels as the name of its value.
 */
template <>
struct text_form<compass::db::types::agent_turn_status> {
    static constexpr std::string_view wire_name = "a agent_turn_status";

    static constexpr std::string_view names[] = { "streaming", "done", "failed", "stopped", "cut" };

    static constexpr compass::db::types::agent_turn_status values[] = { compass::db::types::agent_turn_status::streaming, compass::db::types::agent_turn_status::done, compass::db::types::agent_turn_status::failed, compass::db::types::agent_turn_status::stopped, compass::db::types::agent_turn_status::cut };

    static std::string to_text(compass::db::types::agent_turn_status v) {
        return std::string(to_string(v));
    }

    static compass::db::types::agent_turn_status from_text(std::string_view text) {
        if (const auto v = compass::db::types::agent_turn_status_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of streaming, done, failed, stopped, cut");
    }
};

/**
 * @brief The generated codec: what the wire codec resolves to for this type.
 *
 * The functions are declared here and defined in this type's own translation
 * unit, so a translation unit that only sends the type compiles a declaration
 * rather than a second copy of the encoder.
 */
template <>
struct wire_traits<compass::db::types::agent_turn_row> {
    /**
     * @brief States that this is a generated codec.
     *
     * A test asserts this rather than the encoding, because the encoding is
     * what the type's own case already round-trips: what it cannot see is
     * whether the seam resolved to this specialisation or fell through to the
     * primary template, and a marker that only this specialisation declares
     * is that answer at compile time.
     */
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::db::types::agent_turn_row& v);

    static compass::db::types::agent_turn_row read_json(std::string_view text);
};

}

#endif
