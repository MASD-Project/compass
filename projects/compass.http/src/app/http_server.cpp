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

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <format>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>
#include <variant>
#include <vector>
#include <boost/asio/as_tuple.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/thread_pool.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include "compass.http/net/binding.hpp"

namespace compass::http::app {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;
using namespace asio::experimental::awaitable_operators;

struct http_server::state {
    const net::router& router;
    admission admit;
    server_options options;
    // Before io, so the connections io destroys with it still count down.
    std::atomic<unsigned> open = 0;
    std::atomic<bool> stopping = false;
    std::optional<asio::thread_pool> workers;
    asio::io_context io;
    tcp::acceptor acceptor;
    asio::steady_timer grace;

    state(const net::router& r, admission a, const server_options& o)
        : router(r)
        , admit(std::move(a))
        , options(o)
        , io(static_cast<int>(std::max(1U, o.threads)))
        , acceptor(io)
        , grace(io) {}

    void log(const std::string& line) const {
        if (options.log)
            options.log(line);
    }
};

namespace {

/// The headers a request may carry once: the gateway's and Host.
constexpr std::array<std::string_view, 5> single_headers{
    "host", "compass-view", "compass-subject", "compass-actor", "compass-secret"};

std::optional<domain::http_method> method_of(http::verb v) {
    switch (v) {
    case http::verb::get: return domain::http_method::get;
    case http::verb::post: return domain::http_method::post;
    case http::verb::put: return domain::http_method::put;
    case http::verb::patch: return domain::http_method::patch;
    case http::verb::delete_: return domain::http_method::delete_;
    case http::verb::head: return domain::http_method::head;
    case http::verb::options: return domain::http_method::options;
    default: return std::nullopt;
    }
}

http::response<http::string_body> to_beast(const domain::http_response& r, unsigned version,
                                           bool keep_alive) {
    http::response<http::string_body> out{static_cast<http::status>(r.status), version};
    out.set(http::field::server, "compass serve");
    if (!r.body.empty() || r.status != domain::http_status::no_content)
        out.set(http::field::content_type, r.content_type);
    for (const auto& [name, value] : r.headers)
        out.set(name, value);
    out.body() = r.body;
    out.keep_alive(keep_alive);
    out.prepare_payload();
    return out;
}

domain::http_response refused(domain::http_status status, std::string_view code,
                              std::string_view message) {
    return domain::http_response::api_error(status, std::string(code), std::string(message));
}

/**
 * @brief The refusal of @p request's body when @p r reads a JSON body and
 * the body is not application/json, or nothing. Every such route meets it
 * here, whether it binds its body or reads it itself.
 */
std::optional<domain::http_response> unlike_its_body(const domain::route& r,
                                                     const domain::http_request& request) {
    if (!r.body_schema || r.body_schema->content_type != "application/json")
        return std::nullopt;
    try {
        net::require_json(request);
    } catch (const domain::refusal& e) {
        return refused(e.status(), e.code(), e.what());
    }
    return std::nullopt;
}

/// Counts a connection open for as long as it lives.
class open_connection final {
public:
    explicit open_connection(http_server::state& s) : s_(s) { ++s_.open; }
    ~open_connection() {
        if (--s_.open == 0 && s_.stopping)
            s_.io.stop();
    }
    open_connection(const open_connection&) = delete;
    open_connection& operator=(const open_connection&) = delete;

private:
    http_server::state& s_;
};

/**
 * @brief The route's answer, its handler run on the workers so a slow
 * statement holds no connection's thread.
 */
asio::awaitable<domain::http_response> handle(http_server::state& s, const domain::route& route,
                                              const domain::http_request& request) {
    try {
        // The handler is called on the workers too: a generated handler
        // answers as it is called, before its awaitable is awaited.
        co_return co_await asio::co_spawn(
            *s.workers,
            [&]() -> asio::awaitable<domain::http_response> {
                co_return co_await route.handler(request);
            },
            asio::use_awaitable);
    } catch (const std::exception& e) {
        s.log(std::format("compass serve: {} failed: {}", route.catalogue.tool, e.what()));
    }
    co_return refused(domain::http_status::internal_server_error, "internal",
                      "The service could not answer.");
}

asio::awaitable<void> closed_by_client(beast::tcp_stream& stream) {
    auto& socket = stream.socket();
    for (;;) {
        auto [failed] = co_await socket.async_wait(tcp::socket::wait_read,
                                                   asio::as_tuple(asio::use_awaitable));
        if (failed)
            co_return;
        // Readiness alone can be spurious; a peek that reads nothing is the close.
        char next = 0;
        beast::error_code ec;
        beast::error_code mode;
        socket.non_blocking(true, mode);
        const auto peeked =
            socket.receive(asio::buffer(&next, 1), tcp::socket::message_peek, ec);
        socket.non_blocking(false, mode);
        if (ec == asio::error::would_block || ec == asio::error::try_again)
            continue;
        if (ec || peeked == 0)
            co_return;
        break;
    }
    asio::steady_timer forever(co_await asio::this_coro::executor,
                               asio::steady_timer::time_point::max());
    co_await forever.async_wait(asio::as_tuple(asio::use_awaitable));
}

asio::awaitable<void> server_stopping(const http_server::state& s) {
    asio::steady_timer tick(co_await asio::this_coro::executor);
    while (!s.stopping) {
        tick.expires_after(std::chrono::milliseconds(200));
        auto [cancelled] = co_await tick.async_wait(asio::as_tuple(asio::use_awaitable));
        if (cancelled)
            co_return;
    }
}

/**
 * @brief Writes @p r's body as its source produces it: chunked, or to a
 * client of HTTP/1.0, which knows no chunks, as it comes, the connection's
 * close ending it. False when the stream ended early and the connection
 * must close.
 */
asio::awaitable<bool> write_streamed(http_server::state& s, beast::tcp_stream& stream,
                                     const domain::http_response& r, unsigned version,
                                     bool keep_alive, std::string_view tool) {
    http::response<http::buffer_body> head{static_cast<http::status>(r.status), version};
    head.set(http::field::server, "compass serve");
    head.set(http::field::content_type, r.content_type);
    for (const auto& [name, value] : r.headers)
        head.set(name, value);
    head.keep_alive(keep_alive);
    head.chunked(version >= 11);
    http::response_serializer<http::buffer_body> serializer{head};
    stream.expires_after(std::chrono::seconds(30));
    auto [wrote_head, head_bytes] = co_await http::async_write_header(
        stream, serializer, asio::as_tuple(asio::use_awaitable));
    if (wrote_head)
        co_return false;
    std::vector<char> piece(16384);
    for (;;) {
        std::size_t taken = 0;
        try {
            stream.expires_never();
            auto next = co_await (r.body_awaitable->read(std::span(piece)) ||
                                  closed_by_client(stream) || server_stopping(s));
            if (next.index() != 0)
                co_return false;
            taken = std::get<0>(next);
        } catch (const std::exception& e) {
            s.log(std::format("compass serve: {} stream failed: {}", tool, e.what()));
            co_return false;
        }
        auto& body = head.body();
        body.data = piece.data();
        body.size = taken;
        body.more = taken != 0;
        stream.expires_after(std::chrono::seconds(30));
        auto [wrote, written] =
            co_await http::async_write(stream, serializer, asio::as_tuple(asio::use_awaitable));
        // A buffer body that has given all it holds reports need_buffer, not a failure.
        if (wrote && wrote != http::error::need_buffer)
            co_return false;
        if (taken == 0)
            co_return true;
    }
}

/**
 * @brief Reads and drops what the client still sends, for a second at most,
 * so closing with a body unread does not reset the connection before the
 * client reads the answer.
 */
asio::awaitable<void> drain(beast::tcp_stream& stream) {
    stream.expires_after(std::chrono::seconds(1));
    std::array<char, 16384> scratch{};
    for (;;) {
        auto [ec, n] = co_await stream.async_read_some(asio::buffer(scratch),
                                                       asio::as_tuple(asio::use_awaitable));
        if (ec)
            co_return;
    }
}

asio::awaitable<void> session(http_server::state& s, tcp::socket socket) {
    const open_connection counted(s);
    beast::tcp_stream stream(std::move(socket));
    beast::flat_buffer buffer;
    beast::error_code no_peer;
    const auto remote = stream.socket().remote_endpoint(no_peer).address().to_string();
    bool body_read = true;
    for (;;) {
        http::request_parser<http::string_body> parser;
        // Beast checks Content-Length against the limit as it reads the
        // header, before the route that sets the limit is known.
        parser.body_limit(boost::none);
        stream.expires_after(std::chrono::seconds(30));
        auto [read_header, header_bytes] = co_await http::async_read_header(
            stream, buffer, parser, asio::as_tuple(asio::use_awaitable));
        if (read_header)
            break;
        const auto started = std::chrono::steady_clock::now();

        domain::http_request request;
        const auto& head = parser.get();
        request.target = std::string(head.target());
        request.http_version_major = static_cast<std::uint16_t>(head.version() / 10);
        request.http_version_minor = static_cast<std::uint16_t>(head.version() % 10);
        request.remote_address = remote;
        std::string repeated;
        for (const auto& field : head) {
            std::string name(field.name_string());
            std::ranges::transform(name, name.begin(),
                                   [](unsigned char c) { return std::tolower(c); });
            if (request.headers.contains(name) &&
                std::ranges::find(single_headers, name) != single_headers.end())
                repeated = name;
            request.headers[name] = std::string(field.value());
        }
        const auto method = method_of(head.method());
        if (method)
            request.method = *method;
        const auto path = request.target.substr(0, request.target.find('?'));
        body_read = parser.is_done();

        std::string tool = "-";
        domain::http_response response;
        std::optional<domain::route> route;
        if (!repeated.empty()) {
            response = refused(domain::http_status::bad_request, "invalid",
                               "The request carries " + repeated + " more than once.");
        } else if (auto refusal = s.admit(request)) {
            response = std::move(*refusal);
        } else if (!method || !(route = s.router.match(*method, path, request.path_params))) {
            response = refused(domain::http_status::not_found, "not_found",
                               "No route answers " + std::string(head.method_string()) + " " +
                                   path + ".");
        } else {
            const auto limit = route->max_body_size > 0 ? route->max_body_size
                                                        : s.options.max_body;
            const auto length = parser.content_length();
            if (length && *length > limit) {
                response = refused(domain::http_status::payload_too_large, "too_large",
                                   "The body is longer than this route reads.");
            } else {
                parser.body_limit(limit);
                auto [read_body, body_bytes] = co_await http::async_read(
                    stream, buffer, parser, asio::as_tuple(asio::use_awaitable));
                if (read_body == http::error::body_limit) {
                    response = refused(domain::http_status::payload_too_large, "too_large",
                                       "The body is longer than this route reads.");
                } else if (read_body) {
                    break;
                } else {
                    body_read = true;
                    tool = route->catalogue.tool;
                    request.body = std::move(parser.get().body());
                    request.body_bytes = request.body.size();
                    for (auto& [name, value] : net::query_parameters(request.target))
                        request.query_params.try_emplace(name, value);
                    if (auto unsupported = unlike_its_body(*route, request))
                        response = std::move(*unsupported);
                    else
                        response = co_await handle(s, *route, request);
                }
            }
        }

        const bool unframed = response.body_awaitable && head.version() < 11;
        const bool keep_alive = head.keep_alive() && body_read && !s.stopping && !unframed;
        beast::error_code wrote;
        if (response.body_awaitable) {
            if (!co_await write_streamed(s, stream, response, head.version(), keep_alive, tool))
                wrote = asio::error::broken_pipe;
        } else {
            const auto out = to_beast(response, head.version(), keep_alive);
            auto [failed, written] =
                co_await http::async_write(stream, out, asio::as_tuple(asio::use_awaitable));
            wrote = failed;
        }
        const auto status = static_cast<unsigned>(response.status);
        if (s.options.log_requests || status >= 500)
            s.log(std::format(
                "compass serve: {} {} {} {} {} ms", std::string_view(head.method_string()),
                request.target, status, tool,
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - started)
                    .count()));
        if (wrote || !keep_alive)
            break;
    }
    beast::error_code ignored;
    stream.socket().shutdown(tcp::socket::shutdown_send, ignored);
    if (!body_read)
        co_await drain(stream);
}

asio::awaitable<void> listen(http_server::state& s) {
    asio::steady_timer pause(s.io);
    bool failing = false;
    for (;;) {
        // A session's read, its watch for the client's close and its timers
        // cancel each other, so they share a strand: io runs on several threads.
        const asio::any_io_executor strand = asio::make_strand(s.io);
        // Not as_tuple: gcc 16 at -O3 reports the tuple holding the accepted
        // socket as maybe used uninitialized when the coroutine frame
        // destroys it.
        beast::error_code ec;
        auto socket = co_await s.acceptor.async_accept(
            strand, asio::redirect_error(asio::use_awaitable, ec));
        if (s.stopping || ec == asio::error::operation_aborted)
            co_return;
        if (ec) {
            // A failure such as EMFILE lasts until a connection closes;
            // accepting again at once would spin.
            if (!failing)
                s.log("compass serve: cannot accept a connection: " + ec.message());
            failing = true;
            pause.expires_after(std::chrono::milliseconds(100));
            co_await pause.async_wait(asio::as_tuple(asio::use_awaitable));
            continue;
        }
        failing = false;
        if (s.open >= s.options.max_connections) {
            beast::error_code ignored;
            socket.close(ignored);
            continue;
        }
        asio::co_spawn(strand, session(s, std::move(socket)), asio::detached);
    }
}

}

