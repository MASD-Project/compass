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
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_protocol.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_HTTP_MESSAGES_DOCUMENT_QUERIES_PROTOCOL_HPP
#define COMPASS_HTTP_MESSAGES_DOCUMENT_QUERIES_PROTOCOL_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "compass.db/codec/base64.hpp"
#include "compass.db/codec/text_form.hpp"
#include "compass.db/codec/wire_fields.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"

namespace compass::http::messages {

#ifndef COMPASS_HTTP_MESSAGES_ENVIRONMENT_KIND_ENUM
/**
 * @brief The values :values: lists for environment_kind.
 */
enum class environment_kind { worktree, branch, release };

/**
 * @brief Each value of environment_kind as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(environment_kind v) {
    switch (v) {
    case environment_kind::worktree: return "worktree";
    case environment_kind::branch: return "branch";
    case environment_kind::release: return "release";
    }
    throw std::invalid_argument("Not a environment_kind: the value is not one of worktree, branch, release");
}

/**
 * @brief The environment_kind @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<environment_kind> environment_kind_of(
    std::string_view text) noexcept {
    if (text == "worktree")
        return environment_kind::worktree;
    if (text == "branch")
        return environment_kind::branch;
    if (text == "release")
        return environment_kind::release;
    return std::nullopt;
}
#endif

#ifndef COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
/**
 * @brief The values :values: lists for hit_kind.
 */
enum class hit_kind { knowledge, work_history };

/**
 * @brief Each value of hit_kind as the wire names it.
 */
[[nodiscard]] constexpr std::string_view to_string(hit_kind v) {
    switch (v) {
    case hit_kind::knowledge: return "knowledge";
    case hit_kind::work_history: return "work_history";
    }
    throw std::invalid_argument("Not a hit_kind: the value is not one of knowledge, work_history");
}

/**
 * @brief The hit_kind @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<hit_kind> hit_kind_of(
    std::string_view text) noexcept {
    if (text == "knowledge")
        return hit_kind::knowledge;
    if (text == "work_history")
        return hit_kind::work_history;
    return std::nullopt;
}
#endif

struct metadata_match {
    std::string name;
    std::string value;

    friend bool operator==(const metadata_match&, const metadata_match&) = default;
};

/**
 * @brief The members of metadata_match, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<metadata_match>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"name", &metadata_match::name},
        ::compass::db::codec::field{"value", &metadata_match::value},
    };
}

struct document_filter {
    std::optional<std::string> type;
    std::vector<std::string> tags;
    std::optional<std::string> state;
    std::optional<std::string> sprint;
    std::optional<std::string> level;
    std::optional<std::string> audience;
    std::vector<metadata_match> keywords;
    std::vector<metadata_match> properties;

    friend bool operator==(const document_filter&, const document_filter&) = default;
};

/**
 * @brief The members of document_filter, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<document_filter>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"type", &document_filter::type},
        ::compass::db::codec::field{"tags", &document_filter::tags, true},
        ::compass::db::codec::field{"state", &document_filter::state},
        ::compass::db::codec::field{"sprint", &document_filter::sprint},
        ::compass::db::codec::field{"level", &document_filter::level},
        ::compass::db::codec::field{"audience", &document_filter::audience},
        ::compass::db::codec::field{"keywords", &document_filter::keywords, true},
        ::compass::db::codec::field{"properties", &document_filter::properties, true},
    };
}

struct search_request {
    std::string environment;
    std::string q;
    document_filter filter;
    std::uint32_t limit = 20;
    std::uint32_t offset = 0;

    friend bool operator==(const search_request&, const search_request&) = default;
};

/**
 * @brief The members of search_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<search_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &search_request::environment},
        ::compass::db::codec::field{"q", &search_request::q},
        ::compass::db::codec::field{"filter", &search_request::filter, true},
        ::compass::db::codec::field{"limit", &search_request::limit, true},
        ::compass::db::codec::field{"offset", &search_request::offset, true},
    };
}

struct search_hit {
    std::string org_id;
    std::string title;
    std::string type;
    std::string description;
    std::string path;
    std::vector<std::string> heading_path;
    std::string anchor;
    std::string snippet;
    double rank = 0;
    hit_kind kind{};

    friend bool operator==(const search_hit&, const search_hit&) = default;
};

/**
 * @brief The members of search_hit, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<search_hit>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &search_hit::org_id},
        ::compass::db::codec::field{"title", &search_hit::title},
        ::compass::db::codec::field{"type", &search_hit::type},
        ::compass::db::codec::field{"description", &search_hit::description},
        ::compass::db::codec::field{"path", &search_hit::path},
        ::compass::db::codec::field{"heading_path", &search_hit::heading_path, true},
        ::compass::db::codec::field{"anchor", &search_hit::anchor},
        ::compass::db::codec::field{"snippet", &search_hit::snippet},
        ::compass::db::codec::field{"rank", &search_hit::rank, true},
        ::compass::db::codec::field{"kind", &search_hit::kind},
    };
}

struct search_response {
    std::vector<search_hit> hits;
    std::uint64_t total = 0;
    std::string synced_at;

    friend bool operator==(const search_response&, const search_response&) = default;
};

/**
 * @brief The members of search_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<search_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"hits", &search_response::hits, true},
        ::compass::db::codec::field{"total", &search_response::total, true},
        ::compass::db::codec::field{"synced_at", &search_response::synced_at},
    };
}

struct facets_request {
    std::string environment;
    std::string q;
    document_filter filter;
    std::vector<std::string> keywords;
    std::vector<std::string> properties;

    friend bool operator==(const facets_request&, const facets_request&) = default;
};

/**
 * @brief The members of facets_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<facets_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &facets_request::environment},
        ::compass::db::codec::field{"q", &facets_request::q, true},
        ::compass::db::codec::field{"filter", &facets_request::filter, true},
        ::compass::db::codec::field{"keywords", &facets_request::keywords, true},
        ::compass::db::codec::field{"properties", &facets_request::properties, true},
    };
}

struct facet_count {
    std::string value;
    std::string label;
    std::uint64_t count = 0;

    friend bool operator==(const facet_count&, const facet_count&) = default;
};

/**
 * @brief The members of facet_count, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<facet_count>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"value", &facet_count::value},
        ::compass::db::codec::field{"label", &facet_count::label},
        ::compass::db::codec::field{"count", &facet_count::count, true},
    };
}

struct named_facet {
    std::string name;
    std::vector<facet_count> counts;

    friend bool operator==(const named_facet&, const named_facet&) = default;
};

/**
 * @brief The members of named_facet, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<named_facet>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"name", &named_facet::name},
        ::compass::db::codec::field{"counts", &named_facet::counts, true},
    };
}

struct facets_response {
    std::uint64_t documents = 0;
    std::vector<facet_count> types;
    std::vector<facet_count> tags;
    std::vector<facet_count> states;
    std::vector<facet_count> sprints;
    std::vector<facet_count> levels;
    std::vector<facet_count> audiences;
    std::vector<named_facet> keywords;
    std::vector<named_facet> properties;

    friend bool operator==(const facets_response&, const facets_response&) = default;
};

/**
 * @brief The members of facets_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<facets_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"documents", &facets_response::documents, true},
        ::compass::db::codec::field{"types", &facets_response::types, true},
        ::compass::db::codec::field{"tags", &facets_response::tags, true},
        ::compass::db::codec::field{"states", &facets_response::states, true},
        ::compass::db::codec::field{"sprints", &facets_response::sprints, true},
        ::compass::db::codec::field{"levels", &facets_response::levels, true},
        ::compass::db::codec::field{"audiences", &facets_response::audiences, true},
        ::compass::db::codec::field{"keywords", &facets_response::keywords, true},
        ::compass::db::codec::field{"properties", &facets_response::properties, true},
    };
}

struct document_summary {
    std::string org_id;
    std::string title;
    std::string type;
    std::string description;
    std::string path;
    std::vector<std::string> tags;
    std::string updated;
    std::string excerpt;
    std::string state;
    std::string sprint;
    std::string owner;
    std::string created;
    std::string found_by;
    bool answered{};

    friend bool operator==(const document_summary&, const document_summary&) = default;
};

/**
 * @brief The members of document_summary, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<document_summary>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &document_summary::org_id},
        ::compass::db::codec::field{"title", &document_summary::title},
        ::compass::db::codec::field{"type", &document_summary::type},
        ::compass::db::codec::field{"description", &document_summary::description},
        ::compass::db::codec::field{"path", &document_summary::path},
        ::compass::db::codec::field{"tags", &document_summary::tags, true},
        ::compass::db::codec::field{"updated", &document_summary::updated},
        ::compass::db::codec::field{"excerpt", &document_summary::excerpt},
        ::compass::db::codec::field{"state", &document_summary::state},
        ::compass::db::codec::field{"sprint", &document_summary::sprint},
        ::compass::db::codec::field{"owner", &document_summary::owner},
        ::compass::db::codec::field{"created", &document_summary::created},
        ::compass::db::codec::field{"found_by", &document_summary::found_by},
        ::compass::db::codec::field{"answered", &document_summary::answered},
    };
}

struct list_documents_request {
    std::string environment;
    document_filter filter;
    std::uint32_t limit = 50;
    std::uint32_t offset = 0;
    std::optional<std::string> owner_field;
    std::optional<std::string> found_by_field;
    std::optional<std::string> answered_heading;

    friend bool operator==(const list_documents_request&, const list_documents_request&) = default;
};

/**
 * @brief The members of list_documents_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_documents_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &list_documents_request::environment},
        ::compass::db::codec::field{"filter", &list_documents_request::filter, true},
        ::compass::db::codec::field{"limit", &list_documents_request::limit, true},
        ::compass::db::codec::field{"offset", &list_documents_request::offset, true},
        ::compass::db::codec::field{"owner_field", &list_documents_request::owner_field},
        ::compass::db::codec::field{"found_by_field", &list_documents_request::found_by_field},
        ::compass::db::codec::field{"answered_heading", &list_documents_request::answered_heading},
    };
}

struct list_documents_response {
    std::vector<document_summary> documents;
    std::uint64_t total = 0;
    std::string synced_at;

    friend bool operator==(const list_documents_response&, const list_documents_response&) = default;
};

/**
 * @brief The members of list_documents_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_documents_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"documents", &list_documents_response::documents, true},
        ::compass::db::codec::field{"total", &list_documents_response::total, true},
        ::compass::db::codec::field{"synced_at", &list_documents_response::synced_at},
    };
}

struct get_document_request {
    std::string environment;
    std::string id;

    friend bool operator==(const get_document_request&, const get_document_request&) = default;
};

/**
 * @brief The members of get_document_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_document_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_document_request::environment},
        ::compass::db::codec::field{"id", &get_document_request::id},
    };
}

struct link_target {
    std::string org_id;
    std::string anchor;
    std::string title;

    friend bool operator==(const link_target&, const link_target&) = default;
};

/**
 * @brief The members of link_target, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<link_target>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"org_id", &link_target::org_id},
        ::compass::db::codec::field{"anchor", &link_target::anchor},
        ::compass::db::codec::field{"title", &link_target::title},
    };
}

struct document_link {
    std::string written;
    std::optional<link_target> target;

    friend bool operator==(const document_link&, const document_link&) = default;
};

/**
 * @brief The members of document_link, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<document_link>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"written", &document_link::written},
        ::compass::db::codec::field{"target", &document_link::target},
    };
}

struct document_image {
    std::string written;
    std::optional<std::string> address;

    friend bool operator==(const document_image&, const document_image&) = default;
};

/**
 * @brief The members of document_image, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<document_image>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"written", &document_image::written},
        ::compass::db::codec::field{"address", &document_image::address},
    };
}

struct get_document_response {
    document_summary document;
    std::string body;
    std::vector<std::string> anchors;
    std::vector<document_link> links;
    std::vector<document_image> images;
    std::string synced_at;

    friend bool operator==(const get_document_response&, const get_document_response&) = default;
};

/**
 * @brief The members of get_document_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_document_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"document", &get_document_response::document, true},
        ::compass::db::codec::field{"body", &get_document_response::body},
        ::compass::db::codec::field{"anchors", &get_document_response::anchors, true},
        ::compass::db::codec::field{"links", &get_document_response::links, true},
        ::compass::db::codec::field{"images", &get_document_response::images, true},
        ::compass::db::codec::field{"synced_at", &get_document_response::synced_at},
    };
}

struct get_image_request {
    std::string environment;
    std::string id;
    std::uint32_t link{};

    friend bool operator==(const get_image_request&, const get_image_request&) = default;
};

/**
 * @brief The members of get_image_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_image_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &get_image_request::environment},
        ::compass::db::codec::field{"id", &get_image_request::id},
        ::compass::db::codec::field{"link", &get_image_request::link},
    };
}

struct get_image_response {
    std::string media_type;
    compass::db::codec::base64_bytes bytes;

    friend bool operator==(const get_image_response&, const get_image_response&) = default;
};

/**
 * @brief The members of get_image_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<get_image_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"media_type", &get_image_response::media_type},
        ::compass::db::codec::field{"bytes", &get_image_response::bytes},
    };
}

struct backlinks_request {
    std::string environment;
    std::string id;

    friend bool operator==(const backlinks_request&, const backlinks_request&) = default;
};

/**
 * @brief The members of backlinks_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlinks_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &backlinks_request::environment},
        ::compass::db::codec::field{"id", &backlinks_request::id},
    };
}

struct backlink_heading {
    std::string title;
    std::string anchor;

    friend bool operator==(const backlink_heading&, const backlink_heading&) = default;
};

/**
 * @brief The members of backlink_heading, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlink_heading>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"title", &backlink_heading::title},
        ::compass::db::codec::field{"anchor", &backlink_heading::anchor},
    };
}

struct backlink {
    document_summary document;
    std::string anchor;
    std::string text;
    std::vector<backlink_heading> headings;
    std::string excerpt;

    friend bool operator==(const backlink&, const backlink&) = default;
};

/**
 * @brief The members of backlink, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlink>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"document", &backlink::document, true},
        ::compass::db::codec::field{"anchor", &backlink::anchor},
        ::compass::db::codec::field{"text", &backlink::text},
        ::compass::db::codec::field{"headings", &backlink::headings, true},
        ::compass::db::codec::field{"excerpt", &backlink::excerpt},
    };
}

struct backlinks_response {
    std::vector<backlink> backlinks;
    std::string synced_at;

    friend bool operator==(const backlinks_response&, const backlinks_response&) = default;
};

/**
 * @brief The members of backlinks_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<backlinks_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"backlinks", &backlinks_response::backlinks, true},
        ::compass::db::codec::field{"synced_at", &backlinks_response::synced_at},
    };
}

struct graph_request {
    std::string environment;
    std::optional<std::string> around;
    std::int32_t hops = 1;
    std::uint32_t limit = 150;

    friend bool operator==(const graph_request&, const graph_request&) = default;
};

/**
 * @brief The members of graph_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<graph_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &graph_request::environment},
        ::compass::db::codec::field{"around", &graph_request::around},
        ::compass::db::codec::field{"hops", &graph_request::hops, true},
        ::compass::db::codec::field{"limit", &graph_request::limit, true},
    };
}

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

    friend bool operator==(const graph_node&, const graph_node&) = default;
};

/**
 * @brief The members of graph_node, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<graph_node>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"id", &graph_node::id},
        ::compass::db::codec::field{"title", &graph_node::title},
        ::compass::db::codec::field{"type", &graph_node::type},
        ::compass::db::codec::field{"state", &graph_node::state},
        ::compass::db::codec::field{"tags", &graph_node::tags, true},
        ::compass::db::codec::field{"path", &graph_node::path},
        ::compass::db::codec::field{"broken_links", &graph_node::broken_links, true},
        ::compass::db::codec::field{"x", &graph_node::x},
        ::compass::db::codec::field{"y", &graph_node::y},
    };
}

struct graph_edge {
    std::uint64_t source = 0;
    std::uint64_t target = 0;
    std::int64_t links = 0;

    friend bool operator==(const graph_edge&, const graph_edge&) = default;
};

/**
 * @brief The members of graph_edge, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<graph_edge>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"source", &graph_edge::source, true},
        ::compass::db::codec::field{"target", &graph_edge::target, true},
        ::compass::db::codec::field{"links", &graph_edge::links, true},
    };
}

struct graph_layout {
    std::int32_t iterations = 0;
    bool settled = false;
    std::string laid_out_at;

    friend bool operator==(const graph_layout&, const graph_layout&) = default;
};

/**
 * @brief The members of graph_layout, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<graph_layout>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"iterations", &graph_layout::iterations, true},
        ::compass::db::codec::field{"settled", &graph_layout::settled, true},
        ::compass::db::codec::field{"laid_out_at", &graph_layout::laid_out_at},
    };
}

struct graph_response {
    std::vector<graph_node> nodes;
    std::vector<graph_edge> edges;
    std::uint64_t total = 0;
    bool truncated = false;
    std::optional<graph_layout> layout;

    friend bool operator==(const graph_response&, const graph_response&) = default;
};

/**
 * @brief The members of graph_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<graph_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"nodes", &graph_response::nodes, true},
        ::compass::db::codec::field{"edges", &graph_response::edges, true},
        ::compass::db::codec::field{"total", &graph_response::total, true},
        ::compass::db::codec::field{"truncated", &graph_response::truncated, true},
        ::compass::db::codec::field{"layout", &graph_response::layout},
    };
}

struct list_environments_request {

    friend bool operator==(const list_environments_request&, const list_environments_request&) = default;
};

/**
 * @brief The members of list_environments_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_environments_request>) {
    return ::compass::db::codec::field_list{
    };
}

struct environment_summary {
    std::string name;
    environment_kind kind{};
    std::string synced_at;
    std::uint64_t documents = 0;

    friend bool operator==(const environment_summary&, const environment_summary&) = default;
};

/**
 * @brief The members of environment_summary, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<environment_summary>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"name", &environment_summary::name},
        ::compass::db::codec::field{"kind", &environment_summary::kind},
        ::compass::db::codec::field{"synced_at", &environment_summary::synced_at},
        ::compass::db::codec::field{"documents", &environment_summary::documents, true},
    };
}

struct list_environments_response {
    std::vector<environment_summary> environments;

    friend bool operator==(const list_environments_response&, const list_environments_response&) = default;
};

/**
 * @brief The members of list_environments_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<list_environments_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environments", &list_environments_response::environments, true},
    };
}

struct version_request {

    friend bool operator==(const version_request&, const version_request&) = default;
};

/**
 * @brief The members of version_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<version_request>) {
    return ::compass::db::codec::field_list{
    };
}

struct version_response {
    std::string api_version;
    std::string compass_version;

    friend bool operator==(const version_response&, const version_response&) = default;
};

/**
 * @brief The members of version_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<version_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"api_version", &version_response::api_version},
        ::compass::db::codec::field{"compass_version", &version_response::compass_version},
    };
}

struct catalogue_request {

    friend bool operator==(const catalogue_request&, const catalogue_request&) = default;
};

/**
 * @brief The members of catalogue_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<catalogue_request>) {
    return ::compass::db::codec::field_list{
    };
}

struct sync_request {
    std::string environment;

    friend bool operator==(const sync_request&, const sync_request&) = default;
};

/**
 * @brief The members of sync_request, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sync_request>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &sync_request::environment},
    };
}

struct sync_response {
    std::string environment;
    std::uint64_t placed = 0;
    std::uint64_t loaded = 0;
    std::uint64_t parsed = 0;
    std::uint64_t unreadable = 0;
    std::vector<std::string> errors;
    std::string synced_at;

    friend bool operator==(const sync_response&, const sync_response&) = default;
};

/**
 * @brief The members of sync_response, named as the wire names them and in the
 * order the type declares them.
 */
[[nodiscard]] constexpr auto wire_fields(std::type_identity<sync_response>) {
    return ::compass::db::codec::field_list{
        ::compass::db::codec::field{"environment", &sync_response::environment},
        ::compass::db::codec::field{"placed", &sync_response::placed, true},
        ::compass::db::codec::field{"loaded", &sync_response::loaded, true},
        ::compass::db::codec::field{"parsed", &sync_response::parsed, true},
        ::compass::db::codec::field{"unreadable", &sync_response::unreadable, true},
        ::compass::db::codec::field{"errors", &sync_response::errors, true},
        ::compass::db::codec::field{"synced_at", &sync_response::synced_at},
    };
}

}

