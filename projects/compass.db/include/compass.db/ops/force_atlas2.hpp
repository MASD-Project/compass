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
#ifndef COMPASS_DB_OPS_FORCE_ATLAS2_HPP
#define COMPASS_DB_OPS_FORCE_ATLAS2_HPP

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "compass.db/types/layout.hpp"

namespace compass::db::ops {

/**
 * @brief ForceAtlas2 as graphology-layout-forceatlas2 0.10.1 iterates it,
 * with the settings the link graph's prototype fixed: the package's inferred
 * settings (strong gravity 0.05, scaling ratio 10, slow down 1 + ln(nodes),
 * Barnes-Hut at theta 0.5 above 2,000 nodes), outbound attraction
 * distribution and every link weighing 1.
 *
 * The same start and links give the same positions on every run: the
 * Barnes-Hut repulsion runs on several threads, each of which writes only
 * the nodes of its own slice.
 */
class force_atlas2 final {
public:
    /**
     * @param start a position per node.
     * @param links the links, each between two different nodes of @p start.
     */
    force_atlas2(std::span<const types::point> start,
        std::span<const types::link> links);

    /**
     * @brief Moves every node once.
     */
    void iterate();

    [[nodiscard]] std::vector<types::point> positions() const;

private:
    struct region;
    struct body;

    [[nodiscard]] std::vector<region> build_regions() const;
    void repulse_through_regions(const std::vector<region>& regions);
    void repulse_pairwise();
    void pull_to_centre();
    void attract();
    void move();

    std::vector<types::link> links_;
    std::vector<float> x_;
    std::vector<float> y_;
    std::vector<float> dx_;
    std::vector<float> dy_;
    std::vector<float> old_dx_;
    std::vector<float> old_dy_;
    std::vector<float> mass_;
    std::vector<float> convergence_;
    double slow_down_ = 1;
    bool barnes_hut_ = false;
};

/**
 * @brief Every setting a layout's positions depend on, as text: positions
 * computed under other settings are not this layout's.
 */
[[nodiscard]] std::string layout_settings();

/**
 * @brief The positions a layout of @p count nodes starts from when none is
 * stored: the prototype's mulberry32 sequence from seed 1, x then y for each
 * node in turn.
 */
[[nodiscard]] std::vector<types::point> seed_positions(std::size_t count);

/**
 * @brief The positions a layout starts from, given where the last one put
 * each node, if it held it: every node keeps its stored position, so the
 * picture a reader knows moves only as far as the change in the graph pushes
 * it. A node with none starts at the mean of its neighbours that have one,
 * or anywhere in the box around the stored positions when no neighbour has;
 * its :ID: decides the small offset or the place, so the same graph starts
 * the same way on every run. The box is at least 10 units a side for each
 * node's square root, so new nodes start apart even when one position, or
 * one line of them, is all that is stored. With no stored position at all,
 * the answer is seed_positions.
 *
 * @param stored a stored position per node, or none.
 * @param ids the :ID: of each node.
 */
[[nodiscard]] std::vector<types::point> start_positions(
    std::span<const std::optional<types::point>> stored,
    std::span<const std::string_view> ids,
    std::span<const types::link> links);

/**
 * @brief Iterates from @p start until the nodes come to rest or the cap: at
 * rest when, over three checks of ten iterations in a row, the mean node
 * moved less than 5e-5 of the layout's diagonal an iteration; capped at
 * 3,000 iterations.
 */
[[nodiscard]] types::settled_layout settle(
    std::span<const types::point> start, std::span<const types::link> links);

}

#endif
