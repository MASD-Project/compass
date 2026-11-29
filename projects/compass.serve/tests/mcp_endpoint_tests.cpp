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
#include "compass.serve/mcp/endpoint.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.serve/app/service.hpp"
#include "compass.serve/mcp/route_tools.hpp"
#include "compass.serve/net/answer.hpp"
#include "compass.serve/net/binding.hpp"
#include "compass.serve/ops/views.hpp"
#include "compass.serve/routes/campaign_writes_routes.hpp"
#include "compass.serve/routes/document_queries_routes.hpp"

namespace {

using namespace compass::serve;
using compass::db::codec::json_document;
using Catch::Matchers::ContainsSubstring;

/// A response header as the endpoint set it, empty when it set none.
std::string header_of(const domain::http_response& r, const std::string& name) {
    const auto it = r.headers.find(name);
    return it == r.headers.end() ? std::string() : it->second;
}

/// A pool whose database is never reached: a test that touches it fails.
app::connection_pool& unreachable_pool() {
    static app::connection_pool pool("host=/nonexistent dbname=none");
    return pool;
}

types::settings local_settings() {
    types::settings s;
    s.views = ops::default_views();
    s.local_view = "team";
    s.local_subject = "dev";
    s.version = "0.0.0-test";
    return s;
}

/**
 * @brief An MCP client of one router, as the server would carry it: each
 * request is admitted by the service, then answered by the /mcp route.
 */
class client final {
public:
    client(const net::router& r, const app::service& s) : router_(r), service_(s) {}

    domain::http_response send(domain::http_method method, const std::string& body,
                               std::map<std::string, std::string> headers = {}) const {
        domain::http_request req;
        req.method = method;
        req.target = "/mcp";
        req.body = body;
        req.headers["host"] = "localhost";
        for (auto& [name, value] : headers)
            req.headers[name] = value;
        if (auto refused = service_.admit(req))
            return *refused;
        const auto route = router_.match(method, "/mcp", req.path_params);
        REQUIRE(route);
        boost::asio::io_context io;
        auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
        io.run();
        return done.get();
    }

    domain::http_response post(const std::string& body,
                               std::map<std::string, std::string> headers = {}) const {
        if (!session_.empty() && !headers.contains("mcp-session-id"))
            headers["mcp-session-id"] = session_;
        return send(domain::http_method::post, body, std::move(headers));
    }

    /// Opens a session as @p name and keeps its identifier for later posts.
    domain::http_response initialize(const std::string& name = "probe",
                                     const std::string& version = "2025-11-25") {
        auto r = send(domain::http_method::post,
                      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{)"
                      R"("protocolVersion":")" + version + R"(","capabilities":{},)"
                      R"("clientInfo":{"name":")" + name + R"(","version":"1"}}})");
        session_ = header_of(r, "Mcp-Session-Id");
        return r;
    }

    [[nodiscard]] const std::string& session() const { return session_; }

private:
    const net::router& router_;
    const app::service& service_;
    std::string session_;
};

json_document parsed(const domain::http_response& r) {
    auto doc = json_document::parse(r.body);
    REQUIRE(doc);
    return std::move(*doc);
}

std::string call_tool(const std::string& name, const std::string& arguments) {
    return R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":")" + name +
           R"(","arguments":)" + arguments + "}}";
}

/// The served router: every read route and /mcp, over no database.
struct served {
    app::service service{local_settings(), unreachable_pool()};
    net::router router;
    served() {
        service.add_read_routes(router);
        service.add_mcp_routes(router);
    }
};

}