namespace compass::db::codec {

#ifndef COMPASS_HTTP_MESSAGES_ENVIRONMENT_KIND_ENUM
#define COMPASS_HTTP_MESSAGES_ENVIRONMENT_KIND_ENUM
/**
 * @brief environment_kind travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::environment_kind> {
    static constexpr std::string_view wire_name = "a environment_kind";

    static constexpr std::string_view names[] = { "worktree", "branch", "release" };

    static constexpr compass::http::messages::environment_kind values[] = { compass::http::messages::environment_kind::worktree, compass::http::messages::environment_kind::branch, compass::http::messages::environment_kind::release };

    static std::string to_text(compass::http::messages::environment_kind v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::environment_kind from_text(std::string_view text) {
        if (const auto v = compass::http::messages::environment_kind_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of worktree, branch, release");
    }
};
#endif

#ifndef COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
#define COMPASS_HTTP_MESSAGES_HIT_KIND_ENUM
/**
 * @brief hit_kind travels as the name of its value.
 */
template <>
struct text_form<compass::http::messages::hit_kind> {
    static constexpr std::string_view wire_name = "a hit_kind";

    static constexpr std::string_view names[] = { "knowledge", "work_history" };

    static constexpr compass::http::messages::hit_kind values[] = { compass::http::messages::hit_kind::knowledge, compass::http::messages::hit_kind::work_history };

