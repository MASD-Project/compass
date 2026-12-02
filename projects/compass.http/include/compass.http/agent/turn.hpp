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
#ifndef COMPASS_HTTP_AGENT_TURN_HPP
#define COMPASS_HTTP_AGENT_TURN_HPP

#include <cstdint>
#include <optional>
#include <string>
#include "compass.http/messages/agent_protocol.hpp"

namespace compass::http::agent {

/**
 * @brief How a streamed answer ended: the model finished it, the model's
 * server failed, or the client left before either.
 */
enum class turn_end { done, failed, stopped };

/**
 * @brief The terminal record of one exchange: its turn, the answer and the
 * model's reasoning as they ended, how it ended, and the event the stream
 * sent with it.
 */
struct turn_record {
    std::int64_t turn = 0;
    std::string answer;
    std::string thought;
    turn_end end = turn_end::stopped;
    std::optional<messages::agent_done_event> done;
    std::optional<messages::agent_failure_event> failure;
};

/**
 * @brief The stream's persistence seam. Neither call may block the io
 * thread: an implementation enqueues, and another thread writes.
 */
class turn_sink {
public:
    virtual ~turn_sink() = default;
    virtual void record(turn_record r) noexcept = 0;
    virtual void record_partial(std::int64_t turn, std::string answer,
                                std::string thought) noexcept = 0;
};

}

#endif
