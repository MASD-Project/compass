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
#include "compass.http/app/http_server.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio/connect.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/net/answer.hpp"
#include "compass.http/ops/views.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;
using compass::db::codec::json_document;

domain::route route_of(net::router& r, const std::string& path, const std::string& tool,
                       domain::request_handler h, std::uint64_t max_body = 0) {
    auto b = r.get(path)
                 .summary(tool)
                 .description(tool)
                 .catalogue(tool, "documents", "service", false)
                 .caller(domain::caller_need::view)
                 .handler(std::move(h));
    if (max_body > 0)
        b.max_body(max_body);
    return b.build();
}

/// The router the tests serve: an echo, a slow route, a large-body route and one that throws.
struct stub {
    net::router router;
    std::atomic<int> admitted = 0;
    /// How long the /slow route takes, so a test can outrun it.
    std::chrono::milliseconds slow_for{1500};
    std::atomic<bool> refuse_all = false;
    std::atomic<int> posted = 0;
    std::mutex log_mutex;
    std::vector<std::string> log;

    stub() {
        router.add_route(route_of(router, "/echo", "get_echo", [](const domain::http_request& q) {
            std::string names;
            for (const auto& [name, value] : q.headers)
                names += name + "=" + value + ";";
            return net::ready(domain::http_response::json(
                "{\"headers\":\"" + names + "\",\"body\":" + std::to_string(q.body.size()) +
                "}"));
        }));
        router.add_route(route_of(router, "/slow", "get_slow", [this](const domain::http_request&) {
            std::this_thread::sleep_for(slow_for);
            return net::ready(domain::http_response::json("{\"slow\":true}"));
        }));
        router.add_route(route_of(
            router, "/large", "get_large",
            [](const domain::http_request& q) {
                return net::ready(domain::http_response::json(
                    "{\"body\":" + std::to_string(q.body.size()) + "}"));
            },
            4 * 1024 * 1024));
        router.add_route(router.post("/json")
                             .summary("post_json")
                             .description("post_json")
                             .catalogue("post_json", "documents", "service", true)
                             .caller(domain::caller_need::view)
                             .json_body()
                             .handler([this](const domain::http_request& q) {
                                 ++posted;
                                 return net::ready(domain::http_response::json(
                                     "{\"body\":" + std::to_string(q.body.size()) + "}"));
                             })
                             .build());
        router.add_route(route_of(router, "/broken", "get_broken",
                                  [](const domain::http_request&)
                                      -> asio::awaitable<domain::http_response> {
                                      throw std::runtime_error("the disk is on fire");
                                  }));
    }
};

/// A server on a free loopback port, run on its own thread until destroyed.
class running final {
public:
    explicit running(stub& s, app::server_options o = {})
        : running(
              s.router,
              [&s](domain::http_request&) -> std::optional<domain::http_response> {
                  ++s.admitted;
                  if (s.refuse_all)
                      return domain::http_response::api_error(domain::http_status::forbidden,
                                                              "forbidden", "No.");
                  return std::nullopt;
              },
              logged_to(s, o)) {}
    running(const net::router& r, app::admission admit, app::server_options o = {}) {
        o.address = "127.0.0.1";
        o.port = 0;
        server_.emplace(r, std::move(admit), o);
        thread_ = std::thread([this] { server_->run(); });
    }
    ~running() {
        stop();
    }
    running(const running&) = delete;
    running& operator=(const running&) = delete;

    std::uint16_t port() const {
        return server_->port();
    }
    /// Stops the server and waits for run() to return; how long it took.
    std::chrono::milliseconds stop() {
        const auto t0 = std::chrono::steady_clock::now();
        if (thread_.joinable()) {
            server_->stop();
            thread_.join();
        }
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0);
    }
    app::http_server& server() {
        return *server_;
    }

private:
    static app::server_options logged_to(stub& s, app::server_options o) {
        o.log = [&s](std::string_view line) {
            const std::lock_guard lock(s.log_mutex);
            s.log.emplace_back(line);
        };
        return o;
    }

    std::optional<app::http_server> server_;
    std::thread thread_;
};

