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

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "compass.db/ops/copy_text.hpp"
#include "compass.db/ops/force_atlas2.hpp"
#include "compass.db/query/graph.hpp"
#include "compass.db/types/graph.hpp"
#include "compass.db/types/layout.hpp"
#include "compass.db/types/search.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::db::io {

namespace {

/**
 * @brief The SHA-1, in hex, of what a layout depends on: the :ID:s of the
 * nodes and the edges between them, each in order. Neither where a document
 * sits nor how many links an edge stands for moves a node.
 */
std::string fingerprint_of(const types::graph_response& g) {
    std::vector<std::string_view> ids;
    ids.reserve(g.nodes.size());
    for (const auto& n : g.nodes)
        ids.emplace_back(n.id);
    std::ranges::sort(ids);
    std::vector<std::pair<std::string_view, std::string_view>> edges;
    edges.reserve(g.edges.size());
    for (const auto& e : g.edges)
        edges.emplace_back(g.nodes[e.source].id, g.nodes[e.target].id);
    std::ranges::sort(edges);

    // No :ID: holds a line feed: the parser reads one from a single line.
    std::string text;
    for (const auto id : ids)
        text.append(id).push_back('\n');
    text.push_back('\n');
    for (const auto& [source, target] : edges)
        text.append(source).append("\n").append(target).append("\n");
    return store::ops::to_hex(
        store::types::blob_id{.bytes = store::ops::sha1_of(text)});
}

}

layout_result lay_out(connection& c, const std::string& environment) {
    transaction t(c);
    const auto e = c.exec("SELECT id FROM corpus.environment WHERE name = $1 "
        "FOR UPDATE", {environment});
    if (e.rows() == 0)
        throw query::unknown_environment(environment);
    const std::string id(e.value(0, 0));

    const auto g = *query::graph(c, types::view_filter{"true"},
        {.environment = environment});
    layout_result out;
    out.nodes = g.nodes.size();
    out.edges = g.edges.size();
    const auto fingerprint = fingerprint_of(g);
    const auto last = c.exec("SELECT encode(fingerprint, 'hex'), iterations, "
        "settled FROM corpus.layout WHERE environment = $1", {id});
    if (last.rows() != 0 && last.value(0, 0) == fingerprint) {
        out.iterations = std::stoi(std::string(last.value(0, 1)));
        out.settled = last.value(0, 2) == "t";
        return out;
    }

    std::vector<std::optional<types::point>> stored;
    std::vector<std::string_view> ids;
    stored.reserve(g.nodes.size());
    ids.reserve(g.nodes.size());
    bool any = false;
    for (const auto& n : g.nodes) {
        ids.emplace_back(n.id);
        if (n.x)
            stored.emplace_back(types::point{static_cast<float>(*n.x),
                static_cast<float>(*n.y)});
        else
            stored.emplace_back();
        any = any || n.x;
    }
    std::vector<types::link> links;
    links.reserve(g.edges.size());
    for (const auto& edge : g.edges)
        links.push_back({static_cast<std::uint32_t>(edge.source),
            static_cast<std::uint32_t>(edge.target)});

    const auto laid_out =
        ops::settle(ops::start_positions(stored, ids, links), links);
    out.how = any ? layout_result::outcome::warm : layout_result::outcome::cold;
    out.iterations = laid_out.iterations;
    out.settled = laid_out.settled;

    std::string rows;
    {
        ops::copy_writer w(rows);
        for (std::size_t n = 0; n < ids.size(); ++n) {
            w.text(id);
            w.text(ids[n]);
            // The shortest text that reads back as the same number.
            w.text(std::format("{}", laid_out.positions[n].x));
            w.text(std::format("{}", laid_out.positions[n].y));
            w.end();
        }
    }
    c.exec("DELETE FROM corpus.position WHERE environment = $1", {id});
    c.copy_in("COPY corpus.position (environment, org_id, x, y) FROM STDIN",
        rows);
    c.exec(R"sql(
INSERT INTO corpus.layout (environment, fingerprint, iterations, settled)
VALUES ($1, decode($2, 'hex'), $3, $4)
ON CONFLICT (environment) DO UPDATE SET fingerprint = EXCLUDED.fingerprint,
    iterations = EXCLUDED.iterations, settled = EXCLUDED.settled,
    laid_out_at = now()
)sql", {id, fingerprint, std::to_string(laid_out.iterations),
        laid_out.settled ? "t" : "f"});
    t.commit();
    return out;
}

}
