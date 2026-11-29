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
#include "compass.docs/codecs/org_links.hpp"

#include <array>
#include <optional>
#include <set>
#include <string>
#include "compass.codec/types/corpus_view.hpp"
#include "compass.org/ops/document_fields.hpp"
#include "compass.platform/text/regex.hpp"

namespace compass::docs::codecs {

namespace {

namespace ct = compass::codec::types;
namespace ot = compass::org::types;
namespace oo = compass::org::ops;
namespace pt = compass::platform::text;

constexpr std::array<ct::rule, 2> rules{{
    {"colon_link", "No link's raw target begins with a colon, which no "
        "link type does.", {}, ct::blame_method::line},
    {"unresolved_link", "Every fuzzy and custom-id link resolves within its "
        "document, and no file link searches for a line number, as org "
        "export resolves them.", {}, ct::blame_method::line}}};

/**
 * @brief True for a document the site build publishes: no .packages,
 * vcpkg, build or tmp directory and no .claude/worktrees on its path.
 */
bool is_published(std::string_view path) {
    static const pt::regex excluded(
        R"((^|/)(\.packages|vcpkg|build|tmp|\.claude/worktrees)/)");
    return !excluded.search(path);
}

bool is_blank(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/**
 * @brief @p text as org export compares a search string: its words joined
 * by one space, each escaped bracket unescaped.
 */
std::string search_key(std::string_view text) {
    std::string out;
    bool gap = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (is_blank(c)) {
            gap = !out.empty();
            continue;
        }
        if (gap)
            out += ' ';
        gap = false;
        if (c == '\\' && i + 1 < text.size() &&
            (text[i + 1] == '[' || text[i + 1] == ']'))
            continue;
        out += c;
    }
    return out;
}

/**
 * @brief What a fuzzy or custom-id link of a document may name: the
 * titles of its headings; the text of its targets and radio targets and
 * the #+name: of its elements; and the CUSTOM_ID of its headings.
 */
struct link_targets {
    std::set<std::string> headings;
    std::set<std::string> others;
    std::set<std::string> custom_ids;
};

link_targets targets_of(const ct::document& d) {
    const auto& t = d.tables;
    link_targets r;
    for (std::uint32_t i = 0; i < t.headings.size(); ++i)
        r.headings.insert(search_key(
            t.headings.titles[ot::heading_id{i}].of(d.source)));
    for (std::uint32_t i = 0; i < t.objects.size(); ++i) {
        const ot::object_id o{i};
        const auto kind = t.objects.kinds[o];
        if (kind != ot::object_kind::target &&
            kind != ot::object_kind::radio_target)
            continue;
        auto text = t.objects.ranges[o].of(d.source);
        if (const auto close = text.rfind(">>");
            close != std::string_view::npos)
            text = text.substr(0, close);
        while (text.starts_with('<'))
            text.remove_prefix(1);
        while (text.ends_with('>'))
            text.remove_suffix(1);
        r.others.insert(search_key(text));
    }
    for (std::uint32_t i = 0; i < t.affiliated.size(); ++i) {
        const ot::affiliated_id a{i};
        if (oo::name_text(t, t.affiliated.names[a]) == "name")
            r.others.insert(search_key(t.affiliated.values[a].of(d.source)));
    }
    for (std::uint32_t i = 0; i < t.properties.size(); ++i) {
        const ot::property_id p{i};
        if (oo::name_text(t, t.properties.names[p]) == "CUSTOM_ID")
            r.custom_ids.insert(std::string(
                oo::trimmed(d.source, t.properties.values[p]).of(d.source)));
    }
    return r;
}

/**
 * @brief True for a file link whose search option is a line number, as
 * in file:a.py::943, which org export searches for as text and cannot
 * find.
 */
bool searches_a_line(std::string_view path) noexcept {
    const auto search = path.find("::");
    if (search == std::string_view::npos || search + 2 == path.size())
        return false;
    return std::ranges::all_of(path.substr(search + 2),
        [](char c) { return c >= '0' && c <= '9'; });
}

/**
 * @brief True when org export resolves a fuzzy or custom-id link of
 * @p type to @p path in a document of @p targets: a custom-id link by a
 * CUSTOM_ID, a fuzzy link that begins with * by a heading title, and any
 * other fuzzy link by a target, a #+name: or a heading title.
 */
bool resolves(std::string_view type, std::string_view path,
    const link_targets& targets) {
    if (type == "custom-id")
        return targets.custom_ids.contains(std::string(path));
    if (path.starts_with('*'))
        return targets.headings.contains(search_key(path.substr(1)));
    const auto key = search_key(path);
    return targets.others.contains(key) || targets.headings.contains(key);
}

void run(const ct::document& d, const ct::corpus_view&,
    ct::diagnostic_table& out) {
    if (!is_published(d.path))
        return;
    const auto& t = d.tables;
    const auto& links = t.links;
    std::optional<link_targets> targets;
    for (std::uint32_t i = 0; i < links.size(); ++i) {
        const ot::link_id l{i};
        if (links.formats[l] != ot::link_format::bracket)
            continue;
        const auto range = t.objects.ranges[links.objects[l]];
        const auto raw = d.source.substr(range.begin + 2);
        if (raw.starts_with(':')) {
            const auto target = raw.substr(0, raw.find(']'));
            out.add({d.row, range, ct::rule_id{0}, ct::severity::error,
                "link org cannot resolve: [[" + std::string(target) + "]]",
                "A link's target never begins with a colon: this one is "
                "usually a verbatim span closed early, as in "
                "=grep '[[:space:]]*='; quote the text in a src block or "
                "with ~...~."});
            continue;
        }
        const auto type = oo::name_text(t, links.types[l]);
        const auto path = oo::trimmed(d.source, links.paths[l]).of(d.source);
        if (type == "file") {
            if (searches_a_line(path))
                out.add({d.row, range, ct::rule_id{1}, ct::severity::error,
                    "link org export cannot resolve: [[file:" +
                        std::string(path) + "]]",
                    "Org export searches a file link's ::option as text, "
                    "not as a line number. Drop the line number, or name "
                    "it in the link's description."});
            continue;
        }
        if (type != "fuzzy" && type != "custom-id")
            continue;
        if (!targets)
            targets = targets_of(d);
        if (resolves(type, path, *targets))
            continue;
        out.add({d.row, range, ct::rule_id{1}, ct::severity::error,
            "link org export cannot resolve: [[" +
                std::string(type == "custom-id" ? "#" : "") +
                search_key(path) + "]]",
            "A link with no type names a heading, a <<target>> or a #+name: "
            "of its own document. Point it at one, use an id: link for "
            "another document, or quote text that only looks like a link, "
            "such as a C++ attribute, with ~...~."});
    }
}

}

const ct::descriptor org_links{
    .name = "org_links",
    .version = 2,
    .summary = "Reports each link whose raw target begins with a colon, and "
        "each link org export cannot resolve within its document.",
    .reads = ct::inputs::every_document(),
    .options = {},
    .rules = rules,
    .enabled_by_default = false,
    .run = ct::document_function<ct::diagnostic_table>{run}};

}
