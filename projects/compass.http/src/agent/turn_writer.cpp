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
#include "compass.http/agent/turn_writer.hpp"

#include <exception>
#include <utility>
#include "compass.http/app/service.hpp"
#include "compass.http/query/sessions.hpp"

namespace compass::http::agent {

turn_writer::turn_writer(app::connection_pool& pool,
                         std::function<void(std::string_view)> log)
    : pool_(pool)
    , log_(std::move(log))
    , worker_([this](std::stop_token stop) { run(stop); }) {}

turn_writer::~turn_writer() {
    worker_.request_stop();
    ready_.notify_all();
    if (worker_.joinable())
        worker_.join();
}

void turn_writer::push(queued_turn q) noexcept {
    {
        const std::lock_guard lock(mutex_);
        if (queue_.size() < max_queued) {
            queue_.push_back(std::move(q));
            // Both the writer and a flush wait here: notify_one could wake the
            // flush, which has nothing to do while the queue is not empty,
            // and leave the writer asleep.
            ready_.notify_all();
            return;
        }
        dropped_.fetch_add(1, std::memory_order_relaxed);
    }
    if (log_)
        log_("the agent's turn queue is full; a record was dropped");
}

void turn_writer::record(turn_record r) noexcept {
    queued_turn q;
    q.what = queued_turn::kind::terminal;
    q.record = std::move(r);
    push(std::move(q));
}

void turn_writer::record_partial(std::int64_t turn, std::string answer,
                                 std::string thought) noexcept {
    queued_turn q;
    q.what = queued_turn::kind::partial;
    q.turn = turn;
    q.answer = std::move(answer);
    q.thought = std::move(thought);
    push(std::move(q));
}

void turn_writer::flush() {
    std::unique_lock lock(mutex_);
    ready_.wait(lock, [this] { return queue_.empty() && !writing_; });
}

std::uint64_t turn_writer::dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
}

void turn_writer::run(std::stop_token stop) {
    for (;;) {
        queued_turn q;
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock, [this, &stop] {
                return !queue_.empty() || stop.stop_requested();
            });
            if (queue_.empty() && stop.stop_requested())
                return;
            q = std::move(queue_.front());
            queue_.pop_front();
            writing_ = true;
        }
        try {
            if (q.what == queued_turn::kind::terminal)
                pool_.write([&q](db::io::connection& c) {
                    query::finish_agent_turn(c, q.record);
                });
            else
                pool_.write([&q](db::io::connection& c) {
                    query::save_agent_partial(c, q.turn, q.answer, q.thought);
                });
        } catch (const std::exception& e) {
            if (log_)
                log_("agent turn " + std::to_string(q.record.turn == 0 ? q.turn : q.record.turn) +
                     " was not settled: " + e.what());
        }
        {
            const std::lock_guard lock(mutex_);
            writing_ = false;
            if (queue_.empty())
                ready_.notify_all();
        }
    }
}

}