TEST_CASE("an MCP session opens, answers and ends", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);

    const auto opened = c.initialize();
    REQUIRE(opened.status == domain::http_status::ok);
    REQUIRE_FALSE(c.session().empty());
    const auto init = parsed(opened);
    CHECK(init.root().member("id").integer() == 1);
    CHECK(init.root().member("result").member("protocolVersion").text_or() == "2025-11-25");
    CHECK(init.root().member("result").member("capabilities").member("tools")
              .member("listChanged").flag() == false);
    CHECK(init.root().member("result").member("serverInfo").member("name").text_or() ==
          "compass serve");

    const auto notified =
        c.post(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    CHECK(notified.status == domain::http_status::accepted);
    CHECK(notified.body.empty());

    const auto pinged = c.post(R"({"jsonrpc":"2.0","id":"p","method":"ping"})");
    CHECK(pinged.status == domain::http_status::ok);
    const auto pong = parsed(pinged);
    CHECK(pong.root().member("id").text_or() == "p");
    CHECK(pong.root().member("result").is_object());

    const auto ended = c.send(domain::http_method::delete_, "",
                              {{"mcp-session-id", c.session()}});
    CHECK(ended.status == domain::http_status::no_content);
    const auto after = c.post(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
    CHECK(after.status == domain::http_status::not_found);
    const auto twice = c.send(domain::http_method::delete_, "",
                              {{"mcp-session-id", c.session()}});
    CHECK(twice.status == domain::http_status::not_found);
}

TEST_CASE("initialize answers the revision asked for when it is served, "
          "else the latest", "[serve][mcp]") {
    served s;
    const auto settled = [](client& c, const std::string& asked) {
        const auto opened = parsed(c.initialize("probe", asked));
        return opened.root().member("result").member("protocolVersion").text_or();
    };
    client older(s.router, s.service);
    CHECK(settled(older, "2025-06-18") == "2025-06-18");
    client batching(s.router, s.service);
    CHECK(settled(batching, "2025-03-26") == "2025-11-25");
    client future(s.router, s.service);
    CHECK(settled(future, "2099-01-01") == "2025-11-25");

    const auto unserved = older.post(R"({"jsonrpc":"2.0","id":3,"method":"ping"})",
                                     {{"mcp-protocol-version", "1999-01-01"}});
    CHECK(unserved.status == domain::http_status::bad_request);
}

TEST_CASE("a request without its session, with an unknown one or with "
          "another caller's is refused", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();

    const auto none = c.send(domain::http_method::post,
                             R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
    CHECK(none.status == domain::http_status::bad_request);
    const auto none_body = parsed(none);
    CHECK(none_body.root().member("error").member("code").integer() == -32600);

    const auto unknown = c.post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})",
                                {{"mcp-session-id", "not-a-session"}});
    CHECK(unknown.status == domain::http_status::not_found);
    const auto unknown_body = parsed(unknown);
    CHECK(unknown_body.root().member("error").member("code").integer() == -32600);

    const auto stranger = c.post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})",
                                 {{"compass-subject", "mallory"}});
    CHECK(stranger.status == domain::http_status::not_found);

    const auto deleted_by_stranger = c.send(
        domain::http_method::delete_, "",
        {{"mcp-session-id", c.session()}, {"compass-subject", "mallory"}});
    CHECK(deleted_by_stranger.status == domain::http_status::not_found);
    CHECK(c.post(R"({"jsonrpc":"2.0","id":1,"method":"ping"})").status ==
          domain::http_status::ok);
}

TEST_CASE("the transport refuses what is not one JSON-RPC request it serves",
          "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();
    const auto code_of = [&](const std::string& body) {
        const auto answer = parsed(c.post(body));
        return answer.root().member("error").member("code").integer();
    };
    CHECK(code_of("not json") == -32700);
    CHECK(code_of(R"([{"jsonrpc":"2.0","id":1,"method":"ping"}])") == -32600);
    CHECK(code_of(R"({"id":1,"method":"ping"})") == -32600);
    CHECK(code_of(R"({"jsonrpc":"2.0","id":1,"method":"resources/list"})") == -32601);
    CHECK(code_of(R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{}})") == -32602);
    CHECK(code_of(call_tool("no_such_tool", "{}")) == -32602);
    CHECK(code_of(call_tool("get_version", "[1]")) == -32602);

    const auto streamed = c.send(domain::http_method::get, "");
    CHECK(streamed.status == domain::http_status::method_not_allowed);
    CHECK(header_of(streamed, "Allow") == "POST, DELETE");

    const auto rebound = c.post(R"({"jsonrpc":"2.0","id":1,"method":"ping"})",
                                {{"origin", "http://localhost.evil.example"}});
    CHECK(rebound.status == domain::http_status::forbidden);
    CHECK(c.post(R"({"jsonrpc":"2.0","id":1,"method":"ping"})",
                 {{"origin", "http://localhost"}}).status == domain::http_status::ok);
}

