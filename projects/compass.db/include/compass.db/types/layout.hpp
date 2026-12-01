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
#ifndef COMPASS_DB_TYPES_LAYOUT_HPP
#define COMPASS_DB_TYPES_LAYOUT_HPP

#include <cstdint>
#include <vector>

namespace compass::db::types {

/**
 * @brief Where the layout puts a node. Single precision, as the layout
 * computes in it.
 */
struct point final {
    float x = 0;
    float y = 0;

    friend bool operator==(const point&, const point&) = default;
};

/**
 * @brief A directed link of the laid-out graph: indices into its nodes.
 */
struct link final {
    std::uint32_t source = 0;
    std::uint32_t target = 0;

    friend auto operator<=>(const link&, const link&) = default;
};

/**
 * @brief A layout run's answer: a position per node, the iterations it took
 * and whether it stopped because the nodes came to rest, not at the cap.
 */
struct settled_layout final {
    std::vector<point> positions;
    std::int32_t iterations = 0;
    bool settled = false;
};

}

#endif
