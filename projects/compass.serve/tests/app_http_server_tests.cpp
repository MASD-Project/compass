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
#include "compass.serve/app/http_server.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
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
#include "compass.serve/net/answer.hpp"

namespace {

using namespace compass::serve;
using Catch::Matchers::ContainsSubstring;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;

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
        router.add_route(route_of(router, "/slow", "get_slow", [](const domain::http_request&) {
            std::this_thread::sleep_for(1500ms);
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
    explicit running(stub& s, app::server_options o = {}) {
        o.address = "127.0.0.1";
        o.port = 0;
        o.log = [&s](std::string_view line) {
            const std::lock_guard lock(s.log_mutex);
            s.log.emplace_back(line);
        };
        server_.emplace(
            s.router,
            [&s](domain::http_request&) -> std::optional<domain::http_response> {
                ++s.admitted;
                if (s.refuse_all)
                    return domain::http_response::api_error(domain::http_status::forbidden,
                                                            "forbidden", "No.");
                return std::nullopt;
            },
            o);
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
    CHECK(took < 1000ms);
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
