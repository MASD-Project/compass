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
#ifndef COMPASS_HTTP_AGENT_TURN_WRITER_HPP
#define COMPASS_HTTP_AGENT_TURN_WRITER_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include "compass.http/agent/turn.hpp"

namespace compass::http::app {
class connection_pool;
}

namespace compass::http::agent {

/**
 * @brief One write waiting for the writer: a partial snapshot, or the
 * terminal record of a turn.
 */
struct queued_turn {
    enum class kind { partial, terminal } what = kind::terminal;
    turn_record record;
    std::int64_t turn = 0;
    std::string answer;
    std::string thought;
};

/**
 * @brief The one thread that settles turns in the database.
 *
 * The stream hands it records from the connection's io thread, where a
 * database write would stall every connection the service holds; the writer
 * drains them through the pool in short transactions of its own. Its queue
 * is bounded: a burst beyond it drops records, counted and logged, rather
 * than grow without bound. On destruction it drains what it holds and joins,
 * so a clean shutdown settles every answer the server closed. Logs name
 * turns, never question or answer text.
 */
class turn_writer final : public turn_sink {
public:
    explicit turn_writer(app::connection_pool& pool,
                         std::function<void(std::string_view)> log = {});
    ~turn_writer() override;
    turn_writer(const turn_writer&) = delete;
    turn_writer& operator=(const turn_writer&) = delete;

    void record(turn_record r) noexcept override;
    void record_partial(std::int64_t turn, std::string answer,
                        std::string thought) noexcept override;

    /// Waits until nothing is queued or being written; a test seam.
    void flush();

    /// How many records the bounded queue refused.
    [[nodiscard]] std::uint64_t dropped() const noexcept;

private:
    static constexpr std::size_t max_queued = 64;

    void run(std::stop_token stop);
    void push(queued_turn q) noexcept;

    app::connection_pool& pool_;
    std::function<void(std::string_view)> log_;
    std::mutex mutex_;
    std::condition_variable_any ready_;
    std::deque<queued_turn> queue_;
    bool writing_ = false;
    std::jthread worker_;
    std::atomic<std::uint64_t> dropped_{0};
};

}

#endif
