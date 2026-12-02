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
 * Template: masd_cpp_protocol.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_HTTP_MESSAGES_AGENT_SESSIONS_PROTOCOL_HPP
#define COMPASS_HTTP_MESSAGES_AGENT_SESSIONS_PROTOCOL_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "compass.http/messages/agent_protocol.hpp"
#include "compass.db/codec/text_form.hpp"
#include "compass.db/codec/wire_fields.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"

namespace compass::http::messages {

#ifndef COMPASS_HTTP_MESSAGES_AGENT_TURN_STATUS_ENUM
/**
 * @brief The values :values: lists for agent_turn_status.
 */
enum class agent_turn_status { streaming, done, failed, stopped, cut };

/**
 * @brief Each value of agent_turn_status as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(agent_turn_status v) {
    switch (v) {
    case agent_turn_status::streaming: return "streaming";
    case agent_turn_status::done: return "done";
    case agent_turn_status::failed: return "failed";
    case agent_turn_status::stopped: return "stopped";
    case agent_turn_status::cut: return "cut";
    }
    throw std::invalid_argument("Not a agent_turn_status: the value is not one of streaming, done, failed, stopped, cut");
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
#endif

struct create_agent_session_request {
    std::string environment;
    std::optional<std::string> title;

    friend bool operator==(const create_agent_session_request&, const create_agent_session_request&) = default;
};

/**
 * @brief The members of create_agent_session_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<create_agent_session_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &create_agent_session_request::environment},
        ::compass::db::codec::field{"title", &create_agent_session_request::title},
    };
}

/**
 * @brief The members of create_agent_session_request its route reads from the JSON body. The
 * route sets the others from the request line.
 */
[[nodiscard]] constexpr auto body_fields(std::type_identity<create_agent_session_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"title", &create_agent_session_request::title},
    };
}

struct create_agent_session_response {
    std::int64_t session = 0;
    std::string created_at;

    friend bool operator==(const create_agent_session_response&, const create_agent_session_response&) = default;
};

/**
 * @brief The members of create_agent_session_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<create_agent_session_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"session", &create_agent_session_response::session, true},
        ::compass::db::codec::field{"created_at", &create_agent_session_response::created_at},
    };
}

struct list_agent_sessions_request {
    std::string environment;
    std::uint32_t limit = 50;
    std::uint32_t offset = 0;

    friend bool operator==(const list_agent_sessions_request&, const list_agent_sessions_request&) = default;
};

/**
 * @brief The members of list_agent_sessions_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_agent_sessions_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &list_agent_sessions_request::environment},
        ::compass::db::codec::field{"limit", &list_agent_sessions_request::limit, true},
        ::compass::db::codec::field{"offset", &list_agent_sessions_request::offset, true},
    };
}

struct agent_session_summary {
    std::int64_t session = 0;
    std::string title;
    std::string created_at;
    std::string updated_at;
    std::uint32_t turns = 0;

    friend bool operator==(const agent_session_summary&, const agent_session_summary&) = default;
};

/**
 * @brief The members of agent_session_summary, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_session_summary>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"session", &agent_session_summary::session, true},
        ::compass::db::codec::field{"title", &agent_session_summary::title},
        ::compass::db::codec::field{"created_at", &agent_session_summary::created_at},
        ::compass::db::codec::field{"updated_at", &agent_session_summary::updated_at},
        ::compass::db::codec::field{"turns", &agent_session_summary::turns, true},
    };
}

struct list_agent_sessions_response {
    std::vector<agent_session_summary> sessions;

    friend bool operator==(const list_agent_sessions_response&, const list_agent_sessions_response&) = default;
};

/**
 * @brief The members of list_agent_sessions_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_agent_sessions_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"sessions", &list_agent_sessions_response::sessions, true},
    };
}

struct get_agent_session_request {
    std::string environment;
    std::int64_t session = 0;

    friend bool operator==(const get_agent_session_request&, const get_agent_session_request&) = default;
};

/**
 * @brief The members of get_agent_session_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_agent_session_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_agent_session_request::environment},
        ::compass::db::codec::field{"session", &get_agent_session_request::session},
    };
}

struct agent_turn {
    std::int64_t id = 0;
    std::int32_t ord = 0;
    std::string question;
    std::string asked_at;
    agent_passages_event retrieval;
    std::string answer;
    std::string thought;
    agent_turn_status status{};
    std::optional<agent_done_event> done;
    std::optional<agent_failure_event> failure;

    friend bool operator==(const agent_turn&, const agent_turn&) = default;
};

/**
 * @brief The members of agent_turn, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_turn>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &agent_turn::id, true},
        ::compass::db::codec::field{"ord", &agent_turn::ord, true},
        ::compass::db::codec::field{"question", &agent_turn::question},
        ::compass::db::codec::field{"asked_at", &agent_turn::asked_at},
        ::compass::db::codec::field{"retrieval", &agent_turn::retrieval},
        ::compass::db::codec::field{"answer", &agent_turn::answer},
        ::compass::db::codec::field{"thought", &agent_turn::thought},
        ::compass::db::codec::field{"status", &agent_turn::status},
        ::compass::db::codec::field{"done", &agent_turn::done},
        ::compass::db::codec::field{"failure", &agent_turn::failure},
    };
}

struct get_agent_session_response {
    std::int64_t session = 0;
    std::string environment;
    std::string title;
    std::string created_at;
    std::string updated_at;
    std::vector<agent_turn> turns;

    friend bool operator==(const get_agent_session_response&, const get_agent_session_response&) = default;
};

/**
 * @brief The members of get_agent_session_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_agent_session_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"session", &get_agent_session_response::session, true},
        ::compass::db::codec::field{"environment", &get_agent_session_response::environment},
        ::compass::db::codec::field{"title", &get_agent_session_response::title},
        ::compass::db::codec::field{"created_at", &get_agent_session_response::created_at},
        ::compass::db::codec::field{"updated_at", &get_agent_session_response::updated_at},
        ::compass::db::codec::field{"turns", &get_agent_session_response::turns, true},
    };
}

struct delete_agent_session_request {
    std::string environment;
    std::int64_t session = 0;

    friend bool operator==(const delete_agent_session_request&, const delete_agent_session_request&) = default;
};

/**
 * @brief The members of delete_agent_session_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<delete_agent_session_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &delete_agent_session_request::environment},
        ::compass::db::codec::field{"session", &delete_agent_session_request::session},
    };
}

struct agent_session_ask_request {
    std::string environment;
    std::int64_t session = 0;
    std::string q;

    friend bool operator==(const agent_session_ask_request&, const agent_session_ask_request&) = default;
};

/**
 * @brief The members of agent_session_ask_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_session_ask_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &agent_session_ask_request::environment},
        ::compass::db::codec::field{"session", &agent_session_ask_request::session},
        ::compass::db::codec::field{"q", &agent_session_ask_request::q},
    };
}

/**
 * @brief The members of agent_session_ask_request its route reads from the JSON body. The
 * route sets the others from the request line.
 */
