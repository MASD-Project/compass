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
#include <span>
#include <string>
#include <string_view>
#include <boost/asio/awaitable.hpp>
#include "compass.http/domain/awaitable_body_source.hpp"
#include "compass.http/messages/agent_protocol.hpp"
#include "compass.http/ops/agent.hpp"
#include "compass.http/types/settings.hpp"

namespace compass::http::agent {

/// The command that starts llama-server as @p s names it.
[[nodiscard]] std::string start_command(const types::agent_settings& s);

/**
 * @brief Whether llama-server answers at the address @p s names, asked on
 * its /health within two seconds, and how to start it.
 */
[[nodiscard]] messages::agent_status_response status(const types::agent_settings& s);

/**
 * @brief The agent's answer as server-sent events, produced as it is read:
 * the passages, then llama-server's answer a piece at a time as it streams
 * it, then the citations, or a failure when the server cannot answer. The
 * connection to llama-server lives as long as the stream, so a client that
 * goes away ends the model's work too.
 */
class answer_stream final : public domain::awaitable_body_source {
public:
    /**
     * @param asked when the question arrived, which the times count from.
     */
    answer_stream(types::agent_settings server, ops::agent_retrieval found,
                  std::string question, std::uint32_t retrieval_ms,
                  std::chrono::steady_clock::time_point asked);
    ~answer_stream() override;

    boost::asio::awaitable<std::size_t> read(std::span<char> into) override;

    /// The connection to llama-server and what it has sent, opaque here.
    struct exchange;

private:
    boost::asio::awaitable<void> advance();
    boost::asio::awaitable<void> ask();
    boost::asio::awaitable<void> answer_more();
    void take_lines();
    void finish();
    void fail(messages::agent_health code, std::string message);

    enum class phase { passages, asking, answering, ended };

    types::agent_settings server_;
    ops::agent_retrieval found_;
    std::string question_;
    std::uint32_t retrieval_ms_;
    std::chrono::steady_clock::time_point asked_;
    phase phase_ = phase::passages;
    std::string out_;
    std::unique_ptr<exchange> exchange_;
    std::string answer_;
    messages::agent_done_event done_;
};

}

#endif