http_server::http_server(const net::router& r, admission admit, const server_options& o)
    : state_(std::make_unique<state>(r, std::move(admit), o)) {
    beast::error_code ec;
    const auto address = asio::ip::make_address(o.address, ec);
    if (ec)
        throw std::runtime_error("compass serve: " + o.address + " is not an address");
    const tcp::endpoint endpoint(address, o.port);
    state_->acceptor.open(endpoint.protocol(), ec);
    if (!ec)
        state_->acceptor.set_option(asio::socket_base::reuse_address(true), ec);
    if (!ec)
        state_->acceptor.bind(endpoint, ec);
    if (!ec)
        state_->acceptor.listen(asio::socket_base::max_listen_connections, ec);
    if (ec)
        throw std::runtime_error("compass serve: cannot listen on " + o.address + ":" +
                                 std::to_string(o.port) + ": " + ec.message());
}

http_server::~http_server() = default;

std::uint16_t http_server::port() const {
    return state_->acceptor.local_endpoint().port();
}

void http_server::run() {
    state_->workers.emplace(std::max(1U, state_->options.workers));
    asio::co_spawn(state_->io, listen(*state_), asio::detached);
    std::vector<std::thread> threads;
    for (unsigned i = 1; i < std::max(1U, state_->options.threads); ++i)
        threads.emplace_back([this] { state_->io.run(); });
    state_->io.run();
    for (auto& t : threads)
        t.join();
    // A handler still running refers to its session, which io keeps until
    // the server is destroyed.
    state_->workers->join();
}

void http_server::stop() {
    asio::post(state_->io, [this] {
        beast::error_code ignored;
        state_->stopping = true;
        state_->acceptor.close(ignored);
        if (state_->open == 0) {
            state_->io.stop();
            return;
        }
        state_->grace.expires_after(std::chrono::seconds(5));
        state_->grace.async_wait([this](const beast::error_code&) { state_->io.stop(); });
    });
}

}
