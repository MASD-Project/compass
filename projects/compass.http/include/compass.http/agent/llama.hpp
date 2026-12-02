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
#ifndef COMPASS_HTTP_AGENT_LLAMA_HPP
#define COMPASS_HTTP_AGENT_LLAMA_HPP

#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <boost/asio/any_io_executor.hpp>
#include <boost/asio/awaitable.hpp>
#include "compass.http/agent/turn.hpp"
#include "compass.http/domain/awaitable_body_source.hpp"
#include "compass.http/messages/agent_protocol.hpp"
#include "compass.http/ops/agent.hpp"
#include "compass.http/types/settings.hpp"

namespace compass::http::agent {

/// The command that starts llama-server as @p s names it.
[[nodiscard]] std::string start_command(const types::agent_settings& s);

/**
 * @brief Whether llama-server answers at the address @p s names, asked on
 * its /health, and how to start it. The caller waits for the answer, three
 * seconds at most, after which the server counts as failing.
 */
[[nodiscard]] messages::agent_status_response status(const types::agent_settings& s);

/**
 * @brief The status of one llama-server, asked by one caller at a time: a
 * server that does not answer holds whoever asks for three seconds, and a
 * panel polls. A caller that arrives while another asks takes the last
 * answer instead of waiting; no answer is kept beyond that, so a server
 * that stops is seen at the next question.
 */
class shared_status final {
public:
    explicit shared_status(types::agent_settings server);

    [[nodiscard]] messages::agent_status_response get();

private:
    types::agent_settings server_;
    std::mutex mutex_;
    std::optional<messages::agent_status_response> last_;
    bool asking_ = false;
};

/// A place among the streams the service answers at once, given back when let go.
using stream_slot = std::shared_ptr<void>;

struct answer_options {
    /**
     * Whether a failure names llama-server's address and the command that
     * starts it, which is for whoever runs the service.
     */
    bool names_server = true;
    /// How long the stream stays silent before a comment keeps it open.
    std::chrono::milliseconds heartbeat = std::chrono::seconds(15);
    /// How often a growing answer is snapshotted while it streams.
    std::chrono::milliseconds partial_every = std::chrono::seconds(2);
    /// Held for as long as the stream lives.
    stream_slot slot;
    /// The turn this stream settles; 0 on the stateless ask.
    std::int64_t turn = 0;
    /// Where the stream records the turn; null on the stateless ask.
    std::shared_ptr<turn_sink> sink;
    /// What the answer's prompt holds, for the done event's context indicator.
    ops::agent_context_usage context;
};

/**
 * @brief The agent's answer as server-sent events, produced as it is read:
 * the passages, then llama-server's reasoning and answer a piece at a time
 * as it streams them, then the citations and context usage, or a failure
 * when the server cannot answer. While the model is silent, a comment line
 * every heartbeat keeps a proxy from closing the stream. The connection to
 * llama-server lives as long as the stream, so a client that goes away ends
 * the model's work too.
 */
class answer_stream final : public domain::awaitable_body_source {
public:
    /**
     * @param passages the metadata event sent as the stream's first frame
     * and, on a session ask, stored with the turn: one object, so a restore
     * cannot drift from the stream.
     * @param history the session's settled exchanges, oldest first.
     * @param asked when the question arrived, which the times count from.
     */
    answer_stream(types::agent_settings server, ops::agent_retrieval found,
                  messages::agent_passages_event passages, std::string question,
                  std::vector<ops::agent_exchange> history,
                  std::chrono::steady_clock::time_point asked,
                  answer_options options = {});
    ~answer_stream() override;

    boost::asio::awaitable<std::size_t> read(std::span<char> into) override;

    /**
     * The exchange with llama-server, which runs beside the reads and hands
     * them each event: a read that gives up on a heartbeat or a client's
     * close then never cuts short a read of llama-server's connection.
     */
    struct exchange;

private:
    void start(const boost::asio::any_io_executor& on);

    types::agent_settings server_;
    ops::agent_retrieval found_;
    messages::agent_passages_event passages_;
    std::string question_;
    std::vector<ops::agent_exchange> history_;
    std::chrono::steady_clock::time_point asked_;
    answer_options options_;
    bool started_ = false;
    bool ended_ = false;
    std::string out_;
    std::shared_ptr<exchange> exchange_;
};

}

#endif
