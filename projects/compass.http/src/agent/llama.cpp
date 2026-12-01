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

#include <algorithm>
#include <future>
#include <optional>
#include <tuple>
#include <utility>
#include <boost/asio/as_tuple.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/use_future.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"

namespace compass::http::agent {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace bhttp = beast::http;
using tcp = asio::ip::tcp;
using messages::agent_health;

namespace {

constexpr auto connect_limit = std::chrono::seconds(5);
constexpr auto write_limit = std::chrono::seconds(30);
constexpr std::uint64_t error_answer_limit = 64 * 1024;

constexpr auto silence_limit = std::chrono::seconds(600);

std::string address(const types::agent_settings& s) {
    return s.host + ":" + std::to_string(s.port);
}

std::string file_name(std::string_view path) {
    const auto slash = path.find_last_of('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

asio::awaitable<beast::error_code> connect(beast::tcp_stream& stream,
                                           const types::agent_settings& s) {
    tcp::resolver resolver(stream.get_executor());
    auto [resolved, results] = co_await resolver.async_resolve(
        s.host, std::to_string(s.port), asio::as_tuple(asio::use_awaitable));
    if (resolved)
        co_return resolved;
    stream.expires_after(connect_limit);
    auto [connected, endpoint] =
        co_await stream.async_connect(results, asio::as_tuple(asio::use_awaitable));
    co_return connected;
}

std::string said(std::string_view body) {
    if (auto doc = db::codec::json_document::parse(body)) {
        const auto message = doc->root().member("error").member("message").text();
        if (message)
            return std::string(*message);
    }
    return std::string(body.substr(0, 200));
}

asio::awaitable<messages::agent_status_response> check(types::agent_settings s) {
    messages::agent_status_response out;
    out.model = file_name(s.model);
    out.server = address(s);
    out.start = start_command(s);
    beast::tcp_stream stream(co_await asio::this_coro::executor);
    if (const auto failed = co_await connect(stream, s)) {
        out.health = agent_health::not_running;
        out.detail = "Nothing answers at " + out.server + ": " + failed.message() + ".";
        co_return out;
    }
    bhttp::request<bhttp::empty_body> request{bhttp::verb::get, "/health", 11};
    request.set(bhttp::field::host, out.server);
    stream.expires_after(std::chrono::seconds(2));
    auto [wrote, written] =
        co_await bhttp::async_write(stream, request, asio::as_tuple(asio::use_awaitable));
    beast::flat_buffer buffer;
    bhttp::response<bhttp::string_body> response;
    beast::error_code read;
    if (!wrote)
        std::tie(read, std::ignore) = co_await bhttp::async_read(
            stream, buffer, response, asio::as_tuple(asio::use_awaitable));
    if (wrote || read) {
        out.health = agent_health::failing;
        out.detail = "llama-server at " + out.server + " did not answer its health check: " +
                     (wrote ? wrote : read).message() + ".";
    } else if (response.result() == bhttp::status::ok) {
        out.health = agent_health::ready;
    } else if (response.result() == bhttp::status::service_unavailable) {
        out.health = agent_health::loading;
        out.detail = said(response.body());
    } else {
        out.health = agent_health::failing;
        out.detail = said(response.body());
    }
    co_return out;
}

}

struct answer_stream::exchange {
    explicit exchange(const asio::any_io_executor& ex) : stream(ex) {}

    beast::tcp_stream stream;
    beast::flat_buffer buffer;
    bhttp::response_parser<bhttp::string_body> parser;
    bool told_done = false;
};

std::string start_command(const types::agent_settings& s) {
    return "llama-server --model " + s.model + " --host " + s.host + " --port " +
           std::to_string(s.port) + " --ctx-size 8192 --jinja --no-ui";
}

messages::agent_status_response status(const types::agent_settings& s) {
    asio::io_context io;
    auto result = asio::co_spawn(io, check(s), asio::use_future);
    io.run_for(std::chrono::seconds(3));
    if (result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        return result.get();
    messages::agent_status_response out;
    out.model = file_name(s.model);
    out.server = address(s);
    out.start = start_command(s);
    out.health = agent_health::failing;
    out.detail = "llama-server at " + out.server + " did not answer within three seconds.";
    return out;
}

answer_stream::answer_stream(types::agent_settings server, ops::agent_retrieval found,
                             std::string question, std::uint32_t retrieval_ms,
                             std::chrono::steady_clock::time_point asked)
    : server_(std::move(server))
    , found_(std::move(found))
    , question_(std::move(question))
    , retrieval_ms_(retrieval_ms)
    , asked_(asked) {}

answer_stream::~answer_stream() = default;

asio::awaitable<std::size_t> answer_stream::read(std::span<char> into) {
    while (out_.empty() && phase_ != phase::ended)
        co_await advance();
    if (phase_ == phase::ended)
        exchange_.reset();
    const auto n = std::min(into.size(), out_.size());
    std::copy_n(out_.data(), n, into.data());
    out_.erase(0, n);
    co_return n;
}

asio::awaitable<void> answer_stream::advance() {
    switch (phase_) {
    case phase::passages: {
        messages::agent_passages_event e;
        e.queries = found_.queries;
        e.retrieval_ms = retrieval_ms_;
        for (const auto& p : found_.passages)
            e.passages.push_back(p.given);
        out_ += ops::agent_event(
            "passages", db::codec::wire_traits<messages::agent_passages_event>::write_json(e));
        phase_ = phase::asking;
        co_return;
    }
    case phase::asking: co_await ask(); co_return;
    case phase::answering: co_await answer_more(); co_return;
    case phase::ended: co_return;
    }
}

asio::awaitable<void> answer_stream::ask() {
    exchange_ = std::make_unique<exchange>(co_await asio::this_coro::executor);
    auto& x = *exchange_;
    if (const auto failed = co_await connect(x.stream, server_)) {
        fail(agent_health::not_running, "llama-server is not running at " + address(server_) +
                                            ". Start it with: " + start_command(server_));
        co_return;
    }
    bhttp::request<bhttp::string_body> request{bhttp::verb::post, "/v1/chat/completions", 11};
    request.set(bhttp::field::host, address(server_));
    request.set(bhttp::field::content_type, "application/json");
    request.body() = ops::agent_chat_body(ops::agent_prompt_for(question_, found_.passages));
    request.prepare_payload();
    x.stream.expires_after(write_limit);
    auto [wrote, written] =
        co_await bhttp::async_write(x.stream, request, asio::as_tuple(asio::use_awaitable));
    if (wrote) {
        fail(agent_health::failing, "llama-server at " + address(server_) +
                                        " did not take the question: " + wrote.message() + ".");
        co_return;
    }
    x.parser.body_limit(boost::none);
    x.stream.expires_after(silence_limit);
    auto [read, head_bytes] = co_await bhttp::async_read_header(
        x.stream, x.buffer, x.parser, asio::as_tuple(asio::use_awaitable));
    if (read) {
        fail(agent_health::failing, "llama-server at " + address(server_) +
                                        " did not answer: " + read.message() + ".");
        co_return;
    }
    const auto result = x.parser.get().result();
    if (result != bhttp::status::ok) {
        x.parser.body_limit(error_answer_limit);
        co_await bhttp::async_read(x.stream, x.buffer, x.parser,
                                   asio::as_tuple(asio::use_awaitable));
        const auto what = said(x.parser.get().body());
        if (result == bhttp::status::service_unavailable)
            fail(agent_health::loading, "llama-server at " + address(server_) +
                                            " is still loading the model (" + what +
                                            "); ask again in a moment.");
        else
            fail(agent_health::failing, "llama-server at " + address(server_) + " answered " +
                                            std::to_string(static_cast<unsigned>(result)) +
                                            ": " + what);
        co_return;
    }
    phase_ = phase::answering;
    take_lines();
}

asio::awaitable<void> answer_stream::answer_more() {
    auto& x = *exchange_;
    if (x.told_done || x.parser.is_done()) {
        finish();
        co_return;
    }
    x.stream.expires_after(silence_limit);
    auto [read, bytes] = co_await bhttp::async_read_some(x.stream, x.buffer, x.parser,
                                                         asio::as_tuple(asio::use_awaitable));
    take_lines();
    if (phase_ == phase::ended || x.told_done || x.parser.is_done()) {
        if (phase_ != phase::ended)
            finish();
        co_return;
    }
    if (read)
        fail(agent_health::failing, "llama-server at " + address(server_) +
                                        " stopped answering: " + read.message() + ".");
}

void answer_stream::take_lines() {
    auto& x = *exchange_;
    auto& body = x.parser.get().body();
    std::size_t start = 0;
    for (auto end = body.find('\n', start); end != std::string::npos && phase_ != phase::ended;
         start = end + 1, end = body.find('\n', start)) {
        std::string_view line(body.data() + start, end - start);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (!line.starts_with("data: "))
            continue;
        line.remove_prefix(6);
        if (line == "[DONE]") {
            x.told_done = true;
            continue;
        }
        auto doc = db::codec::json_document::parse(line);
        if (!doc)
            continue;
        const auto root = doc->root();
        if (root.has("error")) {
            fail(agent_health::failing, "llama-server at " + address(server_) +
                                            " failed while answering: " + said(line));
            break;
        }
        const auto choice = root.member("choices").element(0);
        if (const auto text = choice.member("delta").member("content").text();
            text && !text->empty()) {
            if (answer_.empty())
                done_.first_token_ms = static_cast<std::uint32_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - asked_)
                        .count());
            answer_ += *text;
            messages::agent_token_event e;
            e.text = std::string(*text);
            out_ += ops::agent_event(
                "token", db::codec::wire_traits<messages::agent_token_event>::write_json(e));
        }
        if (const auto reason = choice.member("finish_reason").text())
            done_.finish_reason = std::string(*reason);
        if (const auto timings = root.member("timings"); timings.exists()) {
            done_.prompt_tokens =
                static_cast<std::uint32_t>(timings.member("prompt_n").integer().value_or(0));
            done_.generated_tokens =
                static_cast<std::uint32_t>(timings.member("predicted_n").integer().value_or(0));
            done_.tokens_per_second = timings.member("predicted_per_second").real().value_or(0);
        }
    }
    body.erase(0, start);
}

void answer_stream::finish() {
    const auto citations = ops::agent_cite(answer_, found_.passages.size());
    done_.cited = citations.cited;
    done_.dropped = citations.dropped;
    done_.total_ms = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                              asked_)
            .count());
    out_ += ops::agent_event(
        "done", db::codec::wire_traits<messages::agent_done_event>::write_json(done_));
    phase_ = phase::ended;
}

void answer_stream::fail(agent_health code, std::string message) {
    messages::agent_failure_event e;
    e.code = code;
    e.message = std::move(message);
    out_ += ops::agent_event(
        "failure", db::codec::wire_traits<messages::agent_failure_event>::write_json(e));
    phase_ = phase::ended;
}

}
