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
 * Template: masd_cpp_protocol.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.http/messages/agent_protocol.hpp"

#include "compass.db/codec/json_schema.hpp"
#include "compass.db/codec/struct_codec.hpp"

namespace compass::db::codec {

std::string wire_traits<compass::http::messages::agent_request>::write_json(const compass::http::messages::agent_request& v) {
    return object::write_json(v);
}

compass::http::messages::agent_request wire_traits<compass::http::messages::agent_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_request>(text);
}

std::string wire_traits<compass::http::messages::agent_status_request>::write_json(const compass::http::messages::agent_status_request& v) {
    return object::write_json(v);
}

compass::http::messages::agent_status_request wire_traits<compass::http::messages::agent_status_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_status_request>(text);
}

std::string wire_traits<compass::http::messages::agent_status_response>::write_json(const compass::http::messages::agent_status_response& v) {
    return object::write_json(v);
}

compass::http::messages::agent_status_response wire_traits<compass::http::messages::agent_status_response>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_status_response>(text);
}

std::string wire_traits<compass::http::messages::agent_passage>::write_json(const compass::http::messages::agent_passage& v) {
    return object::write_json(v);
}

compass::http::messages::agent_passage wire_traits<compass::http::messages::agent_passage>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_passage>(text);
}

std::string wire_traits<compass::http::messages::agent_passages_event>::write_json(const compass::http::messages::agent_passages_event& v) {
    return object::write_json(v);
}

compass::http::messages::agent_passages_event wire_traits<compass::http::messages::agent_passages_event>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_passages_event>(text);
}

std::string wire_traits<compass::http::messages::agent_token_event>::write_json(const compass::http::messages::agent_token_event& v) {
    return object::write_json(v);
}

compass::http::messages::agent_token_event wire_traits<compass::http::messages::agent_token_event>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_token_event>(text);
}

std::string wire_traits<compass::http::messages::agent_thought_event>::write_json(const compass::http::messages::agent_thought_event& v) {
    return object::write_json(v);
}

compass::http::messages::agent_thought_event wire_traits<compass::http::messages::agent_thought_event>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_thought_event>(text);
}

std::string wire_traits<compass::http::messages::agent_done_event>::write_json(const compass::http::messages::agent_done_event& v) {
    return object::write_json(v);
}

compass::http::messages::agent_done_event wire_traits<compass::http::messages::agent_done_event>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_done_event>(text);
}

std::string wire_traits<compass::http::messages::agent_failure_event>::write_json(const compass::http::messages::agent_failure_event& v) {
    return object::write_json(v);
}

compass::http::messages::agent_failure_event wire_traits<compass::http::messages::agent_failure_event>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_failure_event>(text);
}

}
