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
#include <atomic>
#include <future>
#include <limits>
#include <optional>
#include <mutex>
#include <tuple>
#include <utility>
#include <boost/asio/as_tuple.hpp>
#include <boost/asio/bind_cancellation_slot.hpp>
#include <boost/asio/cancellation_signal.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/deferred.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/experimental/channel.hpp>
#include <boost/asio/experimental/parallel_group.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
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
constexpr std::size_t line_limit = 1024 * 1024;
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
    beast::error_code invalid;
    const auto literal = asio::ip::make_address(s.host, invalid);
    if (!invalid) {
        stream.expires_after(connect_limit);
        const auto connected = co_await stream.async_connect(
            tcp::endpoint(literal, s.port), asio::as_tuple(asio::use_awaitable));
        co_return std::get<0>(connected);
    }
    tcp::resolver resolver(stream.get_executor());
    const auto resolved = co_await resolver.async_resolve(
        s.host, std::to_string(s.port), asio::as_tuple(asio::use_awaitable));
    const auto error = std::get<0>(resolved);
    if (error)
        co_return error;
    const auto results = std::get<1>(resolved);
    stream.expires_after(connect_limit);
    const auto connected =
        co_await stream.async_connect(results, asio::as_tuple(asio::use_awaitable));
    co_return std::get<0>(connected);
}

std::string said(std::string_view body) {
    if (auto doc = db::codec::json_document::parse(body)) {
        const auto message = doc->root().member("error").member("message").text();
        if (message)
            return std::string(*message);
    }
    return std::string(body.substr(0, 200));
}

std::string failure_without_server(agent_health code) {
    switch (code) {
    case agent_health::not_running: return "The agent's model is not running.";
    case agent_health::loading: return "The agent's model is still loading; ask again in a moment.";
    case agent_health::ready:
    case agent_health::failing: break;
    }
    return "The agent's model could not answer.";
}

/**
 * @brief What a running server says of the model it has loaded.
 * context_tokens is zero when it does not state its window.
 */
struct loaded {
    std::string name;
    std::uint32_t context_tokens = 0;
};

/**
 * @brief The model the server at @p s says it has loaded, from the first
 * model of its /v1/models answer: its id, which is the alias the server was
 * started with or else the model's path, without its directories, and the
 * context window of its meta. None when the server does not say, so the
 * caller keeps what is configured.
 */
asio::awaitable<std::optional<loaded>> loaded_model(const types::agent_settings& s) {
    beast::tcp_stream stream(co_await asio::this_coro::executor);
    if (co_await connect(stream, s))
        co_return std::nullopt;
    bhttp::request<bhttp::empty_body> request{bhttp::verb::get, "/v1/models", 11};
    request.set(bhttp::field::host, address(s));
    stream.expires_after(std::chrono::seconds(1));
    auto [wrote, written] =
        co_await bhttp::async_write(stream, request, asio::as_tuple(asio::use_awaitable));
    if (wrote)
        co_return std::nullopt;
    beast::flat_buffer buffer;
    bhttp::response<bhttp::string_body> response;
    auto [read, bytes] = co_await bhttp::async_read(
        stream, buffer, response, asio::as_tuple(asio::use_awaitable));
    if (read || response.result() != bhttp::status::ok)
        co_return std::nullopt;
    const auto doc = db::codec::json_document::parse(response.body());
    if (!doc)
        co_return std::nullopt;
    const auto model = doc->root().member("data").element(0);
    const auto id = model.member("id").text();
    if (!id || id->empty())
        co_return std::nullopt;
    const auto window = model.member("meta").member("n_ctx").integer().value_or(0);
    co_return loaded{file_name(*id), window > 0 && window <= std::numeric_limits<std::uint32_t>::max()
                                         ? static_cast<std::uint32_t>(window)
                                         : 0};
}