[[nodiscard]] constexpr auto body_fields(std::type_identity<agent_session_ask_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"q", &agent_session_ask_request::q},
    };
}

}

namespace compass::db::codec {

#ifndef COMPASS_HTTP_MESSAGES_AGENT_TURN_STATUS_ENUM
#define COMPASS_HTTP_MESSAGES_AGENT_TURN_STATUS_ENUM
/**
 * @brief agent_turn_status travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::agent_turn_status> {
    static constexpr std::string_view wire_name = "a agent_turn_status";

    static constexpr std::string_view names[] = { "streaming", "done", "failed", "stopped", "cut" };

    static constexpr compass::http::messages::agent_turn_status values[] = { compass::http::messages::agent_turn_status::streaming, compass::http::messages::agent_turn_status::done, compass::http::messages::agent_turn_status::failed, compass::http::messages::agent_turn_status::stopped, compass::http::messages::agent_turn_status::cut };

    static std::string to_text(compass::http::messages::agent_turn_status v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::agent_turn_status from_text(std::string_view text) {
        if (const auto v = compass::http::messages::agent_turn_status_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of streaming, done, failed, stopped, cut");
    }
};
#endif

template <>
struct wire_traits<compass::http::messages::create_agent_session_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::create_agent_session_request& v);

    static compass::http::messages::create_agent_session_request read_json(std::string_view text);

    static compass::http::messages::create_agent_session_request read_body_json(std::string_view text);

    static std::string body_json_schema();
};

template <>
struct wire_traits<compass::http::messages::create_agent_session_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::create_agent_session_response& v);

    static compass::http::messages::create_agent_session_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_agent_sessions_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_agent_sessions_request& v);

    static compass::http::messages::list_agent_sessions_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_session_summary> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_session_summary& v);

    static compass::http::messages::agent_session_summary read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_agent_sessions_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_agent_sessions_response& v);

    static compass::http::messages::list_agent_sessions_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_agent_session_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_agent_session_request& v);

    static compass::http::messages::get_agent_session_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_turn> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_turn& v);

    static compass::http::messages::agent_turn read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_agent_session_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_agent_session_response& v);

    static compass::http::messages::get_agent_session_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::delete_agent_session_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::delete_agent_session_request& v);

    static compass::http::messages::delete_agent_session_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_session_ask_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_session_ask_request& v);

    static compass::http::messages::agent_session_ask_request read_json(std::string_view text);

    static compass::http::messages::agent_session_ask_request read_body_json(std::string_view text);

    static std::string body_json_schema();
};

}

#endif
