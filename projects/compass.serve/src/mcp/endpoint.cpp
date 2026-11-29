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
 * Template: masd_cpp_http_service_mcp_endpoint_impl.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.serve/mcp/endpoint.hpp"

#include "compass.serve/net/router.hpp"
#include "compass.db/codec/json_document.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <exception>
#include <iostream>
#include <utility>

namespace compass::serve::mcp {

using domain::http_request;
using domain::http_response;
using domain::http_status;
using compass::db::codec::json_document;
using compass::db::codec::json_value;

namespace {

constexpr auto served_versions =
    std::to_array<std::string_view>({"2025-11-25", "2025-06-18"});

/// JSON-RPC 2.0's error codes.
namespace code {
constexpr std::int64_t parse_error = -32700;
constexpr std::int64_t invalid_request = -32600;
constexpr std::int64_t method_not_found = -32601;
constexpr std::int64_t invalid_params = -32602;
constexpr std::int64_t internal_error = -32603;
}

constexpr std::string_view session_header = "Mcp-Session-Id";

/**
 * @brief Whom a session belongs to: the view, the subject and the actor the
 * request's headers name, which the server has already admitted.
 */
std::string owner_of(const http_request& req) {
    return req.get_header("Compass-View") + "\n" + req.get_header("Compass-Subject") + "\n" +
           req.get_header("Compass-Actor");
}

http_response with_json(const json_document& doc, http_status status = http_status::ok) {
    return http_response::json(doc.write(), status);
}

/// A JSON-RPC envelope answering the request whose id is given, or null.
json_document envelope(const json_value& id) {
    auto doc = json_document::make_object();
    auto root = doc.root();
    root.set("jsonrpc", "2.0");
    if (id.exists())
        root.add("id", id);
    else
        root.set_null("id");
    return doc;
}

http_response rpc_error(const json_value& id,
                        std::int64_t error_code,
                        std::string_view message,
                        http_status status = http_status::ok) {
    auto doc = envelope(id);
    auto error = doc.root().add_object("error");
    error.set("code", error_code);
    error.set("message", message);
    return with_json(doc, status);
}

http_response accepted() {
    http_response response;
    response.status = http_status::accepted;
    return response;
}

std::string lowercase(std::string_view text) {
    std::string out(text);
    std::ranges::transform(
        out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

/// Whether an origin is this machine's: a page served from it is not the
/// stranger DNS rebinding disguises, which names its own host.
bool is_local_origin(std::string_view origin) {
    const auto scheme = origin.find("://");
    if (scheme == std::string_view::npos || origin.find('@') != std::string_view::npos)
        return false;
    auto host = origin.substr(scheme + 3);
    if (host.starts_with("[::1]"))
        return host.size() == 5 || host[5] == ':';
    host = host.substr(0, host.find(':'));
    return host == "localhost" || host == "127.0.0.1";
}

/// Whether a client's name may be recorded in an actor: 1 to 64 letters,
/// digits, dots, underscores, spaces and hyphens.
bool is_client_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '.' || c == '_' || c == ' ' || c == '-';
    });
}

/// Writes a failure the answer does not name to standard error, as the
/// routes' answers do.
void log_failure(std::string_view what, const std::exception& e) {
    std::cerr << ("compass serve: " + std::string(what) + " failed: " + e.what() + "\n")
              << std::flush;
}

/// A JSON Schema as a member of a tool: the schema stated, else any object.
void add_input_schema(json_value entry, const std::string& schema) {
    if (!schema.empty()) {
        // add() copies by recursion; the schema is the service's, not the caller's.
        if (const auto parsed = json_document::parse(schema); parsed && parsed->root().is_object()) {
            entry.add("inputSchema", parsed->root());
            return;
        }
    }
    entry.add_object("inputSchema").set("type", "object");
}

}

endpoint::endpoint(std::shared_ptr<const tool_provider> tools,
                   endpoint_options options,
                   std::shared_ptr<session_registry> sessions)
    : tools_(std::move(tools))
    , options_(std::move(options))
    , sessions_(std::move(sessions)) {}

bool endpoint::serves_version(std::string_view version) {
    return std::ranges::find(served_versions, version) != served_versions.end();
}