asio::awaitable<messages::agent_status_response> check(types::agent_settings s) {
    messages::agent_status_response out;
    out.model = file_name(s.model);
    out.server = address(s);
    out.start = start_command(s);
    out.context_tokens = s.context_tokens;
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
        if (auto model = co_await loaded_model(s)) {
            out.model = std::move(model->name);
            if (model->context_tokens != 0)
                out.context_tokens = model->context_tokens;
        }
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

std::string start_command(const types::agent_settings& s) {
    return "llama-server --model " + s.model + " --host " + s.host + " --port " +
           std::to_string(s.port) + " --ctx-size " + std::to_string(s.context_tokens) +
           " --jinja --no-ui";
}

messages::agent_status_response status(const types::agent_settings& s) {
    asio::io_context io;
    asio::cancellation_signal cancel;
    auto result = asio::co_spawn(
        io, check(s), asio::bind_cancellation_slot(cancel.slot(), asio::use_future));
    io.run_for(std::chrono::seconds(3));
    if (result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        return result.get();
    // Let the coroutine unwind and release its resolver state before the
    // io_context dies with it.
    cancel.emit(asio::cancellation_type::terminal);
    io.restart();
    io.run_for(std::chrono::seconds(1));
    if (result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            static_cast<void>(result.get());
        } catch (const std::exception&) {
        }
    }
    messages::agent_status_response out;
    out.model = file_name(s.model);
    out.server = address(s);
    out.start = start_command(s);
    out.context_tokens = s.context_tokens;
    out.health = agent_health::failing;
    out.detail = "llama-server at " + out.server + " did not answer within three seconds.";
    return out;
}

shared_status::shared_status(types::agent_settings server) : server_(std::move(server)) {}

messages::agent_status_response shared_status::get() {
    {
        const std::lock_guard lock(mutex_);
        if (asking_ && last_)
            return *last_;
        asking_ = true;
    }
    auto now = status(server_);
    const std::lock_guard lock(mutex_);
    asking_ = false;
    last_ = now;
    return now;
}

struct answer_stream::exchange {
    exchange(const asio::any_io_executor& on, types::agent_settings s, std::string chat,
             std::size_t passages_given, std::chrono::steady_clock::time_point asked_at,
             bool names, std::int64_t turn_number, std::shared_ptr<turn_sink> record_to,
             std::chrono::milliseconds snapshot_every, ops::agent_context_usage usage)
        : events(on, 64)
        , stream(on)
        , server(std::move(s))
        , body(std::move(chat))
        , passages(passages_given)
        , asked(asked_at)
        , names_server(names)
        , turn(turn_number)
        , sink(std::move(record_to))
        , last_partial(asked_at)
        , partial_every(snapshot_every)
        , context(usage) {}

    asio::awaitable<void> run();
    asio::awaitable<void> ask();
    void take_lines();
    void finish();
    void fail(agent_health code, std::string message);
    void settle(turn_end end);

    // Here, not in the stream that emits it: the exchange outlives that stream.
    asio::cancellation_signal leaving;
    asio::experimental::channel<void(beast::error_code, std::string)> events;
    beast::tcp_stream stream;
    beast::flat_buffer buffer;
    bhttp::response_parser<bhttp::string_body> parser;
    types::agent_settings server;
    std::string body;
    std::size_t passages;
    std::chrono::steady_clock::time_point asked;
    bool names_server;
    std::int64_t turn;
    std::shared_ptr<turn_sink> sink;
    std::chrono::steady_clock::time_point last_partial;
    std::chrono::milliseconds partial_every;
    ops::agent_context_usage context;
    std::atomic<bool> recorded{false};
    bool told_done = false;
    bool ended = false;
    std::string out;
    std::string answer;
    std::string thought;
    messages::agent_done_event done;
};

answer_stream::answer_stream(types::agent_settings server, ops::agent_retrieval found,
                             messages::agent_passages_event passages, std::string question,
                             std::vector<ops::agent_exchange> history,
                             std::chrono::steady_clock::time_point asked, answer_options options)
    : server_(std::move(server))
    , found_(std::move(found))
    , passages_(std::move(passages))
    , question_(std::move(question))
    , history_(std::move(history))
    , asked_(asked)
    , options_(std::move(options)) {}

answer_stream::~answer_stream() {
    if (!exchange_)
        return;
    exchange_->settle(turn_end::stopped);
    exchange_->leaving.emit(asio::cancellation_type::terminal);
}

void answer_stream::start(const asio::any_io_executor& on) {
    out_ += ops::agent_event(
        "passages", db::codec::wire_traits<messages::agent_passages_event>::write_json(passages_));
    exchange_ = std::make_shared<exchange>(
        on, server_,
        ops::agent_chat_body(ops::agent_prompt_for(question_, found_.passages, history_)),
        found_.passages.size(), asked_, options_.names_server, options_.turn, options_.sink,
        options_.partial_every, options_.context);
    asio::co_spawn(
        on, [x = exchange_] { return x->run(); },
        asio::bind_cancellation_slot(exchange_->leaving.slot(), asio::detached));
}

asio::awaitable<std::size_t> answer_stream::read(std::span<char> into) {
    if (!started_) {
        started_ = true;
        start(co_await asio::this_coro::executor);
    }
    while (out_.empty() && !ended_) {
        asio::steady_timer beat(co_await asio::this_coro::executor, options_.heartbeat);
        // Both results come back, so an event that arrives as the heartbeat fires is not lost.
        [[maybe_unused]] const auto group =
            co_await asio::experimental::make_parallel_group(
                exchange_->events.async_receive(asio::deferred), beat.async_wait(asio::deferred))
                .async_wait(asio::experimental::wait_for_one(), asio::use_awaitable);
        const auto closed = std::get<1>(group);
        const auto event = std::get<2>(group);
        if (!closed)
            out_ += event;
        else if (closed == asio::experimental::error::channel_closed)
            ended_ = true;
        else
            out_ += ": waiting\n\n";
    }
    if (ended_)
        exchange_.reset();
    const auto n = std::min(into.size(), out_.size());
    std::copy_n(out_.data(), n, into.data());
    out_.erase(0, n);
    co_return n;
}

asio::awaitable<void> answer_stream::exchange::run() {
    co_await ask();
    while (!ended) {
        if (told_done || parser.is_done()) {
            finish();
            break;
        }
        if (!out.empty())
            co_await events.async_send(beast::error_code{}, std::exchange(out, {}),
                                       asio::use_awaitable);
        stream.expires_after(silence_limit);
        auto [read, bytes] = co_await bhttp::async_read_some(
            stream, buffer, parser, asio::as_tuple(asio::use_awaitable));
        take_lines();
        if (read && !ended && !told_done && !parser.is_done())
            fail(agent_health::failing, "llama-server at " + address(server) +
                                            " stopped answering: " + read.message() + ".");
    }
    if (!out.empty())
        co_await events.async_send(beast::error_code{}, std::exchange(out, {}),
                                   asio::use_awaitable);
    events.close();
}

asio::awaitable<void> answer_stream::exchange::ask() {
    if (const auto failed = co_await connect(stream, server)) {
        fail(agent_health::not_running, "llama-server is not running at " + address(server) +
                                            ". Start it with: " + start_command(server));
        co_return;
    }
    bhttp::request<bhttp::string_body> request{bhttp::verb::post, "/v1/chat/completions", 11};
    request.set(bhttp::field::host, address(server));
    request.set(bhttp::field::content_type, "application/json");
    request.body() = std::move(body);
    request.prepare_payload();
    stream.expires_after(write_limit);
    auto [wrote, written] =
        co_await bhttp::async_write(stream, request, asio::as_tuple(asio::use_awaitable));
    if (wrote) {
        fail(agent_health::failing, "llama-server at " + address(server) +
                                        " did not take the question: " + wrote.message() + ".");
        co_return;
    }
    parser.body_limit(boost::none);
    stream.expires_after(silence_limit);
    auto [read, head_bytes] = co_await bhttp::async_read_header(
        stream, buffer, parser, asio::as_tuple(asio::use_awaitable));
    if (read) {
        fail(agent_health::failing, "llama-server at " + address(server) +
                                        " did not answer: " + read.message() + ".");
        co_return;
    }
    const auto result = parser.get().result();
    if (result == bhttp::status::ok) {
        take_lines();
        co_return;
    }
    std::string what = "an error longer than compass reads";
    // Beast holds a body with a Content-Length to the limit only as it
    // reads the header, which is read by now.
    if (parser.content_length().value_or(0) <= error_answer_limit) {
        parser.body_limit(error_answer_limit);
        stream.expires_after(write_limit);
        co_await bhttp::async_read(stream, buffer, parser, asio::as_tuple(asio::use_awaitable));
        what = said(parser.get().body());
    }
    if (result == bhttp::status::service_unavailable)
        fail(agent_health::loading, "llama-server at " + address(server) +
                                        " is still loading the model (" + what +
                                        "); ask again in a moment.");
    else
        fail(agent_health::failing, "llama-server at " + address(server) + " answered " +
                                        std::to_string(static_cast<unsigned>(result)) + ": " +
                                        what);
}

void answer_stream::exchange::take_lines() {
    auto& text = parser.get().body();
    std::size_t start = 0;
    for (auto end = text.find('\n', start); end != std::string::npos && !ended;
         start = end + 1, end = text.find('\n', start)) {
        std::string_view line(text.data() + start, end - start);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (!line.starts_with("data: "))
            continue;
        line.remove_prefix(6);
        if (line == "[DONE]") {
            told_done = true;
            continue;
        }
        auto doc = db::codec::json_document::parse(line);
        if (!doc)
            continue;
        const auto root = doc->root();
        if (root.has("error")) {
            fail(agent_health::failing, "llama-server at " + address(server) +
                                            " failed while answering: " + said(line));
            break;
        }
        const auto choice = root.member("choices").element(0);
        const auto delta = choice.member("delta");
        // llama-server names the reasoning delta reasoning_content under its
        // reasoning format; some builds name it reasoning.
        if (const auto reasoning = delta.member("reasoning_content").text();
            reasoning && !reasoning->empty()) {
            thought += *reasoning;
            messages::agent_thought_event e;
            e.text = std::string(*reasoning);
            out += ops::agent_event(
                "thought", db::codec::wire_traits<messages::agent_thought_event>::write_json(e));
        } else if (const auto legacy_reasoning = delta.member("reasoning").text();
                   legacy_reasoning && !legacy_reasoning->empty()) {
            thought += *legacy_reasoning;
            messages::agent_thought_event e;
            e.text = std::string(*legacy_reasoning);
            out += ops::agent_event(
                "thought", db::codec::wire_traits<messages::agent_thought_event>::write_json(e));
        } else if (const auto content = delta.member("content").text();
                   content && !content->empty()) {
            if (answer.empty())
                done.first_token_ms = static_cast<std::uint32_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - asked)
                        .count());
            answer += *content;
            messages::agent_token_event e;
            e.text = std::string(*content);
            out += ops::agent_event(
                "token", db::codec::wire_traits<messages::agent_token_event>::write_json(e));
        }
        if (const auto reason = choice.member("finish_reason").text())
            done.finish_reason = std::string(*reason);
        if (const auto timings = root.member("timings"); timings.exists()) {
            done.prompt_tokens =
                static_cast<std::uint32_t>(timings.member("prompt_n").integer().value_or(0));
            done.generated_tokens =
                static_cast<std::uint32_t>(timings.member("predicted_n").integer().value_or(0));
            done.tokens_per_second = timings.member("predicted_per_second").real().value_or(0);
        }
        // The usage chunk carries the whole prompt's length; timings.prompt_n
        // counts only the tokens this request evaluated after a cache reuse.
        if (const auto usage = root.member("usage"); usage.exists()) {
            if (const auto tokens = usage.member("prompt_tokens").integer())
                done.prompt_tokens = static_cast<std::uint32_t>(*tokens);
            if (const auto tokens = usage.member("completion_tokens").integer())
                done.generated_tokens = static_cast<std::uint32_t>(*tokens);
        }
    }
    text.erase(0, start);
    if (ended)
        return;
    if (sink && (!answer.empty() || !thought.empty())) {
        const auto now = std::chrono::steady_clock::now();
        if (now - last_partial >= partial_every) {
            last_partial = now;
            sink->record_partial(turn, answer, thought);
        }
    }
    if (text.size() > line_limit)
        fail(agent_health::failing, "llama-server at " + address(server) +
                                        " sent a line longer than compass reads.");
}