/// A client connection that writes raw bytes and reads responses.
class client final {
public:
    explicit client(std::uint16_t port) : socket_(io_) {
        socket_.connect(tcp::endpoint(asio::ip::make_address("127.0.0.1"), port));
    }
    /// Sends @p bytes; a server that closed first shows in the next read.
    void send(const std::string& bytes) {
        beast::error_code ignored;
        asio::write(socket_, asio::buffer(bytes), ignored);
    }
    /// The next response, or nothing when the server closed first.
    std::optional<http::response<http::string_body>> read() {
        http::response_parser<http::string_body> p;
        p.body_limit(boost::none);
        beast::error_code ec;
        http::read(socket_, buffer_, p, ec);
        if (ec)
            return std::nullopt;
        return p.release();
    }
    std::optional<http::response<http::string_body>> get(const std::string& path,
                                                         const std::string& headers = "") {
        send("GET " + path + " HTTP/1.1\r\nHost: localhost\r\n" + headers + "\r\n");
        return read();
    }
    std::optional<http::response<http::string_body>> post(const std::string& path,
                                                          const std::string& body,
                                                          const std::string& headers = "",
                                                          const std::string& host = "localhost") {
        send("POST " + path + " HTTP/1.1\r\nHost: " + host +
             "\r\nContent-Type: application/json\r\nContent-Length: " +
             std::to_string(body.size()) + "\r\n" + headers + "\r\n" + body);
        return read();
    }
private:
    asio::io_context io_;
    tcp::socket socket_;
    beast::flat_buffer buffer_;
};

}

TEST_CASE("the server answers the route's handler with the request's headers in "
          "lower case, and keeps the connection", "[serve][http]") {
    stub s;
    running server(s);
    client c(server.port());
    const auto r = c.get("/echo", "X-Thing: One\r\n");
    REQUIRE(r);
    CHECK(r->result_int() == 200);
    CHECK_THAT(r->body(), ContainsSubstring("x-thing=One;"));
    CHECK(r->keep_alive());
    const auto again = c.get("/echo");
    REQUIRE(again);
    CHECK(again->result_int() == 200);
}

TEST_CASE("the server refuses a repeated gateway header or Host before admission",
          "[serve][http]") {
    stub s;
    running server(s);
    for (const std::string header : {"Compass-View", "Compass-Subject", "Compass-Actor",
                                     "Compass-Secret", "Host"}) {
        client c(server.port());
        const auto r = c.get("/echo", header + ": public\r\n" + header + ": team\r\n");
        REQUIRE(r);
        CHECK(r->result_int() == 400);
        CHECK_THAT(r->body(), ContainsSubstring("invalid"));
    }
    CHECK(s.admitted == 0);
    client c(server.port());
    const auto list = c.get("/echo", "Accept: a\r\nAccept: b\r\n");
    REQUIRE(list);
    CHECK(list->result_int() == 200);
}

TEST_CASE("the server admits a request before it looks up the route or reads the body",
          "[serve][http]") {
    stub s;
    s.refuse_all = true;
    running server(s);
    client c(server.port());
    const auto unknown = c.get("/nothing");
    REQUIRE(unknown);
    CHECK(unknown->result_int() == 403);

    client big(server.port());
    big.send("GET /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 104857600\r\n\r\n");
    const auto refused = big.read();
    REQUIRE(refused);
    CHECK(refused->result_int() == 403);
    CHECK_FALSE(refused->keep_alive());

    s.refuse_all = false;
    client open(server.port());
    const auto missing = open.get("/nothing");
    REQUIRE(missing);
    CHECK(missing->result_int() == 404);
}

TEST_CASE("the server answers 413 to a body over the route's limit, stated or chunked, "
          "and reads a body up to a raised limit", "[serve][http]") {
    stub s;
    running server(s);
    {
        client c(server.port());
        c.send("GET /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2097152\r\n\r\n" +
               std::string(2097152, 'x'));
        const auto r = c.read();
        REQUIRE(r);
        CHECK(r->result_int() == 413);
        CHECK_THAT(r->body(), ContainsSubstring("too_large"));
    }
    {
        client c(server.port());
        std::string chunked =
            "GET /echo HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n";
        for (int i = 0; i < 40; ++i)
            chunked += "10000\r\n" + std::string(0x10000, 'x') + "\r\n";
        chunked += "0\r\n\r\n";
        c.send(chunked);
        const auto r = c.read();
        REQUIRE(r);
        CHECK(r->result_int() == 413);
    }
    {
        client c(server.port());
        c.send("GET /large HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3145728\r\n\r\n" +
               std::string(3145728, 'x'));
        const auto r = c.read();
        REQUIRE(r);
        CHECK(r->result_int() == 200);
        CHECK_THAT(r->body(), ContainsSubstring("\"body\":3145728"));
    }
}

