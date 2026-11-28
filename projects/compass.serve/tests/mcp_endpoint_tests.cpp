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
#include <map>
#include <memory>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.serve/app/service.hpp"
#include "compass.serve/mcp/route_tools.hpp"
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
    client older(s.router, s.service);
    CHECK(parsed(older.initialize("probe", "2025-06-18"))
              .root().member("result").member("protocolVersion").text_or() == "2025-06-18");
    client future(s.router, s.service);
    CHECK(parsed(future.initialize("probe", "2099-01-01"))
              .root().member("result").member("protocolVersion").text_or() == "2025-11-25");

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
    CHECK(parsed(none).root().member("error").member("code").integer() == -32600);

    const auto unknown = c.post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})",
                                {{"mcp-session-id", "not-a-session"}});
    CHECK(unknown.status == domain::http_status::not_found);
    CHECK(parsed(unknown).root().member("error").member("code").integer() == -32600);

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
        return parsed(c.post(body)).root().member("error").member("code").integer();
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
                 {{"origin", "http://localhost:6274"}}).status == domain::http_status::ok);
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
    CHECK(tools.size() == 12);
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
        return parsed(c.post(call_tool("get_version", "{}")))
            .root().member("result").member("structuredContent").member("api_version")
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
    CHECK(parsed(called).root().member("result").member("structuredContent")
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
