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
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.db/types/layout.hpp"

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
        cold,
        /// The graph changed while its layout was computed: nothing was
        /// written, and the next sync lays the new graph out.
        moved
    };

    outcome how = outcome::unchanged;
    std::size_t nodes = 0;
    std::size_t edges = 0;
    std::int32_t iterations = 0;
    bool settled = false;
};

/**
 * @brief A layout computed and not yet stored: the graph it is of, by its
 * fingerprint, and a position for each of its nodes' :ID:s. With
 * result.how unchanged there is nothing to store.
 */
struct planned_layout {
    layout_result result;
    std::string fingerprint;
    std::vector<std::string> ids;
    std::vector<types::point> positions;
};

/**
 * @brief Reads the link graph of the environment named @p environment,
 * every document of it, and, unless its nodes, edges and the layout's
 * settings are those of the stored layout, runs ForceAtlas2 from the stored
 * positions, or from seeded ones when there are none.
 *
 * It reads in one snapshot, which ends before the layout runs: the seconds
 * a large graph takes hold no lock and no transaction, so a sync of the
 * environment goes ahead meanwhile.
 *
 * @throws query::unknown_environment when the environment does not exist.
 * @throws error when a statement fails.
 */
[[nodiscard]] planned_layout plan_layout(connection& c,
    const std::string& environment);

/**
 * @brief Stores @p plan as the layout of the environment named
 * @p environment, unless the graph is no longer the one it was computed
 * for; the answer then says moved.
 *
 * One transaction, which holds the environment against a sync while it
 * reads the graph again and replaces the positions. A reader sees the old
 * positions or the new ones, never a mix.
 *
 * @throws query::unknown_environment when the environment does not exist.
 * @throws error when a statement fails.
 */
layout_result store_layout(connection& c, const std::string& environment,
    const planned_layout& plan);

/**
 * @brief Lays out the link graph of the environment named @p environment
 * and stores a position per node: plan_layout, then store_layout.
 *
 * @throws query::unknown_environment when the environment does not exist.
 * @throws error when a statement fails.
 */
layout_result lay_out(connection& c, const std::string& environment);

}

#endif