    static std::string to_text(compass::http::messages::hit_kind v) {
        return std::string(to_string(v));
    }

    static compass::http::messages::hit_kind from_text(std::string_view text) {
        if (const auto v = compass::http::messages::hit_kind_of(text))
            return *v;
        throw std::invalid_argument("Not " + std::string(wire_name) + ": '" +
                                    std::string(text) + "' is not one of knowledge, work_history");
    }
};
#endif

template <>
struct wire_traits<compass::http::messages::metadata_match> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::metadata_match& v);

    static compass::http::messages::metadata_match read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::document_filter> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::document_filter& v);

    static compass::http::messages::document_filter read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::search_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::search_request& v);

    static compass::http::messages::search_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::search_hit> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::search_hit& v);

    static compass::http::messages::search_hit read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::search_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::search_response& v);

    static compass::http::messages::search_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::facets_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::facets_request& v);

    static compass::http::messages::facets_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::facet_count> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::facet_count& v);

    static compass::http::messages::facet_count read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::named_facet> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::named_facet& v);

    static compass::http::messages::named_facet read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::facets_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::facets_response& v);

    static compass::http::messages::facets_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::document_summary> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::document_summary& v);

    static compass::http::messages::document_summary read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_documents_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_documents_request& v);

    static compass::http::messages::list_documents_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_documents_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_documents_response& v);

    static compass::http::messages::list_documents_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_document_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_document_request& v);

    static compass::http::messages::get_document_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::link_target> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::link_target& v);

    static compass::http::messages::link_target read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::document_link> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::document_link& v);

    static compass::http::messages::document_link read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::document_image> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::document_image& v);

    static compass::http::messages::document_image read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_document_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_document_response& v);

    static compass::http::messages::get_document_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_image_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_image_request& v);

    static compass::http::messages::get_image_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::get_image_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::get_image_response& v);

    static compass::http::messages::get_image_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlinks_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlinks_request& v);

    static compass::http::messages::backlinks_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlink_heading> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlink_heading& v);

    static compass::http::messages::backlink_heading read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlink> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlink& v);

    static compass::http::messages::backlink read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::backlinks_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::backlinks_response& v);

    static compass::http::messages::backlinks_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::graph_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::graph_request& v);

    static compass::http::messages::graph_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::graph_node> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::graph_node& v);

    static compass::http::messages::graph_node read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::graph_edge> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::graph_edge& v);

    static compass::http::messages::graph_edge read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::graph_layout> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::graph_layout& v);

    static compass::http::messages::graph_layout read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::graph_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::graph_response& v);

    static compass::http::messages::graph_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_environments_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_environments_request& v);

    static compass::http::messages::list_environments_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::environment_summary> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::environment_summary& v);

    static compass::http::messages::environment_summary read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::list_environments_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::list_environments_response& v);

    static compass::http::messages::list_environments_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::version_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::version_request& v);

    static compass::http::messages::version_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::version_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::version_response& v);

    static compass::http::messages::version_response read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::catalogue_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::catalogue_request& v);

    static compass::http::messages::catalogue_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sync_request> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sync_request& v);

    static compass::http::messages::sync_request read_json(std::string_view text);
};

template <>
struct wire_traits<compass::http::messages::sync_response> {
    static constexpr bool is_generated = true;

    static std::string write_json(const compass::http::messages::sync_response& v);

    static compass::http::messages::sync_response read_json(std::string_view text);
};

}

#endif
