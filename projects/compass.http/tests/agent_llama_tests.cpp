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
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/bind_cancellation_slot.hpp>
#include <boost/asio/cancellation_signal.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/read.hpp>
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
#include "llama_stub.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace bhttp = beast::http;
using tcp = asio::ip::tcp;
using namespace std::chrono_literals;
using compass::db::codec::json_document;
using compass::http::tests::drain;
using compass::http::tests::llama_stub;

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

messages::agent_passages_event event_of(const ops::agent_retrieval& found,
                                        std::uint32_t retrieval_ms) {
    return ops::agent_passages_event_of(found, retrieval_ms);
}

std::uint16_t closed_port() {
    asio::io_context io;
    tcp::acceptor a(io, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
    return a.local_endpoint().port();
}

/// A sink that keeps what the stream records, for a test to inspect.
struct recording_sink final : agent::turn_sink {
    void record(agent::turn_record r) noexcept override {
        const std::lock_guard lock(mutex);
        terminals.push_back(std::move(r));
    }
    void record_partial(std::int64_t turn, std::string answer,
                        std::string thought) noexcept override {
        const std::lock_guard lock(mutex);
        partials.push_back({turn, std::move(answer), std::move(thought)});
    }
    std::mutex mutex;
    std::vector<agent::turn_record> terminals;
    std::vector<std::tuple<std::int64_t, std::string, std::string>> partials;
};

}

TEST_CASE("the agent streams the passages, the model's answer a piece at a time, then "
          "the citations, dropping a number no passage had",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::ready, {"The log records", " the weather [1]", " and [7]."});
    const auto found = one_passage();
    agent::answer_stream s(stub.settings(), found, event_of(found, 3),
                           "What does the keeper's log record?", {},
                           std::chrono::steady_clock::now());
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
    CHECK(done->root().member("prompt_tokens").integer() == 1234);
    CHECK(done->root().member("generated_tokens").integer() == 56);
    CHECK(done->root().member("finish_reason").text() == "stop");
    CHECK(done->root().member("first_token_ms").integer() > 0);

    const auto asked = json_document::parse(stub.last_body());
    REQUIRE(asked);
    CHECK_THAT(std::string(asked->root().member("messages").element(1).member("content").text_or()),
               ContainsSubstring("[1] (knowledge) Hello › The log"));
}

TEST_CASE("the agent streams the model's reasoning as thought events and settles it "
          "with the answer",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::ready, {"The log records the weather [1]."},
                    {"First,", " I think."});
    const auto found = one_passage();
    auto sink = std::make_shared<recording_sink>();
    agent::answer_options options;
    options.turn = 7;
    options.sink = sink;
    options.context.context_tokens = 65536;
    options.context.history_budget = 24000;
    options.context.history_turns = 2;
    options.context.history_bytes = 317;
    options.context.dropped_turns = 3;
    agent::answer_stream s(stub.settings(), found, event_of(found, 3),
                           "What does the keeper's log record?", {},
                           std::chrono::steady_clock::now(), options);
    const auto events = drain(s);
    REQUIRE(events.size() == 5);
    CHECK(events[0].name == "passages");
    CHECK(events[1].name == "thought");
    CHECK(events[1].data == R"({"text":"First,"})");
    CHECK(events[2].name == "thought");
    CHECK(events[2].data == R"({"text":" I think."})");
    CHECK(events[3].name == "token");
    CHECK(events[4].name == "done");
    const auto done = json_document::parse(events[4].data);
    REQUIRE(done);
    CHECK(done->root().member("context_tokens").integer() == 65536);
    CHECK(done->root().member("history_budget").integer() == 24000);
    CHECK(done->root().member("history_turns").integer() == 2);
    CHECK(done->root().member("history_bytes").integer() == 317);
    CHECK(done->root().member("dropped_turns").integer() == 3);

    REQUIRE(sink->terminals.size() == 1);
    CHECK(sink->terminals.front().turn == 7);
    CHECK(sink->terminals.front().answer == "The log records the weather [1].");
    CHECK(sink->terminals.front().thought == "First, I think.");

    const auto asked = json_document::parse(stub.last_body());
    REQUIRE(asked);
    CHECK(asked->root().member("max_tokens").integer() == ops::answer_token_cap);
    CHECK(asked->root().member("chat_template_kwargs").member("enable_thinking").flag() == true);
}

