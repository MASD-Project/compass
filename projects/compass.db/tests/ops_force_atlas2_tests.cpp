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
#include "compass.db/ops/force_atlas2.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace compass::db;
using Catch::Matchers::WithinAbs;
using types::link;
using types::point;

namespace {

// The expected positions in this file are what graphology-layout-forceatlas2
// 0.10.1's iterate.js gives from the same seeds, links and settings, read
// from a run of it under Node. The port agrees with it to the last bit on
// the machine that ran both; the tolerance leaves room for another libm's
// logarithm.
constexpr double tolerance = 1e-3;

void check_at(const std::vector<point>& got, std::size_t node, double x,
    double y) {
    INFO("node " << node);
    CHECK_THAT(got[node].x, WithinAbs(x, tolerance));
    CHECK_THAT(got[node].y, WithinAbs(y, tolerance));
}

const std::vector<link> seven_nodes{{0, 1}, {1, 2}, {2, 0}, {3, 0}, {4, 3},
    {1, 5}};

std::vector<link> ring_with_chords(std::uint32_t count) {
    std::vector<link> links;
    for (std::uint32_t n = 0; n < count; ++n)
        links.push_back({n, (n + 1) % count});
    for (std::uint32_t n = 0; n < count / 2; n += 5)
        links.push_back({n, n + count / 2});
    return links;
}

}

TEST_CASE("the seeds are the prototype's mulberry32 sequence",
    "[ops][layout]") {
    const auto seeds = ops::seed_positions(2);
    check_at(seeds, 0, 0.6270739436149597, 0.002735721180215478);
    check_at(seeds, 1, 0.5274470448493958, 0.981050968170166);
}

TEST_CASE("thirty iterations put a small graph where graphology puts it",
    "[ops][layout]") {
    ops::force_atlas2 layout(ops::seed_positions(7), seven_nodes);
    for (int k = 0; k < 30; ++k)
        layout.iterate();
    const auto got = layout.positions();
    check_at(got, 0, 6.722449779510498, -4.071139812469482);
    check_at(got, 1, 15.025799751281738, 3.5896708965301514);
    check_at(got, 2, 20.747337341308594, -7.5600714683532715);
    check_at(got, 3, -10.743881225585938, 6.591579914093018);
    check_at(got, 4, -17.856748580932617, 11.720063209533691);
    check_at(got, 5, -2.1203582286834717, -4.709141254425049);
    check_at(got, 6, -42.97105026245117, -15.136839866638184);
}

TEST_CASE("above 2,000 nodes Barnes-Hut puts them where graphology's does",
    "[ops][layout]") {
    const std::uint32_t count = 2500;
    ops::force_atlas2 layout(ops::seed_positions(count),
        ring_with_chords(count));
    for (int k = 0; k < 5; ++k)
        layout.iterate();
    const auto got = layout.positions();
    check_at(got, 0, 39.794456481933594, -374.31292724609375);
    check_at(got, 1249, 69.70938110351562, -171.84088134765625);
    check_at(got, 2499, -44.154937744140625, -520.9154663085938);
}

TEST_CASE("a layout stops when its nodes come to rest, as the prototype's",
    "[ops][layout]") {
    const auto r = ops::settle(ops::seed_positions(7), seven_nodes);
    CHECK(r.iterations == 290);
    CHECK(r.settled);
    REQUIRE(r.positions.size() == 7);
    check_at(r.positions, 0, 0.5517317056655884, 3.414202928543091);
    check_at(r.positions, 1, 18.09669303894043, -6.564298629760742);
}

TEST_CASE("a graph of no nodes is laid out at once", "[ops][layout]") {
    const auto r = ops::settle({}, {});
    CHECK(r.iterations == 0);
    CHECK(r.positions.empty());
}

TEST_CASE("a layout starts from seeds when no position is stored",
    "[ops][layout]") {
    const std::vector<std::optional<point>> stored(3);
    const std::vector<std::string_view> ids{"a", "b", "c"};
    CHECK(ops::start_positions(stored, ids, {}) == ops::seed_positions(3));
}

TEST_CASE("a layout starts each node it held where it was, and a new one "
    "beside its neighbours", "[ops][layout]") {
    const std::vector<std::optional<point>> stored{
        point{0, 0}, point{100, 0}, std::nullopt, point{0, 100},
        std::nullopt};
    const std::vector<std::string_view> ids{"a", "b", "new", "c", "alone"};
    const std::vector<link> links{{2, 0}, {1, 2}, {0, 3}};
    const auto start = ops::start_positions(stored, ids, links);
    REQUIRE(start.size() == 5);
    CHECK(start[0] == point{0, 0});
    CHECK(start[1] == point{100, 0});
    CHECK(start[3] == point{0, 100});

    // Within the offset, a hundredth of the stored layout's diagonal, of
    // the mean of the nodes 0 and 1.
    const double offset = 0.01 * std::hypot(100.0, 100.0);
    CHECK_THAT(start[2].x, WithinAbs(50, offset));
    CHECK_THAT(start[2].y, WithinAbs(0, offset));
    CHECK(start[2] != point{50, 0});

    CHECK(start[4].x >= 0);
    CHECK(start[4].x <= 100);
    CHECK(start[4].y >= 0);
    CHECK(start[4].y <= 100);
    CHECK(ops::start_positions(stored, ids, links) == start);
}
