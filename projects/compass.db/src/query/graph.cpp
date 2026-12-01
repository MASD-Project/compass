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

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace compass::db::query {

namespace {

std::string nodes_of_environment(const types::view_filter& v) {
    return R"sql(
WITH placed AS (
    SELECT d.hash, d.org_id, d.title, d.type, d.tags, d.state, p.path,
           ()sql" + v.condition + R"sql() AS seen
    FROM corpus.document d
    JOIN corpus.placement p ON p.hash = d.hash
    WHERE p.environment = $1::bigint
),
node AS (
    SELECT DISTINCT ON (org_id) * FROM placed
    WHERE org_id IS NOT NULL AND seen
    ORDER BY org_id, path
))sql";
}

template <typename T>
T number(std::string_view text) {
    T out{};
    std::from_chars(text.data(), text.data() + text.size(), out);
    return out;
}

std::vector<std::string> split_units(std::string_view joined) {
    std::vector<std::string> out;
    if (joined.empty())
        return out;
    for (;;) {
        const auto at = joined.find('\x1f');
        out.emplace_back(joined.substr(0, at));
        if (at == std::string_view::npos)
            return out;
        joined.remove_prefix(at + 1);
    }
}

std::vector<types::graph_node> read_nodes(io::connection& c,
    const types::view_filter& v, const std::string& environment) {
    const auto r = c.exec(nodes_of_environment(v) + R"sql(,
held AS (
    SELECT org_id FROM placed WHERE org_id IS NOT NULL AND seen
    UNION
    SELECT h.org_id FROM corpus.heading h
    WHERE h.org_id IS NOT NULL
      AND h.hash IN (SELECT hash FROM placed WHERE seen)
),
broken AS (
    SELECT n.org_id, count(*) AS links
    FROM node n
    JOIN corpus.link l ON l.hash = n.hash
    WHERE lower(l.type) = 'id' AND l.target_id IS NOT NULL
      AND NOT EXISTS (SELECT 1 FROM held WHERE held.org_id = l.target_id)
    GROUP BY n.org_id
)
SELECT n.org_id, coalesce(n.title, ''), coalesce(n.type, ''), n.state,
       array_to_string(n.tags, E'\x1f'), n.path, coalesce(b.links, 0),
       s.x, s.y
FROM node n
LEFT JOIN broken b ON b.org_id = n.org_id
LEFT JOIN corpus.position s
    ON s.environment = $1::bigint AND s.org_id = n.org_id
ORDER BY n.path
)sql", {environment});
    std::vector<types::graph_node> out;
    out.reserve(r.rows());
    for (std::size_t row = 0; row < r.rows(); ++row) {
        auto& n = out.emplace_back();
        n.id = r.value(row, 0);
        n.title = r.value(row, 1);
        n.type = r.value(row, 2);
        if (!r.is_null(row, 3))
            n.state = r.value(row, 3);
        n.tags = split_units(r.value(row, 4));
        n.path = r.value(row, 5);
        n.broken_links = number<std::int64_t>(r.value(row, 6));
        if (!r.is_null(row, 7)) {
            n.x = number<double>(r.value(row, 7));
            n.y = number<double>(r.value(row, 8));
        }
    }
    return out;
}

std::vector<types::graph_edge> read_edges(io::connection& c,
    const types::view_filter& v, const std::string& environment,
    const std::vector<types::graph_node>& nodes) {
    const auto r = c.exec(nodes_of_environment(v) + R"sql(,
target AS (
    SELECT org_id AS written, org_id AS node FROM node
    UNION
    SELECT h.org_id, n.org_id FROM corpus.heading h
    JOIN node n ON n.hash = h.hash
    WHERE h.org_id IS NOT NULL
)
SELECT n.org_id, t.node, count(*)
FROM node n
JOIN corpus.link l ON l.hash = n.hash
JOIN target t ON t.written = l.target_id
WHERE lower(l.type) = 'id' AND t.node <> n.org_id
GROUP BY n.org_id, t.node
)sql", {environment});
    std::unordered_map<std::string_view, std::uint64_t> index;
    index.reserve(nodes.size());
    for (std::size_t n = 0; n < nodes.size(); ++n)
        index.emplace(nodes[n].id, n);
    std::vector<types::graph_edge> out;
    out.reserve(r.rows());
    for (std::size_t row = 0; row < r.rows(); ++row)
        out.push_back({index.at(r.value(row, 0)), index.at(r.value(row, 1)),
            number<std::int64_t>(r.value(row, 2))});
    std::ranges::sort(out, {}, [](const types::graph_edge& e) {
        return std::pair(e.source, e.target);
    });
    return out;
}

void keep(types::graph_response& g, const std::vector<bool>& kept) {
    const std::size_t absent = g.nodes.size();
    std::vector<std::size_t> renumbered(g.nodes.size(), absent);
    std::vector<types::graph_node> nodes;
    for (std::size_t n = 0; n < g.nodes.size(); ++n)
        if (kept[n]) {
            renumbered[n] = nodes.size();
            nodes.push_back(std::move(g.nodes[n]));
        }
    std::vector<types::graph_edge> edges;
    for (const auto& e : g.edges)
        if (kept[e.source] && kept[e.target])
            edges.push_back({renumbered[e.source], renumbered[e.target],
                e.links});
    g.nodes = std::move(nodes);
    g.edges = std::move(edges);
}

void keep_neighbourhood(types::graph_response& g, std::size_t centre,
    std::int32_t hops) {
    std::vector<std::vector<std::size_t>> beside(g.nodes.size());
    for (const auto& e : g.edges) {
        beside[e.source].push_back(e.target);
        beside[e.target].push_back(e.source);
    }
    std::vector<bool> kept(g.nodes.size());
    kept[centre] = true;
    std::vector<std::size_t> rim{centre};
    for (std::int32_t hop = 0; hop < hops && !rim.empty(); ++hop) {
        std::vector<std::size_t> next;
        for (const auto n : rim)
            for (const auto m : beside[n])
                if (!kept[m]) {
                    kept[m] = true;
                    next.push_back(m);
                }
        rim = std::move(next);
    }
    keep(g, kept);
}

void keep_best_linked(types::graph_response& g, std::size_t limit,
    const std::optional<std::string>& first) {
    std::vector<std::size_t> edges(g.nodes.size());
    for (const auto& e : g.edges) {
        ++edges[e.source];
        ++edges[e.target];
    }
    std::vector<std::size_t> order(g.nodes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        const bool a_first = first && g.nodes[a].id == *first;
        const bool b_first = first && g.nodes[b].id == *first;
        return a_first != b_first ? a_first : edges[a] > edges[b];
    });
    std::vector<bool> kept(g.nodes.size());
    for (std::size_t n = 0; n < limit; ++n)
        kept[order[n]] = true;
    keep(g, kept);
}

}