void answer_stream::exchange::settle(turn_end end) {
    if (!sink || recorded.exchange(true))
        return;
    turn_record r;
    r.turn = turn;
    r.answer = answer;
    r.thought = thought;
    r.end = end;
    if (end == turn_end::done)
        r.done = done;
    sink->record(std::move(r));
}

void answer_stream::exchange::finish() {
    const auto citations = ops::agent_cite(answer, passages);
    done.cited = citations.cited;
    done.dropped = citations.dropped;
    done.total_ms = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                              asked)
            .count());
    done.context_tokens = context.context_tokens;
    done.history_budget = context.history_budget;
    done.history_turns = context.history_turns;
    done.history_bytes = context.history_bytes;
    done.dropped_turns = context.dropped_turns;
    settle(turn_end::done);
    out += ops::agent_event(
        "done", db::codec::wire_traits<messages::agent_done_event>::write_json(done));
    ended = true;
}

void answer_stream::exchange::fail(agent_health code, std::string message) {
    messages::agent_failure_event e;
    e.code = code;
    e.message = names_server ? std::move(message) : failure_without_server(code);
    if (sink && !recorded.exchange(true)) {
        turn_record r;
        r.turn = turn;
        r.answer = answer;
        r.thought = thought;
        r.end = turn_end::failed;
        r.failure = e;
        sink->record(std::move(r));
    }
    out += ops::agent_event(
        "failure", db::codec::wire_traits<messages::agent_failure_event>::write_json(e));
    ended = true;
}

}
