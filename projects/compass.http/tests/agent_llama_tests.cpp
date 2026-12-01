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
#include "compass.http/agent/llama.hpp"

#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.http/app/http_server.hpp"
#include "compass.http/net/answer.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace bhttp = beast::http;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;
using compass::db::codec::json_document;

class llama_stub final {
public:
    enum class mode { ready, loading };

    explicit llama_stub(mode m, std::vector<std::string> pieces = {})
        : mode_(m)
        , pieces_(std::move(pieces))
        , acceptor_(io_, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0)) {
        thread_ = std::thread([this] { serve(); });
    }
    ~llama_stub() {
        stopping_ = true;
        beast::error_code ignored;
        tcp::socket poke(io_);
        poke.connect(acceptor_.local_endpoint(), ignored);
        thread_.join();
    }
    llama_stub(const llama_stub&) = delete;
    llama_stub& operator=(const llama_stub&) = delete;

    types::agent_settings settings() const {
        types::agent_settings s;
        s.port = acceptor_.local_endpoint().port();
        s.model = "/models/qwen.gguf";
        return s;
    }
    std::string last_body() {
        const std::lock_guard lock(mutex_);
        return last_body_;
    }

private:
    void serve() {
        while (!stopping_) {
            tcp::socket socket(io_);
            beast::error_code ec;
            acceptor_.accept(socket, ec);
            if (ec || stopping_)
                return;
            beast::flat_buffer buffer;
            bhttp::request<bhttp::string_body> request;
            bhttp::read(socket, buffer, request, ec);
            if (ec)
                continue;
            {
                const std::lock_guard lock(mutex_);
                last_body_ = request.body();
            }
            if (request.target() == "/health")
                answer_health(socket);
            else
                answer_chat(socket);
            socket.shutdown(tcp::socket::shutdown_both, ec);
        }
    }
    void answer_health(tcp::socket& socket) {
        bhttp::response<bhttp::string_body> r{
            mode_ == mode::ready ? bhttp::status::ok : bhttp::status::service_unavailable, 11};
        r.set(bhttp::field::content_type, "application/json");
        r.body() = mode_ == mode::ready
                       ? R"({"status":"ok"})"
                       : R"({"error":{"code":503,"message":"Loading model","type":"unavailable_error"}})";
        r.prepare_payload();
        beast::error_code ec;
        bhttp::write(socket, r, ec);
    }
    void answer_chat(tcp::socket& socket) {
        beast::error_code ec;
        if (mode_ == mode::loading) {
            answer_health(socket);
            return;
        }
        asio::write(socket,
                    asio::buffer(std::string("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                                             "Transfer-Encoding: chunked\r\n\r\n")),
                    ec);
        std::vector<std::string> events;
        for (const auto& p : pieces_) {
            auto doc = json_document::make_object();
            auto delta = doc.root().add_array("choices").push_object().add_object("delta");
            delta.set("content", p);
            events.push_back("data: " + doc.write() + "\n\n");
        }
        events.push_back(
            R"(data: {"choices":[{"finish_reason":"stop","delta":{}}],"timings":{"prompt_n":120,"predicted_n":12,"predicted_per_second":5.5}})"
            "\n\n");
        events.push_back("data: [DONE]\n\n");
        for (const auto& e : events) {
            std::this_thread::sleep_for(20ms);
            asio::write(socket, asio::buffer(std::format("{:x}\r\n{}\r\n", e.size(), e)), ec);
        }
        asio::write(socket, asio::buffer(std::string("0\r\n\r\n")), ec);
    }

    mode mode_;
    std::vector<std::string> pieces_;
    asio::io_context io_;
    tcp::acceptor acceptor_;
    std::thread thread_;
    std::atomic<bool> stopping_ = false;
    std::mutex mutex_;
    std::string last_body_;
};

struct event {
    std::string name;
    std::string data;
};

std::vector<event> drain(domain::awaitable_body_source& s, std::size_t piece = 7) {
    asio::io_context io;
    auto text = asio::co_spawn(
        io,
        [&]() -> asio::awaitable<std::string> {
            std::string out;
            std::vector<char> buffer(piece);
            for (;;) {
                const auto n = co_await s.read(std::span(buffer));
                if (n == 0)
                    co_return out;
                out.append(buffer.data(), n);
            }
        },
        asio::use_future);
    io.run();
    const auto all = text.get();
    std::vector<event> out;
    std::size_t at = 0;
    for (auto end = all.find("\n\n"); end != std::string::npos; end = all.find("\n\n", at)) {
        const std::string_view frame(all.data() + at, end - at);
        const auto newline = frame.find('\n');
        out.push_back({std::string(frame.substr(7, newline - 7)),
                       std::string(frame.substr(newline + 7))});
        at = end + 2;
    }
    return out;
}

ops::agent_retrieval one_passage() {
    ops::agent_retrieval r;
    r.queries = {"lighthouse keeper"};
    ops::agent_passage_text p;
    p.given.number = 1;
    p.given.org_id = "HELLO";
    p.given.title = "Hello";
    p.given.heading_path = {"The log"};
    p.given.anchor = "the-log";
    p.given.kind = messages::hit_kind::knowledge;
    p.text = "Each night the lighthouse keeper's log records the weather.";
    r.passages.push_back(std::move(p));
    return r;
}

std::uint16_t closed_port() {
    asio::io_context io;
    tcp::acceptor a(io, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
    return a.local_endpoint().port();
}

}

TEST_CASE("the agent streams the passages, the model's answer a piece at a time, then "
          "the citations, dropping a number no passage had",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::ready, {"The log records", " the weather [1]", " and [7]."});
    agent::answer_stream s(stub.settings(), one_passage(), "What does the keeper's log record?",
                           3, std::chrono::steady_clock::now());
    const auto events = drain(s);
    REQUIRE(events.size() == 5);
    CHECK(events[0].name == "passages");
    CHECK_THAT(events[0].data, ContainsSubstring(R"("anchor":"the-log")"));
    CHECK_THAT(events[0].data, ContainsSubstring(R"("kind":"knowledge")"));
    CHECK_THAT(events[0].data, ContainsSubstring(R"("retrieval_ms":3)"));
    CHECK(events[1].name == "token");
    CHECK(events[1].data == R"({"text":"The log records"})");
    CHECK(events[3].data == R"({"text":" and [7]."})");
    CHECK(events[4].name == "done");
    const auto done = json_document::parse(events[4].data);
    REQUIRE(done);
    CHECK(done->root().member("cited").element(0).integer() == 1);
    CHECK(done->root().member("cited").size() == 1);
    CHECK(done->root().member("dropped").element(0).integer() == 7);
    CHECK(done->root().member("prompt_tokens").integer() == 120);
    CHECK(done->root().member("generated_tokens").integer() == 12);
    CHECK(done->root().member("finish_reason").text() == "stop");
    CHECK(done->root().member("first_token_ms").integer() > 0);

    const auto asked = json_document::parse(stub.last_body());
    REQUIRE(asked);
    CHECK_THAT(std::string(asked->root().member("messages").element(1).member("content").text_or()),
               ContainsSubstring("[1] (knowledge) Hello › The log"));
}