std::optional<types::graph_response> graph(io::connection& c,
    const types::view_filter& v, const types::graph_request& r) {
    const auto e = c.exec("SELECT id FROM corpus.environment WHERE name = $1",
        {r.environment});
    if (e.rows() == 0)
        throw unknown_environment(r.environment);
    const std::string environment(e.value(0, 0));

    types::graph_response out;
    out.nodes = read_nodes(c, v, environment);
    out.edges = read_edges(c, v, environment, out.nodes);
    const auto l = c.exec(R"sql(
SELECT iterations, settled,
       to_char(laid_out_at AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS"Z"')
FROM corpus.layout WHERE environment = $1::bigint
)sql", {environment});
    if (l.rows() != 0)
        out.layout = types::graph_layout{
            number<std::int32_t>(l.value(0, 0)), l.value(0, 1) == "t",
            std::string(l.value(0, 2))};

    if (r.around) {
        const auto centre = std::ranges::find(out.nodes, *r.around,
            &types::graph_node::id);
        if (centre == out.nodes.end())
            return std::nullopt;
        keep_neighbourhood(out, static_cast<std::size_t>(
            centre - out.nodes.begin()), r.hops);
    }
    out.total = out.nodes.size();
    out.truncated = out.total > r.limit;
    if (out.truncated)
        keep_best_linked(out, r.limit, r.around);
    return out;
}

}