TEST_CASE("a request to /mcp without a view the service serves is refused "
          "before any JSON-RPC", "[serve][mcp]") {
    auto settings = local_settings();
    settings.local_view.reset();
    app::service service(settings, unreachable_pool());
    net::router router;
    service.add_mcp_routes(router);
    const client c(router, service);
    const auto refused = c.send(domain::http_method::post,
                                R"({"jsonrpc":"2.0","id":1,"method":"ping"})");
    CHECK(refused.status == domain::http_status::unauthorized);
    CHECK_THAT(refused.body, ContainsSubstring("no_view"));
}

TEST_CASE("tools/list lists one tool per route, from its declaration",
          "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();
    const auto listed = parsed(c.post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})"));
    const auto tools = listed.root().member("result").member("tools").elements();

    std::size_t routes = 0;
    for (const auto& route : s.router.routes())
        routes += route.catalogue.transport ? 0 : 1;
    CHECK(tools.size() == routes);
    for (const auto& t : tools) {
        const auto name = t.member("name").text_or();
        INFO(name);
        CHECK(t.member("inputSchema").member("type").text_or() == "object");
        CHECK_FALSE(t.member("description").text_or().empty());
        CHECK(t.member("name").text_or().find("mcp_") == std::string::npos);
    }
    const auto search = std::ranges::find_if(tools, [](const auto& t) {
        return t.member("name").text_or() == "search_documents";
    });
    REQUIRE(search != tools.end());
    CHECK(search->member("title").text_or() == "Search the documents");
    CHECK_THAT(search->member("description").text_or(),
               ContainsSubstring("web-style query"));
    const auto properties = search->member("inputSchema").member("properties");
    CHECK(properties.has("environment"));
    CHECK(properties.has("q"));
    CHECK(properties.has("filter"));
}

TEST_CASE("a tool states MCP's three hints from whether its route writes, "
          "is destructive and is idempotent", "[serve][mcp]") {
    served s;
    routes::add_start_run(s.router, [](const auto&, const auto&) {
        return messages::start_run_response{};
    });
    routes::add_record_step_result(s.router, [](const auto&, const auto&) {});
    CHECK(s.router.uncatalogued().empty());

    client c(s.router, s.service);
    c.initialize();
    const auto listed = parsed(c.post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})"));
    std::map<std::string, std::string> hints;
    for (const auto& t : listed.root().member("result").member("tools").elements()) {
        const auto a = t.member("annotations");
        const auto flag = [&](std::string_view hint) {
            const auto v = a.member(hint).flag();
            return v ? (*v ? "1" : "0") : "-";
        };
        hints[t.member("name").text_or()] = std::string(flag("readOnlyHint")) +
                                            flag("destructiveHint") + flag("idempotentHint");
    }
    CHECK(hints.at("search_documents") == "101");
    CHECK(hints.at("get_catalogue") == "101");
    CHECK(hints.at("start_run") == "000");
    CHECK(hints.at("record_step_result") == "011");
}

