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
#ifndef COMPASS_DB_TESTS_GRAPH_CORPUS_HPP
#define COMPASS_DB_TESTS_GRAPH_CORPUS_HPP

#include <deque>
#include <string>
#include <utility>
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/ops/extract.hpp"
#include "compass.db/types/corpus_document.hpp"
#include "compass.db/types/environment.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.store/ops/blob_hash.hpp"
#include "database.hpp"

namespace compass::db::tests {

/**
 * @brief Parses pages into corpus documents, keeping what they view alive.
 */
class graph_pages final {
public:
    /**
     * @brief A page of @p type with the :ID: @p id, or none when empty,
     * that links to each of @p links by id: link; @p body follows.
     */
    types::corpus_document add(const std::string& id, const std::string& type,
        const std::vector<std::string>& links, const std::string& body = "") {
        std::string source;
        if (!id.empty())
            source += ":PROPERTIES:\n:ID: " + id + "\n:END:\n";
        source += "#+title: Page " + id + "\n#+type: " + type + "\n\n";
        for (const auto& l : links)
            source += "See [[id:" + l + "][" + l + "]].\n";
        source += body;
        auto& text = sources_.emplace_back(std::move(source));
        auto& t = tables_.emplace_back();
        ingest::org::parse(text, t);
        return ops::extract(store::ops::blob_id_of(text), text,
            org::types::view(t));
    }

private:
    std::deque<std::string> sources_;
    std::deque<org::types::tables> tables_;
};

inline io::connection fresh_corpus() {
    io::connection c(fresh_database());
    io::init(c, "english");
    return c;
}

/**
 * @brief Makes @p pages the documents of @p environment, at paths whose
 * order is the order given.
 */
inline void place(io::connection& c, const std::string& environment,
    const std::vector<types::corpus_document>& pages) {
    std::vector<types::placement> placed;
    for (std::size_t i = 0; i < pages.size(); ++i)
        placed.push_back({"p" + std::to_string(10 + i) + "/page.org",
            pages[i].hash});
    types::environment e;
    e.name = environment;
    e.root = "/work/" + environment;
    io::write_environment(c, e, pages, placed);
}

}

#endif