TEST_CASE("a slow handler holds no connection's thread", "[serve][http]") {
    stub s;
    // Long enough that the echo cannot be mistaken for a request queued
    // behind the slow one, even under valgrind.
    s.slow_for = 5000ms;
    app::server_options o;
    o.threads = 1;
    o.workers = 2;
    running server(s, o);
    std::thread slow([&] {
        client c(server.port());
        static_cast<void>(c.get("/slow"));
    });
    std::this_thread::sleep_for(200ms);
    const auto t0 = std::chrono::steady_clock::now();
    client c(server.port());
    const auto r = c.get("/echo");
    const auto took = std::chrono::steady_clock::now() - t0;
    slow.join();
    REQUIRE(r);
    CHECK(r->result_int() == 200);
    CHECK(took < 3000ms);
}

TEST_CASE("the server closes a connection over its cap unanswered", "[serve][http]") {
    stub s;
    app::server_options o;
    o.max_connections = 2;
    running server(s, o);
    std::optional<client> first(std::in_place, server.port());
    client second(server.port());
    REQUIRE(first->get("/echo"));
    REQUIRE(second.get("/echo"));
    client third(server.port());
    CHECK_FALSE(third.get("/echo"));
    first.reset();
    std::this_thread::sleep_for(200ms);
    client fourth(server.port());
    const auto r = fourth.get("/echo");
    REQUIRE(r);
    CHECK(r->result_int() == 200);
}

TEST_CASE("a handler that throws answers internal and is logged with its tool",
          "[serve][http]") {
    stub s;
    running server(s);
    client c(server.port());
    const auto r = c.get("/broken");
    REQUIRE(r);
    CHECK(r->result_int() == 500);
    CHECK_THAT(r->body(), ContainsSubstring("internal"));
    CHECK_FALSE(r->body().find("fire") != std::string::npos);
    server.stop();
    const std::lock_guard lock(s.log_mutex);
    std::string all;
    for (const auto& line : s.log)
        all += line + "\n";
    CHECK_THAT(all, ContainsSubstring("get_broken failed: the disk is on fire"));
    CHECK_THAT(all, ContainsSubstring("GET /broken 500 get_broken"));
    CHECK_THAT(all, !ContainsSubstring("/echo"));
}

TEST_CASE("stopping ends a request in flight with Connection: close, then run returns",
          "[serve][http]") {
    stub s;
    running server(s);
    std::optional<http::response<http::string_body>> answered;
    std::thread slow([&] {
        client c(server.port());
        answered = c.get("/slow");
    });
    std::this_thread::sleep_for(300ms);
    const auto took = server.stop();
    slow.join();
    REQUIRE(answered);
    CHECK(answered->result_int() == 200);
    CHECK_FALSE(answered->keep_alive());
    CHECK(took < 4000ms);
}

TEST_CASE("stopping waits out an idle keep-alive connection for the grace period",
          "[serve][http]") {
    stub s;
    running server(s);
    client c(server.port());
    REQUIRE(c.get("/echo"));
    const auto took = server.stop();
    CHECK(took >= 4500ms);
    CHECK(took < 7000ms);
}