TEST_CASE("tools/call answers the route's response, and refuses arguments "
          "its input schema does not allow", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();

    const auto version = parsed(c.post(call_tool("get_version", "{}")));
    const auto ok = version.root().member("result");
    CHECK(ok.member("isError").flag() == false);
    CHECK(ok.member("structuredContent").member("api_version").text_or() == "v1");
    CHECK(ok.member("structuredContent").member("compass_version").text_or() == "0.0.0-test");
    CHECK_THAT(ok.member("content").element(0).member("text").text_or(),
               ContainsSubstring("\"api_version\":\"v1\""));

    const auto refused = [&](const std::string& tool, const std::string& arguments) {
        const auto r = parsed(c.post(call_tool(tool, arguments)));
        const auto result = r.root().member("result");
        CHECK(result.member("isError").flag() == true);
        CHECK(result.member("structuredContent").member("code").text_or() == "invalid");
        return result.member("structuredContent").member("message").text_or();
    };
    CHECK_THAT(refused("search_documents", R"({"environment":"main","q":"x","colour":"red"})"),
               ContainsSubstring("colour"));
    CHECK_THAT(refused("search_documents", R"({"environment":"main"})"),
               ContainsSubstring("q"));
    CHECK_THAT(refused("search_documents", R"({"environment":"main","q":"x","limit":"ten"})"),
               ContainsSubstring("limit"));
    CHECK_THAT(refused("get_document",
                       R"({"environment":"main","id":"X","format":"pdf"})"),
               ContainsSubstring("format"));
    CHECK_THAT(refused("get_catalogue", R"({"all":true})"), ContainsSubstring("all"));

    const auto catalogue = parsed(c.post(call_tool("get_catalogue", "{}")));
    CHECK(catalogue.root().member("result").member("structuredContent").member("routes")
              .is_array());
}

TEST_CASE("a local tool call's actor is mcp: and the client's name, and a "
          "gateway's actor is kept", "[serve][mcp]") {
    app::service service(local_settings(), unreachable_pool());
    net::router router;
    routes::add_get_version(router, [](const domain::caller& who, const auto&) {
        return messages::version_response{who.actor.value_or("(none)"), who.subject};
    });
    service.add_mcp_routes(router);
    const auto actor_of = [&](client& c) {
        const auto called = parsed(c.post(call_tool("get_version", "{}")));
        return called.root().member("result").member("structuredContent").member("api_version")
            .text_or();
    };

    client local(router, service);
    local.initialize("claude-code");
    CHECK(actor_of(local) == "mcp:claude-code");

    client gateway(router, service);
    const std::map<std::string, std::string> named = {
        {"compass-view", "team"}, {"compass-subject", "ana"}, {"compass-actor", "agent:g1"}};
    const auto opened = gateway.send(
        domain::http_method::post,
        R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"clientInfo":{"name":"x"}}})",
        named);
    auto with_session = named;
    with_session["mcp-session-id"] = header_of(opened, "Mcp-Session-Id");
    const auto called = gateway.send(domain::http_method::post,
                                     call_tool("get_version", "{}"), with_session);
    const auto answer = parsed(called);
    CHECK(answer.root().member("result").member("structuredContent")
              .member("api_version").text_or() == "agent:g1");
}

TEST_CASE("an owner past its cap loses its own oldest session, not another's",
          "[serve][mcp]") {
    mcp::session_registry sessions(std::chrono::hours(1), 100, 2);
    const auto mine_first = sessions.open("ana", {"2025-11-25", "a"});
    const auto theirs = sessions.open("ben", {"2025-11-25", "b"});
    sessions.open("ana", {"2025-11-25", "a"});
    sessions.open("ana", {"2025-11-25", "a"});
    CHECK_FALSE(sessions.touch(mine_first, "ana"));
    REQUIRE(sessions.touch(theirs, "ben"));
    CHECK(sessions.touch(theirs, "ben")->client == "b");
    CHECK_FALSE(sessions.touch(theirs, "ana"));
    CHECK(sessions.size() == 3);
}

