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
#include "compass.db/query/graph.hpp"

#include <optional>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "graph_corpus.hpp"

namespace {

using namespace compass::db;

const types::view_filter everything{"true"};
const types::view_filter no_secrets{"d.type IS DISTINCT FROM 'secret'"};

/*
 * A links to B twice, to a heading of C, to itself, to the secret page HID
 * and to MISSING, which no page holds. B and HID link back to A. F links
 * to C and G to F, so G is three links from A. The page with no :ID: links
 * to A, and two pages carry the :ID: DUP.
 */
std::vector<types::corpus_document> corpus(tests::graph_pages& pages) {
    return {
        pages.add("A", "task", {"B", "B", "C-H", "A", "HID", "MISSING"},
            "\n* Status\n\n| Field | Value |\n|-------+-------|\n"
            "| State | DONE |\n"),
        pages.add("B", "story", {"A"}),
        pages.add("C", "knowledge", {},
            "\n* A heading\n:PROPERTIES:\n:ID: C-H\n:END:\n\nText.\n"),
        pages.add("HID", "secret", {"A"}),
        pages.add("F", "knowledge", {"C"}),
        pages.add("G", "knowledge", {"F"}),
        pages.add("", "knowledge", {"A"}),
        pages.add("DUP", "knowledge", {}, "The first.\n"),
        pages.add("DUP", "knowledge", {}, "The second.\n"),
    };
}

io::connection seeded() {
    auto c = tests::fresh_corpus();
    tests::graph_pages pages;
    tests::place(c, "main", corpus(pages));
    tests::place(c, "other", {pages.add("ELSEWHERE", "task", {"A"})});
    return c;
}

types::graph_response read(io::connection& c, const types::view_filter& v,
    std::optional<std::string> around = {}, std::int32_t hops = 1) {
    auto g = query::graph(c, v, {"main", std::move(around), hops});
    REQUIRE(g);
    return std::move(*g);
}

std::vector<std::string> ids(const types::graph_response& g) {
    std::vector<std::string> out;
    for (const auto& n : g.nodes)
        out.push_back(n.id);
    return out;
}

/// The edges as "source>target*links", in the order answered.
std::vector<std::string> edges(const types::graph_response& g) {
    std::vector<std::string> out;
    for (const auto& e : g.edges)
        out.push_back(g.nodes.at(e.source).id + ">" + g.nodes.at(e.target).id +
            "*" + std::to_string(e.links));
    return out;
}

}

TEST_CASE("the link graph holds the documents with an :ID: and their id: "
    "links", "[query][graph]") {
    auto c = seeded();
    const auto g = read(c, everything);
    CHECK(ids(g) ==
        std::vector<std::string>{"A", "B", "C", "HID", "F", "G", "DUP"});
    CHECK(edges(g) == std::vector<std::string>{"A>B*2", "A>C*1", "A>HID*1",
        "B>A*1", "HID>A*1", "F>C*1", "G>F*1"});

    const auto& a = g.nodes[0];
    CHECK(a.title == "Page A");
    CHECK(a.type == "task");
    CHECK(a.state == "DONE");
    CHECK(a.path == "p10/page.org");
    CHECK(a.broken_links == 1);
    CHECK_FALSE(g.nodes[1].state);
    CHECK(g.nodes[1].broken_links == 0);
    CHECK(g.nodes[6].path == "p17/page.org");

    CHECK_FALSE(a.x);
    CHECK_FALSE(a.y);
    CHECK_FALSE(g.layout);
}

TEST_CASE("the link graph holds nothing outside the view", "[query][graph]") {
    auto c = seeded();
    const auto g = read(c, no_secrets);
    CHECK(ids(g) == std::vector<std::string>{"A", "B", "C", "F", "G", "DUP"});
    CHECK(edges(g) == std::vector<std::string>{"A>B*2", "A>C*1", "B>A*1",
        "F>C*1", "G>F*1"});
    // The link to HID names a document the environment holds.
    CHECK(g.nodes[0].broken_links == 1);
}

TEST_CASE("a local graph holds the documents within the hops asked for",
    "[query][graph]") {
    auto c = seeded();
    const auto one = read(c, everything, "A");
    CHECK(ids(one) == std::vector<std::string>{"A", "B", "C", "HID"});
    CHECK(edges(one) == std::vector<std::string>{"A>B*2", "A>C*1", "A>HID*1",
        "B>A*1", "HID>A*1"});

    const auto two = read(c, everything, "A", 2);
    CHECK(ids(two) == std::vector<std::string>{"A", "B", "C", "HID", "F"});
    CHECK(edges(two).back() == "F>C*1");

    const auto inward = read(c, everything, "G", 2);
    CHECK(ids(inward) == std::vector<std::string>{"C", "F", "G"});

    CHECK(ids(read(c, no_secrets, "A")) ==
        std::vector<std::string>{"A", "B", "C"});
}

TEST_CASE("a local graph around a document the view lacks is nothing",
    "[query][graph]") {
    auto c = seeded();
    CHECK_FALSE(query::graph(c, everything, {"main", "NOWHERE", 1}));
    CHECK_FALSE(query::graph(c, everything, {"main", "ELSEWHERE", 1}));
    CHECK(query::graph(c, everything, {"main", "HID", 1}));
    CHECK_FALSE(query::graph(c, no_secrets, {"main", "HID", 1}));
}

TEST_CASE("the link graph of an unknown environment is refused",
    "[query][graph]") {
    auto c = seeded();
    CHECK_THROWS_AS(query::graph(c, everything, {"nowhere", {}, 1}),
        query::unknown_environment);
}
