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
#ifndef COMPASS_HTTP_MESSAGES_AGENT_PROTOCOL_HPP
#define COMPASS_HTTP_MESSAGES_AGENT_PROTOCOL_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "compass.db/codec/text_form.hpp"
#include "compass.db/codec/wire_fields.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"

namespace compass::http::messages {

#ifndef COMPASS_HTTP_MESSAGES_AGENT_HEALTH_ENUM
/**
 * @brief The values :values: lists for agent_health.
 */
enum class agent_health { ready, loading, not_running, failing };

/**
 * @brief Each value of agent_health as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(agent_health v) {
    switch (v) {
    case agent_health::ready: return "ready";
    case agent_health::loading: return "loading";
    case agent_health::not_running: return "not_running";
    case agent_health::failing: return "failing";
    }
    throw std::invalid_argument("Not a agent_health: the value is not one of ready, loading, not_running, failing");
}

/**
 * @brief The agent_health @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<agent_health> agent_health_of(
    std::string_view text) noexcept {
    if (text == "ready")
        return agent_health::ready;
    if (text == "loading")
        return agent_health::loading;
    if (text == "not_running")
        return agent_health::not_running;
    if (text == "failing")
        return agent_health::failing;
    return std::nullopt;
}
#endif

#ifndef COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
/**
 * @brief The values :values: lists for hit_kind.
 */
enum class hit_kind { knowledge, work_history };

/**
 * @brief Each value of hit_kind as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(hit_kind v) {
    switch (v) {
    case hit_kind::knowledge: return "knowledge";
    case hit_kind::work_history: return "work_history";
    }
    throw std::invalid_argument("Not a hit_kind: the value is not one of knowledge, work_history");
}

/**
 * @brief The hit_kind @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<hit_kind> hit_kind_of(
    std::string_view text) noexcept {
    if (text == "knowledge")
        return hit_kind::knowledge;
    if (text == "work_history")
        return hit_kind::work_history;
    return std::nullopt;
}
#endif

struct agent_request {
    std::string environment;
    std::string q;

    friend bool operator==(const agent_request&, const agent_request&) = default;
};

/**
 * @brief The members of agent_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &agent_request::environment},
        ::compass::db::codec::field{"q", &agent_request::q},
    };
}

struct agent_status_request {

    friend bool operator==(const agent_status_request&, const agent_status_request&) = default;
};

/**
 * @brief The members of agent_status_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_status_request>) {
    return ::compass::db::codec::field_list{
    };
}

struct agent_status_response {
    std::string model;
    std::string server;
    std::uint32_t context_tokens = 0;
    agent_health health{};
    std::string detail;
    std::string start;

    friend bool operator==(const agent_status_response&, const agent_status_response&) = default;
};

/**
 * @brief The members of agent_status_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_status_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"model", &agent_status_response::model},
        ::compass::db::codec::field{"server", &agent_status_response::server},
        ::compass::db::codec::field{"context_tokens", &agent_status_response::context_tokens, true},
        ::compass::db::codec::field{"health", &agent_status_response::health},
        ::compass::db::codec::field{"detail", &agent_status_response::detail},
        ::compass::db::codec::field{"start", &agent_status_response::start},
    };
}

struct agent_passage {
    std::uint32_t number = 0;
    std::string org_id;
    std::string title;
    std::string type;
    std::string path;
    std::vector<std::string> heading_path;
    std::string anchor;
    hit_kind kind{};

    friend bool operator==(const agent_passage&, const agent_passage&) = default;
};

/**
 * @brief The members of agent_passage, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_passage>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"number", &agent_passage::number, true},
        ::compass::db::codec::field{"org_id", &agent_passage::org_id},
        ::compass::db::codec::field{"title", &agent_passage::title},
        ::compass::db::codec::field{"type", &agent_passage::type},
        ::compass::db::codec::field{"path", &agent_passage::path},
        ::compass::db::codec::field{"heading_path", &agent_passage::heading_path, true},
        ::compass::db::codec::field{"anchor", &agent_passage::anchor},
        ::compass::db::codec::field{"kind", &agent_passage::kind},
    };
}

struct agent_passages_event {
    std::vector<std::string> queries;
    std::vector<agent_passage> passages;
    std::uint32_t retrieval_ms = 0;

    friend bool operator==(const agent_passages_event&, const agent_passages_event&) = default;
};

/**
 * @brief The members of agent_passages_event, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_passages_event>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"queries", &agent_passages_event::queries, true},
        ::compass::db::codec::field{"passages", &agent_passages_event::passages, true},
        ::compass::db::codec::field{"retrieval_ms", &agent_passages_event::retrieval_ms, true},
    };
}

struct agent_token_event {
    std::string text;

    friend bool operator==(const agent_token_event&, const agent_token_event&) = default;
};

/**
 * @brief The members of agent_token_event, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_token_event>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"text", &agent_token_event::text},
    };
}

struct agent_thought_event {
    std::string text;

    friend bool operator==(const agent_thought_event&, const agent_thought_event&) = default;
};

/**
 * @brief The members of agent_thought_event, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_thought_event>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"text", &agent_thought_event::text},
    };
}

struct agent_done_event {
    std::vector<std::uint32_t> cited;
    std::vector<std::uint32_t> dropped;
    std::uint32_t first_token_ms = 0;
    std::uint32_t total_ms = 0;
    std::uint32_t prompt_tokens = 0;
    std::uint32_t generated_tokens = 0;
    double tokens_per_second = 0;
    std::string finish_reason;
    std::uint32_t context_tokens = 0;
    std::uint32_t history_budget = 0;
    std::uint32_t history_turns = 0;
    std::uint32_t history_bytes = 0;
    std::uint32_t dropped_turns = 0;

    friend bool operator==(const agent_done_event&, const agent_done_event&) = default;
};

/**
 * @brief The members of agent_done_event, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_done_event>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"cited", &agent_done_event::cited, true},
        ::compass::db::codec::field{"dropped", &agent_done_event::dropped, true},
        ::compass::db::codec::field{"first_token_ms", &agent_done_event::first_token_ms, true},
        ::compass::db::codec::field{"total_ms", &agent_done_event::total_ms, true},
        ::compass::db::codec::field{"prompt_tokens", &agent_done_event::prompt_tokens, true},
        ::compass::db::codec::field{"generated_tokens", &agent_done_event::generated_tokens, true},
        ::compass::db::codec::field{"tokens_per_second", &agent_done_event::tokens_per_second, true},
        ::compass::db::codec::field{"finish_reason", &agent_done_event::finish_reason},
        ::compass::db::codec::field{"context_tokens", &agent_done_event::context_tokens, true},
        ::compass::db::codec::field{"history_budget", &agent_done_event::history_budget, true},
        ::compass::db::codec::field{"history_turns", &agent_done_event::history_turns, true},
        ::compass::db::codec::field{"history_bytes", &agent_done_event::history_bytes, true},
        ::compass::db::codec::field{"dropped_turns", &agent_done_event::dropped_turns, true},
    };
}

struct agent_failure_event {
    agent_health code{};
    std::string message;

    friend bool operator==(const agent_failure_event&, const agent_failure_event&) = default;
};

/**
 * @brief The members of agent_failure_event, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<agent_failure_event>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"code", &agent_failure_event::code},
        ::compass::db::codec::field{"message", &agent_failure_event::message},
    };
}

}

namespace compass::db::codec {

#ifndef COMPASS_HTTP_MESSAGES_AGENT_HEALTH_ENUM
#define COMPASS_HTTP_MESSAGES_AGENT_HEALTH_ENUM
/**
 * @brief agent_health travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::agent_health> {
    static constexpr std::string_view wire_name = "a agent_health";

    static constexpr std::string_view names[] = { "ready", "loading", "not_running", "failing" };

    static constexpr compass::http::messages::agent_health values[] = { compass::http::messages::agent_health::ready, compass::http::messages::agent_health::loading, compass::http::messages::agent_health::not_running, compass::http::messages::agent_health::failing };

    static std::string to_text(compass::http::messages::agent_health v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::agent_health from_text(std::string_view text) {
        if (const auto v = compass::http::messages::agent_health_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of ready, loading, not_running, failing");
    }
};
#endif

#ifndef COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
#define COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
/**
 * @brief hit_kind travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::hit_kind> {
    static constexpr std::string_view wire_name = "a hit_kind";

    static constexpr std::string_view names[] = { "knowledge", "work_history" };

    static constexpr compass::http::messages::hit_kind values[] = { compass::http::messages::hit_kind::knowledge, compass::http::messages::hit_kind::work_history };

    static std::string to_text(compass::http::messages::hit_kind v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::hit_kind from_text(std::string_view text) {
        if (const auto v = compass::http::messages::hit_kind_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of knowledge, work_history");
    }
};
#endif

template <>
struct wire_traits<compass::http::messages::agent_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_request& v);

    static compass::http::messages::agent_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_status_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_status_request& v);

    static compass::http::messages::agent_status_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_status_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_status_response& v);

    static compass::http::messages::agent_status_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_passage> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_passage& v);

    static compass::http::messages::agent_passage read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_passages_event> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_passages_event& v);

    static compass::http::messages::agent_passages_event read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_token_event> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_token_event& v);

    static compass::http::messages::agent_token_event read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_thought_event> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_thought_event& v);

    static compass::http::messages::agent_thought_event read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_done_event> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_done_event& v);

    static compass::http::messages::agent_done_event read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::agent_failure_event> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::agent_failure_event& v);

    static compass::http::messages::agent_failure_event read_json(std::string_view text);
};

}

#endif
