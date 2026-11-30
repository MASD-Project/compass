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
#ifndef COMPASS_DB_QUERY_GRAPH_HPP
#define COMPASS_DB_QUERY_GRAPH_HPP

#include <optional>
#include "compass.db/io/connection.hpp"
#include "compass.db/query/search.hpp"
#include "compass.db/types/graph.hpp"
#include "compass.db/types/search.hpp"

namespace compass::db::query {

/**
 * @brief The link graph of @p r's environment inside @p v.
 *
 * A node is a document the environment places that has an :ID: and is in
 * the view; when several share an :ID:, the first by path. An edge joins a
 * node to the node an id: link of it names, by the document's :ID: or the
 * :ID: of one of its headings; the links of one node to another are one
 * edge, and a link to the node itself is none. A link is broken when no
 * document of the environment holds its target, in the view or not.
 *
 * With r.around, only the nodes within r.hops edges of that node, in either
 * direction, and the edges among them; nothing when no node has that :ID:.
 *
 * @throws unknown_environment when the environment does not exist.
 * @throws io::error when a statement fails.
 */
[[nodiscard]] std::optional<types::graph_response> graph(io::connection& c,
    const types::view_filter& v, const types::graph_request& r);

}

#endif