namespace {

/// A JSON-RPC 2.0 message with its method, for a test to give an id and params.
json_document message_of(std::string_view method) {
    auto doc = json_document::make_object();
    doc.root().set("jsonrpc", "2.0");
    doc.root().set("method", method);
    return doc;
}

/// A JSON-RPC message whose id is an array nested @p depth deep.
std::string nested_id(std::string_view method, std::size_t depth) {
    auto doc = message_of(method);
    auto at = doc.root().add_array("id");
    for (std::size_t i = 1; i < depth; ++i)
        at = at.push_array();
    return doc.write();
}

/// An initialize request that names its client @p name, or names none.
std::string initialize_as(std::optional<std::string_view> name) {
    auto doc = message_of("initialize");
    doc.root().set("id", std::int64_t{1});
    auto params = doc.root().add_object("params");
    params.set("protocolVersion", "2025-11-25");
    if (name)
        params.add_object("clientInfo").set("name", *name);
    return doc.write();
}

std::int64_t error_code(const domain::http_response& r) {
    const auto body = parsed(r);
    return body.root().member("error").member("code").integer().value_or(0);
}

/// A service whose get_version tool answers the actor it is called with.
struct actor_probe {
    app::service service;
    net::router router;
    explicit actor_probe(types::settings settings)
        : service(std::move(settings), unreachable_pool()) {
        routes::add_get_version(router, [](const domain::caller& who, const auto&) {
            return messages::version_response{who.actor.value_or("(none)"), who.subject};
        });
        service.add_mcp_routes(router);
    }
    std::string actor_of(client& c) const {
        const auto called = parsed(c.post(call_tool("get_version", "{}")));
        return called.root().member("result").member("structuredContent").member("api_version")
            .text_or();
    }
};

/// A provider whose every tool fails as no refusal does.
class failing_tools final : public mcp::tool_provider {
public:
    std::vector<mcp::tool> list(const domain::http_request&) const override {
        throw std::runtime_error("the catalogue is on fire");
    }
    boost::asio::awaitable<std::optional<mcp::tool_result>>
    call(const domain::http_request&, std::string, compass::db::codec::json_value) const override {
        throw std::runtime_error("the tool is on fire");
        co_return std::nullopt;
    }
};

/// What standard error receives while it lives.
class captured_errors final {
public:
    captured_errors() : old_(std::cerr.rdbuf(text_.rdbuf())) {}
    ~captured_errors() { std::cerr.rdbuf(old_); }
    captured_errors(const captured_errors&) = delete;
    captured_errors& operator=(const captured_errors&) = delete;
    [[nodiscard]] std::string text() const { return text_.str(); }

private:
    std::ostringstream text_;
    std::streambuf* old_;
};

}

TEST_CASE("an id that is neither a string nor an integer is refused before it is "
          "copied, with or without a session", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    for (const auto* method : {"initialize", "ping"}) {
        INFO(method);
        const auto deep = c.send(domain::http_method::post, nested_id(method, 400000));
        CHECK(deep.status == domain::http_status::bad_request);
        CHECK(error_code(deep) == -32600);
        CHECK_THAT(deep.body, ContainsSubstring("\"id\":null"));
        CHECK_THAT(deep.body, ContainsSubstring("string or an integer"));
    }

    auto object = message_of("initialize");
    object.root().add_object("id").set("a", true);
    const auto as_object = c.send(domain::http_method::post, object.write());
    CHECK(as_object.status == domain::http_status::bad_request);
    CHECK_THAT(as_object.body, ContainsSubstring("\"id\":null"));

    auto fraction = message_of("initialize");
    fraction.root().set("id", 1.5);
    CHECK(error_code(c.send(domain::http_method::post, fraction.write())) == -32600);

    auto null_init = message_of("initialize");
    null_init.root().set_null("id");
    const auto null_opened = c.send(domain::http_method::post, null_init.write());
    CHECK(null_opened.status == domain::http_status::bad_request);
    CHECK(error_code(null_opened) == -32600);
    CHECK(header_of(null_opened, "Mcp-Session-Id").empty());

    const auto no_id = c.send(domain::http_method::post, message_of("initialize").write());
    CHECK(no_id.status == domain::http_status::bad_request);
    CHECK(error_code(no_id) == -32600);
    CHECK(header_of(no_id, "Mcp-Session-Id").empty());

    c.initialize();
    auto null_ping = message_of("ping");
    null_ping.root().set_null("id");
    const auto pinged = c.post(null_ping.write());
    CHECK(pinged.status == domain::http_status::bad_request);
    CHECK(error_code(pinged) == -32600);
}

