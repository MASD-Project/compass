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
#include "compass.db/io/layout.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "compass.db/ops/force_atlas2.hpp"
#include "compass.db/query/graph.hpp"
#include "graph_corpus.hpp"

namespace {

using namespace compass::db;
using io::layout_result;

const types::view_filter everything{"true"};

std::vector<types::corpus_document> triangle(tests::graph_pages& pages) {
    return {
        pages.add("A", "task", {"B"}),
        pages.add("B", "task", {"C"}),
        pages.add("C", "task", {"A"}),
        pages.add("D", "task", {}),
    };
}

types::graph_response graph_of(io::connection& c) {
    return *query::graph(c, everything, {.environment = "main"});
}

std::string stored(io::connection& c) {
    return std::string(c.exec(R"sql(
SELECT coalesce((SELECT string_agg(p.xmin::text || ' ' || p.org_id || ' ' ||
                     p.x || ' ' || p.y, ';' ORDER BY p.org_id)
                 FROM corpus.position p), '') || '|' ||
       coalesce((SELECT string_agg(l.xmin::text || ' ' || l.laid_out_at, ';')
                 FROM corpus.layout l), '')
)sql").value(0, 0));
}

std::vector<types::point> positions(const types::graph_response& g) {
    std::vector<types::point> out;
    for (const auto& n : g.nodes) {
        REQUIRE(n.x);
        REQUIRE(n.y);
        out.push_back({static_cast<float>(*n.x), static_cast<float>(*n.y)});
    }
    return out;
}

std::vector<types::link> links(const types::graph_response& g) {
    std::vector<types::link> out;
    for (const auto& e : g.edges)
        out.push_back({static_cast<std::uint32_t>(e.source),
            static_cast<std::uint32_t>(e.target)});
    return out;
}

}

TEST_CASE("the first layout of an environment starts from the seeds and "
    "gives every node a position", "[io][layout]") {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));

    const auto r = io::lay_out(c, "main");
    CHECK(r.how == layout_result::outcome::cold);
    CHECK(r.nodes == 4);
    CHECK(r.edges == 3);
    CHECK(r.settled);

    const auto g = graph_of(c);
    const auto expected = ops::settle(ops::seed_positions(4), links(g));
    CHECK(positions(g) == expected.positions);
    REQUIRE(g.layout);
    CHECK(g.layout->iterations == expected.iterations);
    CHECK(g.layout->iterations == r.iterations);
    CHECK(g.layout->settled);
    CHECK(g.layout->laid_out_at.size() == 20);
}

TEST_CASE("a layout of the graph last laid out writes nothing",
    "[io][layout]") {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));
    const auto first = io::lay_out(c, "main");
    const auto before = stored(c);
    REQUIRE(before.size() > 1);

    auto moved = triangle(pages);
    moved.insert(moved.begin(), pages.add(std::nullopt, "task", {"A"}));
    tests::place(c, "main", moved);
    const auto again = io::lay_out(c, "main");
    CHECK(again.how == layout_result::outcome::unchanged);
    CHECK(again.iterations == first.iterations);
    CHECK(again.settled == first.settled);
    CHECK(stored(c) == before);
}

TEST_CASE("a layout of a changed graph starts each node it held where it "
    "was", "[io][layout]") {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));
    io::lay_out(c, "main");
    const auto before = graph_of(c);

    tests::place(c, "main", {
        pages.add("A", "task", {"B"}),
        pages.add("B", "task", {"C"}),
        pages.add("C", "task", {"A"}),
        pages.add("E", "task", {"A"}),
    });
    const auto r = io::lay_out(c, "main");
    CHECK(r.how == layout_result::outcome::warm);
    const auto after = graph_of(c);
    REQUIRE(after.nodes.size() == 4);
    CHECK(after.nodes[3].id == "E");

    const auto was = positions(before);
    const std::vector<std::optional<types::point>> held{was[0], was[1],
        was[2], std::nullopt};
    const std::vector<std::string_view> ids{"A", "B", "C", "E"};
    const auto warm = ops::settle(
        ops::start_positions(held, ids, links(after)), links(after));
    CHECK(positions(after) == warm.positions);
    CHECK(positions(after) !=
        ops::settle(ops::seed_positions(4), links(after)).positions);
    CHECK(c.exec("SELECT 1 FROM corpus.position WHERE org_id = 'D'").rows()
        == 0);
}

TEST_CASE("a layout computed for a graph that then changed is not stored",
    "[io][layout]") {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));
    io::lay_out(c, "main");
    const auto before = stored(c);

    tests::place(c, "main", {
        pages.add("A", "task", {"B"}),
        pages.add("B", "task", {}),
    });
    const auto plan = io::plan_layout(c, "main");
    CHECK(plan.result.how == layout_result::outcome::warm);
    REQUIRE(plan.positions.size() == 2);

    tests::place(c, "main", {
        pages.add("A", "task", {"B"}),
        pages.add("B", "task", {"A"}),
    });
    CHECK(io::store_layout(c, "main", plan).how ==
        layout_result::outcome::moved);
    CHECK(stored(c) == before);

    CHECK(io::lay_out(c, "main").how == layout_result::outcome::warm);
    CHECK(stored(c) != before);
    CHECK(io::lay_out(c, "main").how == layout_result::outcome::unchanged);
}

TEST_CASE("a layout is computed without the environment's lock, and stored "
    "with it", "[io][layout]") {
    const auto database = tests::fresh_database();
    io::connection c(database);
    io::init(c, "english");
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));

    io::connection holder(database);
    io::transaction held(holder);
    holder.exec("SELECT 1 FROM corpus.environment WHERE name = 'main' "
        "FOR UPDATE");
    c.exec("SET lock_timeout = '200ms'");

    const auto plan = io::plan_layout(c, "main");
    CHECK(plan.result.how == layout_result::outcome::cold);
    CHECK(plan.positions.size() == 4);
    CHECK_THROWS_AS(io::store_layout(c, "main", plan), io::error);

    held.commit();
    CHECK(io::store_layout(c, "main", plan).how ==
        layout_result::outcome::cold);
    CHECK(c.exec("SELECT 1 FROM corpus.position").rows() == 4);
}

TEST_CASE("each environment has its own layout, which goes with it",
    "[io][layout]") {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", triangle(pages));
    tests::place(c, "other", {pages.add("A", "task", {})});
    io::lay_out(c, "main");
    CHECK(io::lay_out(c, "other").how == layout_result::outcome::cold);
    CHECK(c.exec("SELECT 1 FROM corpus.position").rows() == 5);

    io::drop_environment(c, "main");
    CHECK(c.exec("SELECT 1 FROM corpus.position").rows() == 1);
    CHECK(c.exec("SELECT 1 FROM corpus.layout").rows() == 1);
}

TEST_CASE("the layout of an unknown environment is refused", "[io][layout]") {
    auto c = tests::fresh_corpus();
    CHECK_THROWS_AS(io::lay_out(c, "nowhere"), query::unknown_environment);
}
