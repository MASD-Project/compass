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
 * Template: masd_cpp_protocol_tests.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.http/messages/agent_sessions_protocol.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "compass.db/codec/json_schema.hpp"
#include "compass.db/codec/member_count.hpp"
#include "compass.db/codec/sample.hpp"
#include "compass.db/codec/schema_check.hpp"

static_assert(compass::db::codec::names_every_member<compass::http::messages::create_agent_session_request>(),
    "create_agent_session_request has a member its wire shape does not name");

TEST_CASE("create_agent_session_request reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::create_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::create_agent_session_request>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::create_agent_session_request>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::create_agent_session_request empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("create_agent_session_request's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::create_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::create_agent_session_request>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::create_agent_session_request>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::create_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::create_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

TEST_CASE("create_agent_session_request's route reads its body fields from a body its body "
    "schema allows, and no other member", "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::create_agent_session_request>;
    const auto schema = traits::body_json_schema();
    const auto v = compass::db::codec::sample<compass::http::messages::create_agent_session_request>(0);
    const auto full = traits::write_json(v);
    const std::vector<std::string_view> body_names{ "title", };
    const auto body = compass::db::codec::only_members(full, body_names);
    INFO(body);
    CHECK(compass::db::codec::schema_violation(schema, body).value_or("") == "");
    const auto read = traits::read_body_json(body);
    CHECK(read.title == v.title);
    auto with_environment = body_names;
    with_environment.push_back("environment");
    CHECK_THROWS_AS(traits::read_body_json(compass::db::codec::only_members(full, with_environment)),
        std::invalid_argument);
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::create_agent_session_response>(),
    "create_agent_session_response has a member its wire shape does not name");

TEST_CASE("create_agent_session_response reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::create_agent_session_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::create_agent_session_response>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::create_agent_session_response>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::create_agent_session_response empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("create_agent_session_response's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::create_agent_session_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::create_agent_session_response>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::create_agent_session_response>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::create_agent_session_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::create_agent_session_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::list_agent_sessions_request>(),
    "list_agent_sessions_request has a member its wire shape does not name");

TEST_CASE("list_agent_sessions_request reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::list_agent_sessions_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::list_agent_sessions_request>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::list_agent_sessions_request>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::list_agent_sessions_request empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("list_agent_sessions_request's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::list_agent_sessions_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::list_agent_sessions_request>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::list_agent_sessions_request>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::list_agent_sessions_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::list_agent_sessions_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::agent_session_summary>(),
    "agent_session_summary has a member its wire shape does not name");

TEST_CASE("agent_session_summary reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_session_summary>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_session_summary>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::agent_session_summary>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::agent_session_summary empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("agent_session_summary's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_session_summary>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_session_summary>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::agent_session_summary>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::agent_session_summary>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::agent_session_summary>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::list_agent_sessions_response>(),
    "list_agent_sessions_response has a member its wire shape does not name");

TEST_CASE("list_agent_sessions_response reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::list_agent_sessions_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::list_agent_sessions_response>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::list_agent_sessions_response>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::list_agent_sessions_response empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("list_agent_sessions_response's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::list_agent_sessions_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::list_agent_sessions_response>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::list_agent_sessions_response>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::list_agent_sessions_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::list_agent_sessions_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::get_agent_session_request>(),
    "get_agent_session_request has a member its wire shape does not name");

TEST_CASE("get_agent_session_request reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::get_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::get_agent_session_request>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::get_agent_session_request>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::get_agent_session_request empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("get_agent_session_request's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::get_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::get_agent_session_request>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::get_agent_session_request>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::get_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::get_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::agent_turn>(),
    "agent_turn has a member its wire shape does not name");

TEST_CASE("agent_turn reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_turn>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_turn>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::agent_turn>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::agent_turn empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("agent_turn's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_turn>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_turn>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::agent_turn>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::agent_turn>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::agent_turn>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::get_agent_session_response>(),
    "get_agent_session_response has a member its wire shape does not name");

TEST_CASE("get_agent_session_response reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::get_agent_session_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::get_agent_session_response>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::get_agent_session_response>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::get_agent_session_response empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("get_agent_session_response's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::get_agent_session_response>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::get_agent_session_response>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::get_agent_session_response>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::get_agent_session_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::get_agent_session_response>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::delete_agent_session_request>(),
    "delete_agent_session_request has a member its wire shape does not name");

TEST_CASE("delete_agent_session_request reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::delete_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::delete_agent_session_request>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::delete_agent_session_request>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::delete_agent_session_request empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("delete_agent_session_request's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::delete_agent_session_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::delete_agent_session_request>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::delete_agent_session_request>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::delete_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::delete_agent_session_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

static_assert(compass::db::codec::names_every_member<compass::http::messages::agent_session_ask_request>(),
    "agent_session_ask_request has a member its wire shape does not name");

TEST_CASE("agent_session_ask_request reads back the JSON it writes, which its JSON Schema "
    "allows", "[codec][roundtrip][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_session_ask_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_session_ask_request>();
    for (const auto which : {std::size_t(0), std::size_t(1)}) {
        const auto v = compass::db::codec::sample<compass::http::messages::agent_session_ask_request>(which);
        const auto text = traits::write_json(v);
        INFO(text);
        CHECK(traits::read_json(text) == v);
        CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
    }
    const compass::http::messages::agent_session_ask_request empty{};
    const auto text = traits::write_json(empty);
    INFO(text);
    CHECK(traits::read_json(text) == empty);
    CHECK(compass::db::codec::schema_violation(schema, text).value_or("") == "");
}

TEST_CASE("agent_session_ask_request's reader and JSON Schema refuse the same members",
    "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_session_ask_request>;
    const auto schema = compass::db::codec::json_schema<compass::http::messages::agent_session_ask_request>();
    const auto text = traits::write_json(compass::db::codec::sample<compass::http::messages::agent_session_ask_request>(0));
    const auto added = compass::db::codec::with_unknown_member(text);
    CHECK_THROWS_AS(traits::read_json(added), std::invalid_argument);
    CHECK(compass::db::codec::schema_violation(schema, added).has_value());
    for (const auto name : compass::db::codec::required_members<compass::http::messages::agent_session_ask_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_THROWS_AS(traits::read_json(removed), std::invalid_argument);
        CHECK(compass::db::codec::schema_violation(schema, removed).has_value());
    }
    for (const auto name : compass::db::codec::absent_members<compass::http::messages::agent_session_ask_request>()) {
        INFO(name);
        const auto removed = compass::db::codec::without_member(text, name);
        CHECK_NOTHROW(traits::read_json(removed));
        CHECK(compass::db::codec::schema_violation(schema, removed).value_or("") == "");
    }
}

TEST_CASE("agent_session_ask_request's route reads its body fields from a body its body "
    "schema allows, and no other member", "[codec][schema][protocol]") {
    using traits = compass::db::codec::wire_traits<compass::http::messages::agent_session_ask_request>;
    const auto schema = traits::body_json_schema();
    const auto v = compass::db::codec::sample<compass::http::messages::agent_session_ask_request>(0);
    const auto full = traits::write_json(v);
    const std::vector<std::string_view> body_names{ "q", };
    const auto body = compass::db::codec::only_members(full, body_names);
    INFO(body);
    CHECK(compass::db::codec::schema_violation(schema, body).value_or("") == "");
    const auto read = traits::read_body_json(body);
    CHECK(read.q == v.q);
    auto with_environment = body_names;
    with_environment.push_back("environment");
    CHECK_THROWS_AS(traits::read_body_json(compass::db::codec::only_members(full, with_environment)),
        std::invalid_argument);
    auto with_session = body_names;
    with_session.push_back("session");
    CHECK_THROWS_AS(traits::read_body_json(compass::db::codec::only_members(full, with_session)),
        std::invalid_argument);
}
