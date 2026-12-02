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
#include "compass.http/messages/agent_sessions_protocol.hpp"

#include "compass.db/codec/json_schema.hpp"
#include "compass.db/codec/struct_codec.hpp"

namespace compass::db::codec {

std::string wire_traits<compass::http::messages::create_agent_session_request>::write_json(const compass::http::messages::create_agent_session_request& v) {
    return object::write_json(v);
}

compass::http::messages::create_agent_session_request wire_traits<compass::http::messages::create_agent_session_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::create_agent_session_request>(text);
}

compass::http::messages::create_agent_session_request wire_traits<compass::http::messages::create_agent_session_request>::read_body_json(std::string_view text) {
    return object::read_json(text, body_fields(std::type_identity<compass::http::messages::create_agent_session_request>{}));
}

std::string wire_traits<compass::http::messages::create_agent_session_request>::body_json_schema() {
    return json_schema(body_fields(std::type_identity<compass::http::messages::create_agent_session_request>{}));
}

std::string wire_traits<compass::http::messages::create_agent_session_response>::write_json(const compass::http::messages::create_agent_session_response& v) {
    return object::write_json(v);
}

compass::http::messages::create_agent_session_response wire_traits<compass::http::messages::create_agent_session_response>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::create_agent_session_response>(text);
}

std::string wire_traits<compass::http::messages::list_agent_sessions_request>::write_json(const compass::http::messages::list_agent_sessions_request& v) {
    return object::write_json(v);
}

compass::http::messages::list_agent_sessions_request wire_traits<compass::http::messages::list_agent_sessions_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::list_agent_sessions_request>(text);
}

std::string wire_traits<compass::http::messages::agent_session_summary>::write_json(const compass::http::messages::agent_session_summary& v) {
    return object::write_json(v);
}

compass::http::messages::agent_session_summary wire_traits<compass::http::messages::agent_session_summary>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_session_summary>(text);
}

std::string wire_traits<compass::http::messages::list_agent_sessions_response>::write_json(const compass::http::messages::list_agent_sessions_response& v) {
    return object::write_json(v);
}

compass::http::messages::list_agent_sessions_response wire_traits<compass::http::messages::list_agent_sessions_response>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::list_agent_sessions_response>(text);
}

std::string wire_traits<compass::http::messages::get_agent_session_request>::write_json(const compass::http::messages::get_agent_session_request& v) {
    return object::write_json(v);
}

compass::http::messages::get_agent_session_request wire_traits<compass::http::messages::get_agent_session_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::get_agent_session_request>(text);
}

std::string wire_traits<compass::http::messages::agent_turn>::write_json(const compass::http::messages::agent_turn& v) {
    return object::write_json(v);
}

compass::http::messages::agent_turn wire_traits<compass::http::messages::agent_turn>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_turn>(text);
}

std::string wire_traits<compass::http::messages::get_agent_session_response>::write_json(const compass::http::messages::get_agent_session_response& v) {
    return object::write_json(v);
}

compass::http::messages::get_agent_session_response wire_traits<compass::http::messages::get_agent_session_response>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::get_agent_session_response>(text);
}

std::string wire_traits<compass::http::messages::delete_agent_session_request>::write_json(const compass::http::messages::delete_agent_session_request& v) {
    return object::write_json(v);
}

compass::http::messages::delete_agent_session_request wire_traits<compass::http::messages::delete_agent_session_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::delete_agent_session_request>(text);
}

std::string wire_traits<compass::http::messages::agent_session_ask_request>::write_json(const compass::http::messages::agent_session_ask_request& v) {
    return object::write_json(v);
}

compass::http::messages::agent_session_ask_request wire_traits<compass::http::messages::agent_session_ask_request>::read_json(std::string_view text) {
    return object::read_json<compass::http::messages::agent_session_ask_request>(text);
}

compass::http::messages::agent_session_ask_request wire_traits<compass::http::messages::agent_session_ask_request>::read_body_json(std::string_view text) {
    return object::read_json(text, body_fields(std::type_identity<compass::http::messages::agent_session_ask_request>{}));
}

std::string wire_traits<compass::http::messages::agent_session_ask_request>::body_json_schema() {
    return json_schema(body_fields(std::type_identity<compass::http::messages::agent_session_ask_request>{}));
}

}