TEST_CASE("a client's name is 1 to 64 safe characters, and a client that names "
          "none is mcp:unknown", "[serve][mcp]") {
    actor_probe probe(local_settings());
    client c(probe.router, probe.service);
    const auto refused = [&](const std::string& body) {
        const auto r = c.send(domain::http_method::post, body);
        CHECK(header_of(r, "Mcp-Session-Id").empty());
        return error_code(r);
    };
    CHECK(refused(initialize_as(std::string(65, 'a'))) == -32602);
    CHECK(refused(initialize_as("two\nlines")) == -32602);
    CHECK(refused(initialize_as("")) == -32602);
    auto numbered = message_of("initialize");
    numbered.root().set("id", std::int64_t{1});
    numbered.root().add_object("params").add_object("clientInfo").set("name", std::int64_t{7});
    CHECK(refused(numbered.write()) == -32602);

    client longest(probe.router, probe.service);
    const auto name = std::string(60, 'a') + "-1.x";
    longest.initialize(name);
    CHECK(probe.actor_of(longest) == "mcp:" + name);

    client nameless(probe.router, probe.service);
    const auto opened = nameless.send(domain::http_method::post, initialize_as(std::nullopt));
    REQUIRE(opened.status == domain::http_status::ok);
    const auto called = nameless.post(call_tool("get_version", "{}"),
                                      {{"mcp-session-id", header_of(opened, "Mcp-Session-Id")}});
    const auto answer = parsed(called);
    CHECK(answer.root().member("result").member("structuredContent")
              .member("api_version").text_or() == "mcp:unknown");
}

TEST_CASE("behind a gateway a tool call takes the actor the gateway names, and "
          "none when it names none", "[serve][mcp]") {
    auto settings = local_settings();
    settings.gateway_secret = "s3cret";
    settings.local_view.reset();
    actor_probe probe(settings);
    client c(probe.router, probe.service);
    const std::map<std::string, std::string> named = {
        {"compass-secret", "s3cret"}, {"compass-view", "team"}, {"compass-subject", "ana"}};
    const auto opened =
        c.send(domain::http_method::post, initialize_as("chosen-by-client"), named);
    REQUIRE(opened.status == domain::http_status::ok);
    auto with_session = named;
    with_session["mcp-session-id"] = header_of(opened, "Mcp-Session-Id");
    const auto called =
        c.send(domain::http_method::post, call_tool("get_version", "{}"), with_session);
    const auto answer = parsed(called);
    CHECK(answer.root().member("result").member("structuredContent")
              .member("api_version").text_or() == "(none)");
}

TEST_CASE("a session answers only the protocol revision it settled", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize("probe", "2025-06-18");
    auto ping = message_of("ping");
    ping.root().set("id", std::int64_t{2});
    CHECK(c.post(ping.write(), {{"mcp-protocol-version", "2025-06-18"}}).status ==
          domain::http_status::ok);
    const auto other = c.post(ping.write(), {{"mcp-protocol-version", "2025-11-25"}});
    CHECK(other.status == domain::http_status::bad_request);
    CHECK(error_code(other) == -32600);
}

TEST_CASE("GET and DELETE refuse an unserved revision, and DELETE a foreign origin, "
          "leaving the session open", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();
    CHECK(c.send(domain::http_method::get, "", {{"mcp-protocol-version", "1999-01-01"}}).status ==
          domain::http_status::bad_request);
    CHECK(c.send(domain::http_method::delete_, "",
                 {{"mcp-session-id", c.session()}, {"mcp-protocol-version", "1999-01-01"}})
              .status == domain::http_status::bad_request);
    CHECK(c.send(domain::http_method::delete_, "",
                 {{"mcp-session-id", c.session()}, {"origin", "http://evil.example"}})
              .status == domain::http_status::forbidden);
    CHECK(c.send(domain::http_method::delete_, "",
                 {{"mcp-session-id", c.session()},
                  {"origin", "http://localhost:1@evil.example"}})
              .status == domain::http_status::forbidden);
    auto ping = message_of("ping");
    ping.root().set("id", std::int64_t{3});
    CHECK(c.post(ping.write()).status == domain::http_status::ok);
}