namespace {

/// A pool whose database is never reached: a test that touches it fails.
app::connection_pool& unreachable_pool() {
    static app::connection_pool pool("host=/nonexistent dbname=none");
    return pool;
}

/// A route the router lists as a tool whose call is @p call.
void add_tool(net::router& r, const std::string& tool, domain::tool_handler call) {
    auto route = r.get("/v1/fixture/" + tool)
                     .catalogue(tool, "documents", "fixture", false)
                     .caller(domain::caller_need::view)
                     .summary(tool)
                     .description(tool)
                     .handler([](const domain::http_request&) {
                         return net::ready(domain::http_response::json("{}"));
                     })
                     .build();
    route.tool_call = std::move(call);
    r.add_route(std::move(route));
}

/// compass serve's local service: the read routes, a slow and a broken tool and /mcp.
struct mcp_served {
    app::service service{[] {
                             types::settings s;
                             s.views = ops::default_views();
                             s.local_view = "team";
                             s.local_subject = "dev";
                             s.version = "0.0.0-test";
                             return s;
                         }(),
                         unreachable_pool()};
    net::router router;
    mcp_served() {
        service.add_read_routes(router);
        add_tool(router, "get_slow", [](const domain::caller&, std::string_view) {
            std::this_thread::sleep_for(1500ms);
            return std::string("{}");
        });
        add_tool(router, "get_broken",
                 [](const domain::caller&, std::string_view) -> std::string {
                     throw std::runtime_error("the disk is on fire");
                 });
        service.add_mcp_routes(router);
    }
    app::admission admission() {
        return [this](domain::http_request& r) { return service.admit(r); };
    }
};

std::string rpc(std::int64_t id, std::string_view method) {
    auto doc = json_document::make_object();
    doc.root().set("jsonrpc", "2.0");
    doc.root().set("id", id);
    doc.root().set("method", method);
    if (method == "initialize") {
        auto params = doc.root().add_object("params");
        params.set("protocolVersion", "2025-11-25");
        params.add_object("clientInfo").set("name", "socket-probe");
    }
    return doc.write();
}

std::string call(std::string_view tool, const json_document& arguments) {
    auto doc = json_document::make_object();
    doc.root().set("jsonrpc", "2.0");
    doc.root().set("id", std::int64_t{9});
    doc.root().set("method", "tools/call");
    auto params = doc.root().add_object("params");
    params.set("name", tool);
    params.add("arguments", arguments.root());
    return doc.write();
}

/// Opens an MCP session on @p c and answers the header that names it.
std::string session_header(client& c) {
    const auto opened = c.post("/mcp", rpc(1, "initialize"));
    REQUIRE(opened);
    REQUIRE(opened->result_int() == 200);
    return "Mcp-Session-Id: " + std::string((*opened)["Mcp-Session-Id"]) + "\r\n";
}

json_document result_of(const std::optional<http::response<http::string_body>>& r) {
    REQUIRE(r);
    auto doc = json_document::parse(r->body());
    REQUIRE(doc);
    return std::move(*doc);
}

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

TEST_CASE("The /mcp route over a socket refuses a foreign Host before any JSON-RPC, and opens "
          "a session for a local one", "[serve][http][mcp]") {
    mcp_served s;
    running server(s.router, s.admission());
    client c(server.port());
    const auto foreign = c.post("/mcp", rpc(1, "initialize"), "", "evil.example");
    REQUIRE(foreign);
    CHECK(foreign->result_int() == 403);
    CHECK((*foreign)["Mcp-Session-Id"].empty());
    client local(server.port());
    const auto opened =
        local.post("/mcp", rpc(1, "initialize"), "", "127.0.0.1:" + std::to_string(server.port()));
    REQUIRE(opened);
    CHECK(opened->result_int() == 200);
    CHECK((*opened)["Mcp-Session-Id"].size() == 32);
}

TEST_CASE("The /mcp route over a socket caps a search's limit as the HTTP door does",
          "[serve][http][mcp]") {
    mcp_served s;
    running server(s.router, s.admission());
    client c(server.port());
    const auto session = session_header(c);
    for (const std::int64_t limit : {101LL, 4294967295LL}) {
        INFO(limit);
        auto arguments = json_document::make_object();
        arguments.root().set("environment", "main");
        arguments.root().set("q", "x");
        arguments.root().set("limit", limit);
        const auto r = result_of(c.post("/mcp", call("search_documents", arguments), session));
        const auto result = r.root().member("result");
        CHECK(result.member("isError").flag() == true);
        CHECK(result.member("structuredContent").member("code").text_or() == "invalid");
        CHECK_THAT(result.member("structuredContent").member("message").text_or(),
                   ContainsSubstring("limit is at most 100"));
    }
}

TEST_CASE("a tool that fails over /mcp answers internal and is logged with its tool",
          "[serve][http][mcp]") {
    mcp_served s;
    const captured_errors errors;
    {
        running server(s.router, s.admission());
        client c(server.port());
        const auto session = session_header(c);
        const auto r =
            result_of(c.post("/mcp", call("get_broken", json_document::make_object()), session));
        CHECK(r.root().member("result").member("structuredContent").member("code").text_or() ==
              "internal");
        CHECK(r.write().find("fire") == std::string::npos);
    }
    CHECK_THAT(errors.text(), ContainsSubstring("compass serve: get_broken failed: the disk is "
                                                "on fire"));
}

TEST_CASE("a slow tool over /mcp holds no connection's thread", "[serve][http][mcp]") {
    mcp_served s;
    app::server_options o;
    o.threads = 1;
    o.workers = 2;
    running server(s.router, s.admission(), o);
    client c(server.port());
    const auto session = session_header(c);
    std::thread slow([&] {
        client other(server.port());
        static_cast<void>(
            other.post("/mcp", call("get_slow", json_document::make_object()), session));
    });
    std::this_thread::sleep_for(200ms);
    const auto t0 = std::chrono::steady_clock::now();
    const auto pinged = c.post("/mcp", rpc(2, "ping"), session);
    const auto took = std::chrono::steady_clock::now() - t0;
    slow.join();
    REQUIRE(pinged);
    CHECK(pinged->result_int() == 200);
    CHECK(took < 1000ms);
}

TEST_CASE("the server answers 415 to a body of a JSON route that is not application/json, "
          "before the route runs", "[serve][http]") {
    stub s;
    running server(s);
    const auto post = [&](const std::string& headers, const std::string& body) {
        client c(server.port());
        c.send("POST /json HTTP/1.1\r\nHost: localhost\r\n" + headers +
               "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        const auto r = c.read();
        REQUIRE(r);
        return r->result_int();
    };
    CHECK(post("Content-Type: text/plain;charset=UTF-8\r\n", "{}") == 415);
    CHECK(post("Content-Type: application/x-www-form-urlencoded\r\n", "a=b") == 415);
    CHECK(post("", "{}") == 415);
    CHECK(post("Content-Type: text/plain\r\n", "") == 415);
    CHECK(s.posted == 0);
    CHECK(post("Content-Type: application/json\r\n", "{}") == 200);
    CHECK(post("Content-Type: Application/JSON; charset=utf-8\r\n", "{}") == 200);
    CHECK(post("", "") == 200);
    CHECK(s.posted == 3);
}

TEST_CASE("The /mcp route over a socket refuses a page of another site and a body that is not "
          "application/json, by the rule every route shares", "[serve][http][mcp]") {
    mcp_served s;
    running server(s.router, s.admission());
    const auto host = "127.0.0.1:" + std::to_string(server.port());
    const auto body = rpc(1, "initialize");
    const auto status_of = [&](const std::string& headers, const std::string& type) {
        client c(server.port());
        c.send("POST /mcp HTTP/1.1\r\nHost: " + host + "\r\n" + type + headers +
               "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        const auto r = c.read();
        REQUIRE(r);
        CHECK((*r)["Mcp-Session-Id"].empty() == (r->result_int() != 200));
        return r->result_int();
    };
    const std::string json = "Content-Type: application/json\r\n";
    CHECK(status_of("Origin: https://evil.example\r\n", json) == 403);
    CHECK(status_of("Origin: http://localhost:9999\r\n", json) == 403);
    CHECK(status_of("Origin: null\r\n", json) == 403);
    CHECK(status_of("Sec-Fetch-Site: cross-site\r\n", json) == 403);
    CHECK(status_of("Sec-Fetch-Site: same-site\r\n", json) == 403);
    CHECK(status_of("", "Content-Type: text/plain\r\n") == 415);
    CHECK(status_of("", "") == 415);
    CHECK(status_of("Origin: http://" + host + "\r\nSec-Fetch-Site: same-origin\r\n", json) ==
          200);
    CHECK(status_of("", json) == 200);
}