std::optional<http_response> endpoint::refusal(const http_request& req) const {
    const auto origin = req.get_header("Origin");
    if (!origin.empty() && !is_local_origin(lowercase(origin)) &&
        std::ranges::none_of(options_.allowed_origins, [&](const std::string& allowed) {
            return lowercase(allowed) == lowercase(origin);
        }))
        return http_response::api_error(http_status::forbidden, "forbidden",
                                        "The Origin is not one this endpoint serves.");
    const auto version = req.get_header("MCP-Protocol-Version");
    if (!version.empty() && !serves_version(version))
        return http_response::api_error(
            http_status::bad_request, "invalid",
            "The MCP-Protocol-Version is not one this endpoint serves.");
    return std::nullopt;
}

boost::asio::awaitable<http_response> endpoint::post(const http_request& req) const {
    if (auto refused = refusal(req))
        co_return *refused;

    const auto parsed = json_document::parse(req.body);
    if (!parsed)
        co_return rpc_error(
            {}, code::parse_error, "The body is not JSON.", http_status::bad_request);
    const auto message = parsed->root();
    if (message.is_array())
        co_return rpc_error(
            {}, code::invalid_request, "A batch is not served.", http_status::bad_request);
    if (!message.is_object() || message.member("jsonrpc").text_or() != "2.0")
        co_return rpc_error({},
                            code::invalid_request,
                            "The body is not a JSON-RPC 2.0 message.",
                            http_status::bad_request);

    // Every answer copies the id, and the copy recurses, so a nested id is
    // refused before anything copies it.
    const auto id = message.member("id");
    if (id.exists() && !id.is_string() && !id.is_integer())
        co_return rpc_error({},
                            code::invalid_request,
                            "A request's id is a string or an integer.",
                            http_status::bad_request);
    const auto method = message.member("method").text_or();
    const auto owner = owner_of(req);

    if (method == "initialize") {
        if (!id.exists())
            co_return rpc_error(
                {}, code::invalid_request, "initialize is a request.", http_status::bad_request);
        const auto params = message.member("params");
        if (params.exists() && !params.is_object())
            co_return rpc_error(id, code::invalid_params, "initialize's params are an object.");
        const auto asked = params.member("protocolVersion").text_or();
        const auto version = serves_version(asked) ? asked : std::string(latest_version);
        const auto name = params.member("clientInfo").member("name");
        const auto client = name.exists() ? name.text_or() : std::string("unknown");
        if (!is_client_name(client))
            co_return rpc_error(id,
                                code::invalid_params,
                                "clientInfo's name is 1 to 64 letters, digits, dots, "
                                "underscores, spaces or hyphens.");
        const auto session = sessions_->open(owner, {version, client});

        auto doc = envelope(id);
        auto result = doc.root().add_object("result");
        result.set("protocolVersion", version);
        auto capabilities = result.add_object("capabilities");
        capabilities.add_object("tools").set("listChanged", false);
        auto server_info = result.add_object("serverInfo");
        server_info.set("name", options_.server_name);
        server_info.set("version", options_.server_version);
        if (!options_.instructions.empty())
            result.set("instructions", options_.instructions);
        auto response = with_json(doc);
        response.set_header(std::string(session_header), session);
        co_return response;
    }

    const auto session_id = req.get_header("Mcp-Session-Id");
    if (session_id.empty())
        co_return rpc_error(id,
                            code::invalid_request,
                            "The request names no Mcp-Session-Id.",
                            http_status::bad_request);
    const auto session = sessions_->touch(session_id, owner);
    if (!session)
        co_return rpc_error(
            id, code::invalid_request, "The session is not open.", http_status::not_found);
    if (const auto version = req.get_header("MCP-Protocol-Version");
        !version.empty() && version != session->protocol_version)
        co_return rpc_error(id,
                            code::invalid_request,
                            "The MCP-Protocol-Version is not the one the session settled.",
                            http_status::bad_request);

    if (!id.exists() || method.empty())
        co_return accepted();

    if (method == "ping") {
        auto doc = envelope(id);
        doc.root().add_object("result");
        co_return with_json(doc);
    }

    if (method == "tools/list") {
        std::vector<tool> tools;
        try {
            tools = tools_->list(req);
        } catch (const std::exception& e) {
            log_failure("tools/list", e);
            co_return rpc_error(id, code::internal_error, "The tools could not be listed.");
        }
        auto doc = envelope(id);
        auto list = doc.root().add_object("result").add_array("tools");
        for (const auto& t : tools) {
            auto entry = list.push_object();
            entry.set("name", t.name);
            if (!t.title.empty())
                entry.set("title", t.title);
            entry.set("description", t.description);
            add_input_schema(entry, t.input_schema);
            auto annotations = entry.add_object("annotations");
            if (!t.title.empty())
                annotations.set("title", t.title);
            annotations.set("readOnlyHint", t.read_only);
            annotations.set("destructiveHint", t.destructive);
            annotations.set("idempotentHint", t.idempotent);
            annotations.set("openWorldHint", false);
        }
        co_return with_json(doc);
    }

    if (method == "tools/call") {
        const auto params = message.member("params");
        const auto name = params.member("name").text_or();
        if (name.empty())
            co_return rpc_error(id, code::invalid_params, "tools/call names no tool.");
        const auto arguments = params.member("arguments");
        if (arguments.exists() && !arguments.is_object())
            co_return rpc_error(id, code::invalid_params, "A tool's arguments are an object.");

        // Locally the session's client is the actor when the request names
        // none, so a local agent's writes say which agent made them.
        auto as_session = req;
        if (options_.local && as_session.get_header("Compass-Actor").empty())
            as_session.headers["compass-actor"] = "mcp:" + session->client;

        std::optional<tool_result> answered;
        try {
            answered = co_await tools_->call(as_session, name, arguments);
        } catch (const std::exception& e) {
            log_failure("tools/call", e);
            answered =
                tool_result{.text = "The tool failed; nothing more is known.", .is_error = true};
        }
        if (!answered)
            co_return rpc_error(id, code::invalid_params, "No tool is named " + name + ".");

        auto doc = envelope(id);
        auto result = doc.root().add_object("result");
        auto content = result.add_array("content").push_object();
        content.set("type", "text");
        content.set("text", answered->text);
        // add() copies by recursion; the answer is the service's, not the caller's.
        if (answered->structured) {
            if (const auto structured = json_document::parse(answered->text);
                structured && structured->root().is_object())
                result.add("structuredContent", structured->root());
        }
        result.set("isError", answered->is_error);
        co_return with_json(doc);
    }

    co_return rpc_error(id, code::method_not_found, "The method " + method + " is not served.");
}