TEST_CASE("a notification with no session is refused, not accepted", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    const auto r =
        c.send(domain::http_method::post, message_of("notifications/initialized").write());
    CHECK(r.status == domain::http_status::bad_request);
    CHECK(error_code(r) == -32600);
}

TEST_CASE("a session belongs to its view as well as its subject", "[serve][mcp]") {
    served s;
    client c(s.router, s.service);
    c.initialize();
    auto ping = message_of("ping");
    ping.root().set("id", std::int64_t{4});
    CHECK(c.post(ping.write(), {{"compass-view", "public"}, {"compass-subject", "dev"}}).status ==
          domain::http_status::not_found);
    CHECK(c.post(ping.write()).status == domain::http_status::ok);
}

TEST_CASE("a tool provider that fails answers -32603 for the list and an error "
          "result for the call, and writes each failure to standard error",
          "[serve][mcp]") {
    app::service service(local_settings(), unreachable_pool());
    net::router router;
    mcp::register_routes(
        std::make_shared<const mcp::endpoint>(std::make_shared<const failing_tools>(),
                                              mcp::endpoint_options{.server_name = "test",
                                                                    .server_version = "0",
                                                                    .instructions = {},
                                                                    .local = true}),
        router);
    client c(router, service);
    c.initialize();
    const captured_errors errors;
    auto list = message_of("tools/list");
    list.root().set("id", std::int64_t{5});
    CHECK(error_code(c.post(list.write())) == -32603);
    const auto called = parsed(c.post(call_tool("anything", "{}")));
    CHECK(called.root().member("result").member("isError").flag() == true);
    CHECK_THAT(errors.text(),
               ContainsSubstring("compass serve: tools/list failed: the catalogue is on fire"));
    CHECK_THAT(errors.text(),
               ContainsSubstring("compass serve: tools/call failed: the tool is on fire"));
}

TEST_CASE("a route's tool that fails answers internal and writes its name and the "
          "failure to standard error", "[serve][mcp]") {
    served s;
    auto broken = s.router.get("/v1/broken")
                      .catalogue("get_broken", "documents", "broken", false)
                      .caller(domain::caller_need::view)
                      .summary("Broken")
                      .description("Fails.")
                      .handler([](const domain::http_request&) {
                          return net::ready(domain::http_response::json("{}"));
                      })
                      .build();
    broken.tool_call = [](const domain::caller&, std::string_view) -> std::string {
        throw std::runtime_error("the disk is on fire");
    };
    s.router.add_route(std::move(broken));
    client c(s.router, s.service);
    c.initialize();
    const captured_errors errors;
    const auto r = parsed(c.post(call_tool("get_broken", "{}")));
    const auto result = r.root().member("result");
    CHECK(result.member("isError").flag() == true);
    CHECK(result.member("structuredContent").member("code").text_or() == "internal");
    CHECK_FALSE(r.write().find("fire") != std::string::npos);
    CHECK_THAT(errors.text(),
               ContainsSubstring("compass serve: get_broken failed: the disk is on fire"));
}

TEST_CASE("a write's hints keep destructive and idempotent apart", "[serve][mcp]") {
    served s;
    const auto add_write = [&](const std::string& tool, bool destructive, bool idempotent) {
        auto b = s.router.post("/v1/fixture/" + tool);
        b.catalogue(tool, "qa", "fixture", true)
            .caller(domain::caller_need::subject)
            .json_body()
            .summary(tool)
            .description(tool)
            .handler([](const domain::http_request&) {
                return net::ready(domain::http_response::json("{}"));
            });
        if (destructive)
            b.destructive();
        if (idempotent)
            b.idempotent();
        auto route = b.build();
        route.tool_call = [](const domain::caller&, std::string_view) {
            return std::string("{}");
        };
        s.router.add_route(std::move(route));
    };
    add_write("only_destructive", true, false);
    add_write("only_idempotent", false, true);
    client c(s.router, s.service);
    c.initialize();
    auto list = message_of("tools/list");
    list.root().set("id", std::int64_t{6});
    std::map<std::string, std::pair<bool, bool>> hints;
    const auto listed = parsed(c.post(list.write()));
    for (const auto& t : listed.root().member("result").member("tools").elements()) {
        const auto a = t.member("annotations");
        hints[t.member("name").text_or()] = {a.member("destructiveHint").flag().value_or(false),
                                             a.member("idempotentHint").flag().value_or(false)};
    }
    CHECK(hints.at("only_destructive") == std::pair{true, false});
    CHECK(hints.at("only_idempotent") == std::pair{false, true});
}