TEST_CASE("with no passages the agent still asks the model, which is told no document "
          "matched, and nothing is cited",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::ready,
                    {"No compass document matched your question", " [1]."});
    agent::answer_stream s(stub.settings(), {}, event_of({}, 1), "how do i build qwen", {},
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
    agent::answer_stream s(nobody, one_passage(), event_of(one_passage(), 0), "q", {},
                           std::chrono::steady_clock::now());
    const auto events = drain(s, 4096);
    REQUIRE(events.size() == 2);
    CHECK(events[1].name == "failure");
    CHECK_THAT(events[1].data, ContainsSubstring(R"("code":"not_running")"));
    CHECK_THAT(events[1].data, ContainsSubstring("Start it with: llama-server --model"));

    const auto status = agent::status(nobody);
    CHECK(status.health == messages::agent_health::not_running);
    CHECK(status.model == "Qwen2.5-7B-Instruct-Q4_K_M.gguf");
    CHECK_THAT(status.start, ContainsSubstring("--port " + std::to_string(nobody.port)));
    CHECK_THAT(status.start, ContainsSubstring("--ctx-size 65536"));
}

TEST_CASE("a health check that never answers is named and gives up",
          "[agent][llama][status]") {
    // A peer that accepts the connection and never writes exercises the
    // health check's timeout and the coroutine's return after it; under
    // memcheck this is the path whose state leaked before the fix.
    asio::io_context io;
    tcp::acceptor acceptor(io, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
    const auto port = acceptor.local_endpoint().port();
    std::atomic<bool> release{false};
    std::thread silent([&] {
        tcp::socket peer(io);
        beast::error_code ec;
        acceptor.accept(peer, ec);
        if (ec)
            return;
        while (!release) {
            std::this_thread::sleep_for(10ms);
        }
    });

    types::agent_settings s;
    s.host = "127.0.0.1";
    s.port = port;
    s.model = "qwen.gguf";
    const auto started = std::chrono::steady_clock::now();
    const auto status = agent::status(s);
    const auto took = std::chrono::steady_clock::now() - started;

    CHECK(status.health == messages::agent_health::failing);
    CHECK_THAT(status.detail, ContainsSubstring("did not answer"));
    CHECK(took < 10s);

    release = true;
    silent.join();
}

TEST_CASE("the agent tells a model still loading from one that answers", "[agent][llama]") {
    llama_stub loading(llama_stub::mode::loading);
    agent::answer_stream s(loading.settings(), one_passage(), event_of(one_passage(), 0), "q",
                           {}, std::chrono::steady_clock::now());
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

TEST_CASE("the agent names the model and the window the server has loaded, not those "
          "configured",
          "[agent][llama][status]") {
    llama_stub stub(llama_stub::mode::ready);
    CHECK(agent::status(stub.settings()).model == "qwen.gguf");

    stub.loaded("qwen4-35b-a3b");
    const auto aliased = agent::status(stub.settings());
    CHECK(aliased.model == "qwen4-35b-a3b");
    CHECK(aliased.context_tokens == 65536);
    CHECK_THAT(aliased.start, ContainsSubstring("--ctx-size 65536"));

    stub.loaded("qwen4-35b-a3b", 524288);
    CHECK(agent::status(stub.settings()).context_tokens == 524288);
    CHECK_THAT(aliased.start, ContainsSubstring("--model /models/qwen.gguf"));

    stub.loaded("/srv/models/other.gguf");
    CHECK(agent::status(stub.settings()).model == "other.gguf");

    llama_stub loading(llama_stub::mode::loading);
    loading.loaded("qwen4-35b-a3b");
    CHECK(agent::status(loading.settings()).model == "qwen.gguf");
}

TEST_CASE("a comment keeps the stream open while the model is silent, and the answer "
          "still arrives whole",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::slow, {"The log", " records", " the weather [1]."});
    agent::answer_options o;
    o.heartbeat = 40ms;
    agent::answer_stream s(stub.settings(), one_passage(), event_of(one_passage(), 0), "q", {},
                           std::chrono::steady_clock::now(), o);
    const auto events = drain(s);
    std::string answer;
    std::size_t comments_before_answer = 0;
    std::size_t comments_inside_answer = 0;
    for (const auto& e : events) {
        if (e.comment)
            ++(answer.empty() ? comments_before_answer : comments_inside_answer);
        if (e.name == "token")
            answer += json_document::parse(e.data)->root().member("text").text_or();
    }
    CHECK(comments_before_answer >= 2);
    CHECK(comments_inside_answer >= 2);
    CHECK(answer == "The log records the weather [1].");
    CHECK(events.front().name == "passages");
    CHECK(events.back().name == "done");
    CHECK_THAT(events.back().data, ContainsSubstring(R"("cited":[1])"));
}

TEST_CASE("the agent reads no more of llama-server's error or line than its limit",
          "[agent][llama]") {
    llama_stub huge(llama_stub::mode::huge_error);
    agent::answer_stream refused(huge.settings(), one_passage(), event_of(one_passage(), 0), "q",
                                 {}, std::chrono::steady_clock::now());
    const auto error = drain(refused, 4096);
    REQUIRE(error.size() == 2);
    CHECK_THAT(error[1].data, ContainsSubstring("answered 500: an error longer than compass "
                                                "reads"));

    llama_stub endless(llama_stub::mode::endless_line);
    agent::answer_stream unending(endless.settings(), one_passage(), event_of(one_passage(), 0),
                                  "q", {}, std::chrono::steady_clock::now());
    const auto line = drain(unending, 4096);
    REQUIRE(!line.empty());
    CHECK(line.back().name == "failure");
    CHECK_THAT(line.back().data, ContainsSubstring(R"("code":"failing")"));
    CHECK_THAT(line.back().data,
        ContainsSubstring("sent a line longer than compass reads"));
}

TEST_CASE("a failure names llama-server's address and command only when asked to",
          "[agent][llama]") {
    types::agent_settings nobody;
    nobody.port = closed_port();
    agent::answer_options o;
    o.names_server = false;
    agent::answer_stream s(nobody, one_passage(), event_of(one_passage(), 0), "q", {},
                           std::chrono::steady_clock::now(), o);
    const auto events = drain(s, 4096);
    REQUIRE(events.size() == 2);
    CHECK(events[1].data ==
          R"({"code":"not_running","message":"The agent's model is not running."})");
}

TEST_CASE("a caller who asks the agent's status while another asks takes the last answer, "
          "and one who asks alone asks llama-server",
          "[agent][llama]") {
    llama_stub stub(llama_stub::mode::slow);
    agent::shared_status status(stub.settings());
    CHECK(status.get().health == messages::agent_health::ready);
    messages::agent_health others = messages::agent_health::failing;
    std::thread other([&] { others = status.get().health; });
    while (stub.health_checks() < 2)
        std::this_thread::sleep_for(1ms);
    const auto asked = std::chrono::steady_clock::now();
    CHECK(status.get().health == messages::agent_health::ready);
    CHECK(std::chrono::steady_clock::now() - asked < 250ms);
    other.join();
    CHECK(others == messages::agent_health::ready);
    CHECK(stub.health_checks() == 2);
    CHECK(status.get().health == messages::agent_health::ready);
    CHECK(stub.health_checks() == 3);
}

namespace {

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

struct counting final : domain::awaitable_body_source {
    int left = 3;
    asio::awaitable<std::size_t> read(std::span<char> into) override {
        if (left == 0)
            co_return 0;
        --left;
        into[0] = static_cast<char>('a' + left);
        co_return 1;
    }
};

struct streaming_server final {
    explicit streaming_server(
        std::function<std::shared_ptr<domain::awaitable_body_source>()> make) {
        router.add_route(router.get("/stream")
                             .summary("stream")
                             .description("stream")
                             .catalogue("get_stream", "documents", "service", false)
                             .caller(domain::caller_need::view)
                             .handler([make](const domain::http_request&) {
                                 domain::http_response r;
                                 r.content_type = "text/event-stream";
                                 r.body_awaitable = make();
                                 return net::ready(std::move(r));
                             })
                             .build());
        app::server_options o;
        o.address = "127.0.0.1";
        o.port = 0;
        server.emplace(
            router, [](domain::http_request&) { return std::optional<domain::http_response>{}; },
            o);
        running = std::thread([this] { server->run(); });
    }
    ~streaming_server() {
        if (running.joinable()) {
            server->stop();
            running.join();
        }
    }
    streaming_server(const streaming_server&) = delete;
    streaming_server& operator=(const streaming_server&) = delete;

    tcp::socket ask(asio::io_context& io, std::string_view version) const {
        tcp::socket socket(io);
        socket.connect(tcp::endpoint(asio::ip::make_address("127.0.0.1"), server->port()));
        asio::write(socket, asio::buffer(std::format("GET /stream HTTP/{}\r\nHost: localhost\r\n\r\n",
                                                     version)));
        return socket;
    }

    net::router router;
    std::optional<app::http_server> server;
    std::thread running;
};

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
    while (parser.get().body().empty())
        bhttp::read_some(socket, buffer, parser);
    CHECK(parser.get().body() == "c");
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

TEST_CASE("a client of HTTP/1.0 gets a streamed body unframed, ended by the close",
          "[agent][http]") {
    const streaming_server s([] { return std::make_shared<counting>(); });
    asio::io_context io;
    auto socket = s.ask(io, "1.0");
    std::string all;
    beast::error_code ec;
    asio::read(socket, asio::dynamic_buffer(all), ec);
    CHECK(ec == asio::error::eof);
    CHECK_THAT(all, Catch::Matchers::StartsWith("HTTP/1.0 200 OK\r\n"));
    CHECK(all.find("Transfer-Encoding") == std::string::npos);
    CHECK(all.ends_with("\r\n\r\ncba"));
}

TEST_CASE("a server asked to stop ends its open streams instead of waiting out its grace",
          "[agent][http]") {
    auto gone = std::make_shared<std::atomic<bool>>(false);
    streaming_server s([gone] { return std::make_shared<waiting>(gone); });
    asio::io_context io;
    auto socket = s.ask(io, "1.1");
    beast::flat_buffer buffer;
    bhttp::response_parser<bhttp::string_body> parser;
    bhttp::read_header(socket, buffer, parser);
    while (parser.get().body().empty())
        bhttp::read_some(socket, buffer, parser);
    const auto asked = std::chrono::steady_clock::now();
    s.server->stop();
    s.running.join();
    CHECK(std::chrono::steady_clock::now() - asked < 2s);
    CHECK(*gone);
}

TEST_CASE("clients that close just as the stream's next piece arrives leave the server "
          "serving",
          "[.stress][agent][http]") {
    struct ticking final : domain::awaitable_body_source {
        asio::awaitable<std::size_t> read(std::span<char> into) override {
            asio::steady_timer t(co_await asio::this_coro::executor, 2ms);
            co_await t.async_wait(asio::use_awaitable);
            into[0] = '.';
            co_return 1;
        }
    };
    const streaming_server s([] { return std::make_shared<ticking>(); });
    const auto ask_and_leave = [&](std::chrono::microseconds after) {
        asio::io_context io;
        auto socket = s.ask(io, "1.1");
        beast::flat_buffer buffer;
        bhttp::response_parser<bhttp::string_body> parser;
        bhttp::read_header(socket, buffer, parser);
        std::this_thread::sleep_for(after);
    };
    std::vector<std::thread> clients;
    for (int c = 0; c < 8; ++c)
        clients.emplace_back([&, c] {
            for (int i = 0; i < 50; ++i)
                ask_and_leave(std::chrono::microseconds(1000 + 137 * ((c + i) % 23)));
        });
    for (auto& c : clients)
        c.join();

    asio::io_context io;
    auto socket = s.ask(io, "1.1");
    beast::flat_buffer buffer;
    bhttp::response_parser<bhttp::string_body> parser;
    bhttp::read_header(socket, buffer, parser);
    while (parser.get().body().size() < 3)
        bhttp::read_some(socket, buffer, parser);
    CHECK(parser.get().body().starts_with("..."));
}

TEST_CASE("a session stream records one done turn with the answer and the event it sent",
          "[agent][llama][sink]") {
    llama_stub stub(llama_stub::mode::ready, {"The log records", " the weather [1]."});
    auto sink = std::make_shared<recording_sink>();
    agent::answer_options o;
    o.turn = 7;
    o.sink = sink;
    const auto found = one_passage();
    agent::answer_stream s(stub.settings(), found, event_of(found, 3), "q",
                           std::vector<ops::agent_exchange>{{"prior question", "prior [1]"}},
                           std::chrono::steady_clock::now(), o);
    static_cast<void>(drain(s));

    REQUIRE(sink->terminals.size() == 1);
    const auto& r = sink->terminals.front();
    CHECK(r.turn == 7);
    CHECK(r.end == agent::turn_end::done);
    CHECK(r.answer == "The log records the weather [1].");
    REQUIRE(r.done);
    CHECK(r.done->cited == std::vector<std::uint32_t>{1});
    CHECK(r.done->total_ms > 0);
    CHECK_FALSE(r.failure);

    const auto asked = json_document::parse(stub.last_body());
    REQUIRE(asked);
    const auto messages = asked->root().member("messages");
    REQUIRE(messages.size() == 4);
    CHECK(messages.element(1).member("content").text_or() == "prior question");
    CHECK(messages.element(2).member("content").text_or() == "prior [cited earlier]");
}

TEST_CASE("a session stream records its failure, and any partial answer with it",
          "[agent][llama][sink]") {
    types::agent_settings nobody;
    nobody.port = closed_port();
    auto sink = std::make_shared<recording_sink>();
    agent::answer_options o;
    o.turn = 9;
    o.sink = sink;
    const auto found = one_passage();
    agent::answer_stream s(nobody, found, event_of(found, 0), "q",
                           std::vector<ops::agent_exchange>{}, std::chrono::steady_clock::now(), o);
    static_cast<void>(drain(s, 4096));

    REQUIRE(sink->terminals.size() == 1);
    const auto& r = sink->terminals.front();
    CHECK(r.turn == 9);
    CHECK(r.end == agent::turn_end::failed);
    REQUIRE(r.failure);
    CHECK(r.failure->code == messages::agent_health::not_running);
    CHECK(r.answer.empty());
}

TEST_CASE("a stream destroyed while answering records stopped with the partial text",
          "[agent][llama][sink]") {
    llama_stub stub(llama_stub::mode::slow, std::vector<std::string>(24, "word "));
    auto sink = std::make_shared<recording_sink>();
    agent::answer_options o;
    o.turn = 11;
    o.sink = sink;
    o.partial_every = 10ms;
    const auto found = one_passage();
    asio::io_context io;
    auto s = std::make_unique<agent::answer_stream>(
        stub.settings(), found, event_of(found, 0), "q", std::vector<ops::agent_exchange>{},
        std::chrono::steady_clock::now(), o);
    std::size_t taken = 0;
    asio::co_spawn(
        io,
        [&]() -> asio::awaitable<void> {
            std::vector<char> buffer(4096);
            taken = co_await s->read(std::span(buffer));
        },
        asio::detached);
    // Wait until the stream has recorded a partial answer, rather than for a
    // fixed time: a slow machine may deliver bytes before any token parses,
    // and destroying the stream then leaves nothing to record.
    auto recorded_partial = [&] {
        const std::lock_guard lock(sink->mutex);
        return !sink->partials.empty() && !std::get<1>(sink->partials.back()).empty();
    };
    const auto streaming = std::chrono::steady_clock::now();
    while (!recorded_partial() && std::chrono::steady_clock::now() - streaming < 5s)
        io.run_for(10ms);
    REQUIRE(recorded_partial());
    CHECK(taken > 0);
    s.reset();
    io.run();

    const auto waited = std::chrono::steady_clock::now();
    while (sink->terminals.empty() && std::chrono::steady_clock::now() - waited < 5s)
        std::this_thread::sleep_for(10ms);
    REQUIRE(sink->terminals.size() == 1);
    const auto& r = sink->terminals.front();
    CHECK(r.turn == 11);
    CHECK(r.end == agent::turn_end::stopped);
    CHECK_FALSE(r.answer.empty());
    CHECK_FALSE(r.done);
    CHECK_FALSE(r.failure);
}

TEST_CASE("a growing answer is snapshotted while it streams", "[agent][llama][sink]") {
    llama_stub stub(llama_stub::mode::slow, std::vector<std::string>(24, "word "));
    auto sink = std::make_shared<recording_sink>();
    agent::answer_options o;
    o.turn = 12;
    o.sink = sink;
    o.partial_every = 10ms;
    const auto found = one_passage();
    agent::answer_stream s(stub.settings(), found, event_of(found, 0), "q",
                           std::vector<ops::agent_exchange>{}, std::chrono::steady_clock::now(), o);
    static_cast<void>(drain(s, 4096));

    REQUIRE_FALSE(sink->partials.empty());
    REQUIRE(sink->terminals.size() == 1);
    const auto& done = sink->terminals.front();
    CHECK(done.end == agent::turn_end::done);
    for (const auto& [turn, answer, thinking] : sink->partials) {
        CHECK(turn == 12);
        CHECK_FALSE(answer.empty());
        CHECK(thinking.empty());
        CHECK(done.answer.starts_with(answer));
    }
}