http_response endpoint::get(const http_request& req) const {
    if (auto refused = refusal(req))
        return *refused;
    auto response =
        http_response::error(http_status::method_not_allowed,
                             "This endpoint sends nothing unasked, so it opens no stream.");
    response.set_header("Allow", "POST, DELETE");
    return response;
}

http_response endpoint::remove(const http_request& req) const {
    if (auto refused = refusal(req))
        return *refused;
    const auto session = req.get_header("Mcp-Session-Id");
    if (session.empty())
        return http_response::api_error(http_status::bad_request, "invalid",
                                        "The request names no Mcp-Session-Id.");
    if (!sessions_->close(session, owner_of(req)))
        return http_response::api_error(http_status::not_found, "not_found",
                                        "The session is not open.");
    http_response response;
    response.status = http_status::no_content;
    return response;
}

void register_routes(const std::shared_ptr<const endpoint>& served, net::router& router) {
    const auto add = [&](net::route_builder builder) {
        router.add_route(builder.tags({"mcp"}).caller(domain::caller_need::view).build());
    };
    add(router.post("/mcp")
            .catalogue("mcp_post", "documents", "mcp", false)
            .transport()
            .json_body()
            .summary("Send one MCP message")
            .description("MCP's Streamable HTTP transport: one JSON-RPC 2.0 message, answered "
                         "with JSON.")
            .handler([served](const http_request& req) { return served->post(req); }));
    add(router.get("/mcp")
            .catalogue("mcp_get", "documents", "mcp", false)
            .transport()
            .summary("Open an MCP stream")
            .description("Answered with 405: the server sends nothing unasked.")
            .handler([served](const http_request& req) -> boost::asio::awaitable<http_response> {
                co_return served->get(req);
            }));
    add(router.delete_("/mcp")
            .catalogue("mcp_delete", "documents", "mcp", false)
            .transport()
            .no_body()
            .summary("End an MCP session")
            .description("Ends the session the Mcp-Session-Id header names.")
            .handler([served](const http_request& req) -> boost::asio::awaitable<http_response> {
                co_return served->remove(req);
            }));
}

}
