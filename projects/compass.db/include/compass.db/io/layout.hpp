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
#ifndef COMPASS_DB_IO_LAYOUT_HPP
#define COMPASS_DB_IO_LAYOUT_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include "compass.db/io/connection.hpp"

namespace compass::db::io {

/**
 * @brief What lay_out did.
 */
struct layout_result {
    enum class outcome {
        /// The graph is the one last laid out: nothing was written.
        unchanged,
        /// Laid out from the stored positions.
        warm,
        /// Laid out from seeded positions: none was stored.
        cold
    };

    outcome how = outcome::unchanged;
    std::size_t nodes = 0;
    std::size_t edges = 0;
    std::int32_t iterations = 0;
    bool settled = false;
};

/**
 * @brief Lays out the link graph of the environment named @p environment,
 * every document of it, and stores a position per node.
 *
 * One transaction, which holds the environment against a sync: it reads the
 * graph, and when its nodes and edges are those of the stored layout it
 * writes nothing. Otherwise it runs ForceAtlas2 from the stored positions,
 * or from seeded ones when there are none, replaces the environment's
 * positions and records the layout. A reader sees the old positions or the
 * new ones, never a mix.
 *
 * @throws query::unknown_environment when the environment does not exist.
 * @throws error when a statement fails.
 */
layout_result lay_out(connection& c, const std::string& environment);

}

#endif