TEST_CASE("an escaped NUL is refused alike by the HTTP door and the tool door",
          "[serve][mcp]") {
    served s;
    const std::string nul("a\0b", 3);

    domain::http_request q;
    q.method = domain::http_method::get;
    q.target = "/v1/main/search?q=a%00b";
    q.headers["compass-view"] = "team";
    q.headers["compass-subject"] = "dev";
    const auto route = s.router.match(q.method, "/v1/main/search", q.path_params);
    REQUIRE(route);
    boost::asio::io_context io;
    auto done = boost::asio::co_spawn(io, route->handler(q), boost::asio::use_future);
    io.run();
    const auto http = done.get();
    CHECK(http.status == domain::http_status::bad_request);
    CHECK_THAT(http.body, ContainsSubstring("not UTF-8 text"));

    client c(s.router, s.service);
    c.initialize();
    auto arguments = json_document::make_object();
    arguments.root().set("environment", "main");
    arguments.root().set("q", std::string_view(nul));
    const auto called = parsed(c.post(call_tool("search_documents", arguments.write())));
    const auto result = called.root().member("result");
    CHECK(result.member("isError").flag() == true);
    CHECK(result.member("structuredContent").member("code").text_or() == "invalid");
    CHECK_THAT(result.member("structuredContent").member("message").text_or(),
               ContainsSubstring("not UTF-8 text"));
}

TEST_CASE("JSON text is refused when a string escapes a NUL, and only then",
          "[serve][mcp]") {
    auto with_nul = json_document::make_object();
    with_nul.root().set("q", std::string_view("a\0b", 3));
    CHECK_FALSE(net::is_json_text(with_nul.write()));
    auto with_backslash = json_document::make_object();
    with_backslash.root().set("q", "\\u0000");
    CHECK(net::is_json_text(with_backslash.write()));
    CHECK(net::is_json_text(""));
}

TEST_CASE("a session idle past its limit ends, on its own use and on another's "
          "opening", "[serve][mcp]") {
    auto now = mcp::session_registry::clock::now();
    mcp::session_registry sessions(std::chrono::seconds(60), 100, 16, [&] { return now; });
    const auto idle = sessions.open("ana", {"2025-11-25", "a"});
    now += std::chrono::seconds(30);
    REQUIRE(sessions.touch(idle, "ana"));
    now += std::chrono::seconds(61);
    CHECK_FALSE(sessions.touch(idle, "ana"));

    sessions.open("ben", {"2025-11-25", "b"});
    now += std::chrono::seconds(61);
    sessions.open("cid", {"2025-11-25", "c"});
    CHECK(sessions.size() == 1);
}

TEST_CASE("a full registry ends the session used longest ago, whoever owns it",
          "[serve][mcp]") {
    auto now = mcp::session_registry::clock::now();
    mcp::session_registry sessions(std::chrono::hours(1), 2, 16, [&] { return now; });
    const auto first = sessions.open("ana", {"2025-11-25", "a"});
    now += std::chrono::seconds(1);
    const auto second = sessions.open("ben", {"2025-11-25", "b"});
    now += std::chrono::seconds(1);
    const auto third = sessions.open("cid", {"2025-11-25", "c"});
    CHECK(sessions.size() == 2);
    CHECK_FALSE(sessions.touch(first, "ana"));
    CHECK(sessions.touch(second, "ben"));
    CHECK(sessions.touch(third, "cid"));
}