TEST_CASE("with no passages the agent still asks the model, which is told no document "
          "matched, and nothing is cited",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::ready,
                    {"No compass document matched your question", " [1]."});
    agent::answer_stream s(stub.settings(), {}, "how do i build qwen", 1,
                           std::chrono::steady_clock::now());
    const auto events = drain(s);
    REQUIRE(events.size() == 4);
    CHECK(events[0].data == R"({"queries":[],"passages":[],"retrieval_ms":1})");
    const auto done = json_document::parse(events.back().data);
    REQUIRE(done);
    CHECK(done->root().member("cited").size() == 0);
    CHECK(done->root().member("dropped").element(0).integer() == 1);
    const auto asked = json_document::parse(stub.last_body());
    REQUIRE(asked);
    CHECK_THAT(std::string(asked->root().member("messages").element(0).member("content").text_or()),
               ContainsSubstring("no document matched"));
}

TEST_CASE("the agent says llama-server is not running, and how to start it", "[agent][llama]") {
    types::agent_settings nobody;
    nobody.port = closed_port();
    agent::answer_stream s(nobody, one_passage(), "q", 0, std::chrono::steady_clock::now());
    const auto events = drain(s, 4096);
    REQUIRE(events.size() == 2);
    CHECK(events[1].name == "failure");
    CHECK_THAT(events[1].data, ContainsSubstring(R"("code":"not_running")"));
    CHECK_THAT(events[1].data, ContainsSubstring("Start it with: llama-server --model"));

    const auto status = agent::status(nobody);
    CHECK(status.health == messages::agent_health::not_running);
    CHECK(status.model == "Qwen2.5-7B-Instruct-Q4_K_M.gguf");
    CHECK_THAT(status.start, ContainsSubstring("--port " + std::to_string(nobody.port)));
}

TEST_CASE("the agent tells a model still loading from one that answers", "[agent][llama]") {
    llama_stub loading(llama_stub::mode::loading);
    agent::answer_stream s(loading.settings(), one_passage(), "q", 0,
                           std::chrono::steady_clock::now());
    const auto events = drain(s);
    REQUIRE(events.size() == 2);
    CHECK_THAT(events[1].data, ContainsSubstring(R"("code":"loading")"));
    CHECK_THAT(events[1].data, ContainsSubstring("Loading model"));
    CHECK(agent::status(loading.settings()).health == messages::agent_health::loading);

    llama_stub ready(llama_stub::mode::ready);
    const auto status = agent::status(ready.settings());
    CHECK(status.health == messages::agent_health::ready);
    CHECK(status.model == "qwen.gguf");
    CHECK(status.detail.empty());
}

