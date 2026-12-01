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
#ifndef COMPASS_DB_TYPES_GRAPH_HPP
#define COMPASS_DB_TYPES_GRAPH_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace compass::db::types {

/**
 * @brief Which link graph to read: an environment's, or, with @p around,
 * only the documents within @p hops links of that document in either
 * direction; and the most documents to answer, @p limit.
 */
struct graph_request {
    std::string environment;
    std::optional<std::string> around;
    std::int32_t hops = 1;
    std::uint32_t limit = 150;
};

/**
 * @brief A document with an :ID:. @p broken_links counts its id: links
 * whose target no document of the environment in the view holds. @p x and
 * @p y are where the environment's layout put it, absent until a layout
 * has.
 */
struct graph_node {
    std::string id;
    std::string title;
    std::string type;
    std::optional<std::string> state;
    std::vector<std::string> tags;
    std::string path;
    std::int64_t broken_links = 0;
    std::optional<double> x;
    std::optional<double> y;
};

/**
 * @brief The id: links of one document that name another, by its :ID: or
 * the :ID: of one of its headings: indices into the nodes, and how many
 * links there are.
 */
struct graph_edge {
    std::uint64_t source = 0;
    std::uint64_t target = 0;
    std::int64_t links = 0;
};

/**
 * @brief The environment's last layout.
 */
struct graph_layout {
    std::int32_t iterations = 0;
    bool settled = false;
    std::string laid_out_at;
};

/**
 * @brief A link graph: its nodes by path and its edges by source and
 * target. @p total counts the documents the graph, or the neighbourhood
 * asked for, holds; @p truncated says the request's limit left some out of
 * @p nodes.
 */
struct graph_response {
    std::vector<graph_node> nodes;
    std::vector<graph_edge> edges;
    std::uint64_t total = 0;
    bool truncated = false;
    std::optional<graph_layout> layout;
};

}

#endif
