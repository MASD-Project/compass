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
#ifndef COMPASS_HTTP_QUERY_READS_HPP
#define COMPASS_HTTP_QUERY_READS_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.db/types/search.hpp"
#include "compass.http/messages/document_queries_protocol.hpp"
#include "compass.http/messages/testing_queries_protocol.hpp"

namespace compass::http::query {

/// The largest image file the image route reads.
constexpr std::uintmax_t max_image_bytes = 16U * 1024U * 1024U;

/**
 * @brief Whether the view @p v sees, in the environment the parameter
 * @p environment names, the document of :ID: @p id: a SQL condition.
 */
[[nodiscard]] std::string sees_document(const db::types::view_filter& v,
                                        std::string_view environment, std::string_view id);

/**
 * @brief The documents of @p r's environment inside @p v and the request's
 * filter, by path, a page at a time.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] messages::list_documents_response list_documents(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::list_documents_request& r);

/**
 * @brief The document placed in an environment that holds an :ID: a link
 * names, as its own or a heading's: its :ID:, its title, the anchor of the
 * heading (empty for the document's own), and whether the view sees it.
 */
struct link_holder {
    std::string org_id;
    std::string title;
    std::string anchor;
    bool visible = false;
};

/**
 * @brief A document of an environment as a reader needs it: its metadata,
 * its source, its hash, and the holder of each :ID: its links name.
 */
struct document_source {
    messages::document_summary summary;
    std::string source;
    std::string hash;
    std::string synced_at;
    std::string environment_id;
    std::unordered_map<std::string, link_holder> holders;
};

/**
 * @brief What a reader that renders a document's org needs from the
 * server, as get_document answers it.
 */
struct document_references {
    std::vector<std::string> anchors;
    std::vector<messages::document_link> links;
    std::vector<messages::document_image> images;
};

/**
 * @brief The document of @p r's environment whose :ID: is @p r.id, inside
 * @p v, at its first path; nothing when there is none.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<document_source> read_document(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_document_request& r);

/**
 * @brief The stored anchor of each heading of @p d, each id:, file: and
 * proj: link of it resolved inside @p v, and the address of each image it
 * shows, under the environment @p environment.
 */
[[nodiscard]] document_references references(db::io::connection& c,
                                             const db::types::view_filter& v,
                                             const std::string& environment,
                                             const document_source& d);

/**
 * @brief The image the link @p r.link of the document @p r.id shows, read
 * from the environment's checkout; nothing when the document is not
 * inside @p v, the link is not a file: or proj: link to an image, or the
 * checkout has no such file inside it.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::get_image_response> read_image(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_image_request& r);

/**
 * @brief The documents inside @p v that link to @p r.id, each link with the
 * heading it sits under; nothing when the document itself is not inside
 * @p v in the environment.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::backlinks_response> backlinks(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::backlinks_request& r);

/**
 * @brief Every environment in which @p v sees a document, by name, with how
 * many of its placements @p v sees.
 */
[[nodiscard]] messages::list_environments_response list_environments(
    db::io::connection& c, const db::types::view_filter& v);

/**
 * @brief The run @p r.run of a campaign of @p r's environment, with every
 * step of the scenario it tests and the result recorded for each; nothing
 * when the environment has no such run or @p v does not see the run's
 * scenario.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::get_run_response> get_run(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_run_request& r);

/**
 * @brief The screenshot attached at the place @p r.attached, to a run or a
 * note of a campaign of @p r's environment; nothing when the environment
 * has no such place or @p v does not see the run's scenario, or the note's
 * scenario, or the story of the note's campaign when the note names none.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::get_attachment_response> get_attachment(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_attachment_request& r);

/**
 * @brief The scenario @p r.id as @p r's environment holds it inside @p v,
 * with every run of it in the environment, the newest started first, and
 * its state from the latest finished; nothing when @p v sees no such
 * scenario there.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::get_scenario_response> get_scenario(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_scenario_request& r);

/**
 * @brief The notes of the campaign @p r.campaign of @p r's environment, in
 * the order they were made, but a note on a scenario @p v does not see;
 * nothing when the environment has no such campaign or @p v does not see
 * the campaign's story.
 * @throws db::query::unknown_environment when the environment does not exist.
 */
[[nodiscard]] std::optional<messages::list_notes_response> list_notes(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::list_notes_request& r);

}

#endif