TEST_CASE("the server writes a streamed body as its source produces it", "[agent][http]") {
    struct ticking final : domain::awaitable_body_source {
        int left = 3;
        asio::awaitable<std::size_t> read(std::span<char> into) override {
            if (left == 0)
                co_return 0;
            if (left < 3) {
                asio::steady_timer t(co_await asio::this_coro::executor, 400ms);
                co_await t.async_wait(asio::use_awaitable);
            }
            --left;
            into[0] = static_cast<char>('a' + left);
            co_return 1;
        }
    };
    net::router router;
    router.add_route(router.get("/ticks")
                         .summary("ticks")
                         .description("ticks")
                         .catalogue("get_ticks", "documents", "service", false)
                         .caller(domain::caller_need::view)
                         .handler([](const domain::http_request&) {
                             domain::http_response r;
                             r.content_type = "text/event-stream";
                             r.body_awaitable = std::make_shared<ticking>();
                             return net::ready(std::move(r));
                         })
                         .build());
    app::server_options o;
    o.address = "127.0.0.1";
    o.port = 0;
    app::http_server server(
        router, [](domain::http_request&) { return std::optional<domain::http_response>{}; }, o);
    std::thread running([&] { server.run(); });

    asio::io_context io;
    tcp::socket socket(io);
    socket.connect(tcp::endpoint(asio::ip::make_address("127.0.0.1"), server.port()));
    const std::string ask = "GET /ticks HTTP/1.1\r\nHost: localhost\r\n\r\n";
    asio::write(socket, asio::buffer(ask));
    beast::flat_buffer buffer;
    bhttp::response_parser<bhttp::string_body> parser;
    bhttp::read_header(socket, buffer, parser);
    CHECK(parser.get()[bhttp::field::content_type] == "text/event-stream");
    CHECK(parser.chunked());
    const auto started = std::chrono::steady_clock::now();
    while (parser.get().body().empty())
        bhttp::read_some(socket, buffer, parser);
    CHECK(parser.get().body() == "c");
    CHECK(std::chrono::steady_clock::now() - started < 300ms);
    bhttp::read(socket, buffer, parser);
    CHECK(parser.get().body() == "cba");

    asio::write(socket, asio::buffer(ask));
    bhttp::response_parser<bhttp::string_body> again;
    bhttp::read(socket, buffer, again);
    CHECK(again.get().body() == "cba");

    server.stop();
    running.join();
}

TEST_CASE("a client that goes away ends the wait for the stream's next piece",
          "[agent][http]") {
    struct waiting final : domain::awaitable_body_source {
        std::shared_ptr<std::atomic<bool>> gone;
        explicit waiting(std::shared_ptr<std::atomic<bool>> g) : gone(std::move(g)) {}
        ~waiting() override { *gone = true; }
        bool started = false;
        asio::awaitable<std::size_t> read(std::span<char> into) override {
            if (!started) {
                started = true;
                into[0] = 'a';
                co_return 1;
            }
            asio::steady_timer t(co_await asio::this_coro::executor, 30s);
            co_await t.async_wait(asio::use_awaitable);
            co_return 0;
        }
    };
    auto gone = std::make_shared<std::atomic<bool>>(false);
    net::router router;
    router.add_route(router.get("/wait")
                         .summary("wait")
                         .description("wait")
                         .catalogue("get_wait", "documents", "service", false)
                         .caller(domain::caller_need::view)
                         .handler([gone](const domain::http_request&) {
                             domain::http_response r;
                             r.content_type = "text/event-stream";
                             r.body_awaitable = std::make_shared<waiting>(gone);
                             return net::ready(std::move(r));
                         })
                         .build());
    app::server_options o;
    o.address = "127.0.0.1";
    o.port = 0;
    app::http_server server(
        router, [](domain::http_request&) { return std::optional<domain::http_response>{}; }, o);
    std::thread running([&] { server.run(); });
    {
        asio::io_context io;
        tcp::socket socket(io);
        socket.connect(tcp::endpoint(asio::ip::make_address("127.0.0.1"), server.port()));
        asio::write(socket, asio::buffer(std::string("GET /wait HTTP/1.1\r\nHost: localhost\r\n\r\n")));
        beast::flat_buffer buffer;
        bhttp::response_parser<bhttp::string_body> parser;
        bhttp::read_header(socket, buffer, parser);
        while (parser.get().body().empty())
            bhttp::read_some(socket, buffer, parser);
    }
    const auto closed = std::chrono::steady_clock::now();
    while (!*gone && std::chrono::steady_clock::now() - closed < 5s)
        std::this_thread::sleep_for(10ms);
    CHECK(*gone);
    CHECK(std::chrono::steady_clock::now() - closed < 2s);
    server.stop();
    running.join();
}
