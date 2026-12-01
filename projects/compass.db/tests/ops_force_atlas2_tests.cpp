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

#include <bit>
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

// The expected positions and digests in this file are what
// graphology-layout-forceatlas2 0.10.1's iterate.js gives from the same
// seeds, links and settings: the output of the story's
// evidence/draw_the_link_graph_layout_reference.mjs. With glibc on x86-64
// the port agrees with it to the last bit, which the digests pin there; the
// tolerance leaves room for another libm's logarithm.
constexpr double tolerance = 1e-3;

// FNV-1a 64 over each node's x then y, as little-endian float32 bits.
std::uint64_t digest(const std::vector<point>& positions) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto& p : positions)
        for (const float v : {p.x, p.y}) {
            const auto bits = std::bit_cast<std::uint32_t>(v);
            for (int shift = 0; shift < 32; shift += 8)
                hash = (hash ^ ((bits >> shift) & 0xffu)) * 1099511628211ull;
        }
    return hash;
}

#if defined(__GLIBC__) && defined(__x86_64__)
constexpr bool reference_libm = true;
#else
constexpr bool reference_libm = false;
#endif

void check_bits(const std::vector<point>& got, std::uint64_t expected) {
    if (reference_libm)
        CHECK(digest(got) == expected);
}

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
    check_bits(got, 0xebf23a250afc9ef0ull);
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
    check_bits(got, 0x29d9ceb576e9a2d8ull);

    for (int k = 5; k < 50; ++k)
        layout.iterate();
    check_bits(layout.positions(), 0x3a6453c57cfc0115ull);
}

TEST_CASE("a layout stops when its nodes come to rest, as the prototype's",
    "[ops][layout]") {
    const auto r = ops::settle(ops::seed_positions(7), seven_nodes);
    CHECK(r.settled);
    REQUIRE(r.positions.size() == 7);
    if (reference_libm) {
        CHECK(r.iterations == 290);
        CHECK(digest(r.positions) == 0x45ab4696127cc933ull);
        return;
    }
    // Another libm's logarithm can move the check the layout comes to rest
    // at, and with it the last few thousandths of the diagonal.
    CHECK(r.iterations % 10 == 0);
    CHECK(r.iterations >= 200);
    CHECK(r.iterations <= 400);
    CHECK_THAT(r.positions[0].x, WithinAbs(0.5517317056655884, 0.5));
    CHECK_THAT(r.positions[0].y, WithinAbs(3.414202928543091, 0.5));
    CHECK_THAT(r.positions[1].x, WithinAbs(18.09669303894043, 0.5));
    CHECK_THAT(r.positions[1].y, WithinAbs(-6.564298629760742, 0.5));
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

TEST_CASE("new nodes start apart, and come to rest apart, when one position "
    "is all that is stored", "[ops][layout]") {
    const std::vector<std::optional<point>> stored{point{3, 4}, std::nullopt,
        std::nullopt, std::nullopt, std::nullopt};
    const std::vector<std::string_view> ids{"held", "n1", "n2", "n3", "n4"};
    const auto apart = [](const std::vector<point>& at) {
        for (std::size_t a = 0; a < at.size(); ++a)
            for (std::size_t b = 0; b < a; ++b)
                if (std::hypot(at[a].x - at[b].x, at[a].y - at[b].y) < 0.01)
                    return false;
        return true;
    };

    const auto start = ops::start_positions(stored, ids, {});
    CHECK(start[0] == point{3, 4});
    CHECK(apart(start));
    const double half = 10 * std::sqrt(5.0) / 2;
    for (std::size_t n = 1; n < start.size(); ++n) {
        INFO("node " << n);
        CHECK(std::abs(start[n].x - 3) <= half);
        CHECK(std::abs(start[n].y - 4) <= half);
    }
    CHECK(ops::start_positions(stored, ids, {}) == start);

    const auto r = ops::settle(start, {});
    CHECK(r.settled);
    CHECK(apart(r.positions));
}

TEST_CASE("new nodes start apart when the stored positions are one line",
    "[ops][layout]") {
    const std::vector<std::optional<point>> stored{point{0, 0},
        point{0, 500}, std::nullopt, std::nullopt};
    const std::vector<std::string_view> ids{"a", "b", "n1", "n2"};
    const auto start = ops::start_positions(stored, ids, {});
    CHECK(start[2].x != start[3].x);
    CHECK(start[2].y != start[3].y);
    CHECK(start[2].y >= 0);
    CHECK(start[2].y <= 500);
}
