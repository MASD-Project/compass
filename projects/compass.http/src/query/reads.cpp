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
#include "compass.http/query/reads.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_map>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include "compass.db/query/scope.hpp"
#include "compass.http/query/convert.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.org/types/tables.hpp"

namespace compass::http::query {

namespace {

using db::io::result;
using db::query::statement;

/// The columns of a document_summary of a document d at a placement p.
/**
 * @brief Whether @p field can be read as a Status field: letters, digits,
 * spaces, underscores and dashes. Nothing that a regular expression reads
 * specially, because the field names the expression.
 */
bool safe_field(std::string_view field) {
    if (field.empty() || !(std::isalpha(static_cast<unsigned char>(field[0]))))
        return false;
    return std::ranges::all_of(field, [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return std::isalnum(u) || c == ' ' || c == '_' || c == '-';
    });
}

/// The columns of a document_summary of a document d at a placement p, with
/// the values the requested Status fields hold and whether the requested
/// heading answers, at the end.
std::string summary_columns(std::string_view owner_field,
    std::string_view found_by_field, std::string_view answered_heading) {
    std::string out =
        "coalesce(d.org_id, ''), coalesce(d.title, ''), coalesce(d.type, ''), "
        "coalesce(d.description, ''), p.path, array_to_string(d.tags, E'\\x1f'), "
        "coalesce(d.updated, ''), "
        "coalesce(left(btrim(regexp_replace((SELECT s.text FROM corpus.section s "
        "WHERE s.hash = d.hash AND s.text <> '' ORDER BY s.ord LIMIT 1), "
        "'\\[\\[[^]]*\\]\\[([^]]*)\\]\\]', '\\1', 'g')), 320), ''), "
        "coalesce(d.state, ''), "
        "coalesce(substring(p.path from '(sprint_[0-9]+)'), ''), ";
    if (safe_field(owner_field))
        out += "coalesce(trim(both ' `' from substring(d.source from "
            "'\\| *" + std::string(owner_field) +
            " *\\| *([^|\\n]*)')), '')";
    else
        out += "''";
    out += ", coalesce(d.created, ''), ";
    if (safe_field(found_by_field))
        out += "coalesce(trim(both ' `' from substring(d.source from "
            "'\\| *" + std::string(found_by_field) +
            " *\\| *([^|\\n]*)')), '')";
    else
        out += "''";
    out += ", ";
    if (safe_field(answered_heading))
        out += "EXISTS (SELECT 1 FROM corpus.heading h JOIN corpus.section s "
            "ON s.hash = h.hash AND s.heading_ord = h.ord AND s.text <> '' "
            "WHERE h.hash = d.hash AND lower(h.title) = lower('" +
            std::string(answered_heading) + "'))";
    else
        out += "false";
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

/// The summary of the document whose columns start at @p first.
messages::document_summary summary_at(const result& r, std::size_t row, std::size_t first) {
    messages::document_summary s;
    s.org_id = r.value(row, first);
    s.title = r.value(row, first + 1);
    s.type = r.value(row, first + 2);
    s.description = r.value(row, first + 3);
    s.path = r.value(row, first + 4);
    s.tags = split_units(r.value(row, first + 5));
    s.updated = r.value(row, first + 6);
    s.excerpt = r.value(row, first + 7);
    s.state = r.value(row, first + 8);
    s.sprint = r.value(row, first + 9);
    s.owner = r.value(row, first + 10);
    s.created = r.value(row, first + 11);
    s.found_by = r.value(row, first + 12);
    s.answered = r.value(row, first + 13) == "t";
    return s;
}

template <typename T>
T to_number(std::string_view text) {
    T v{};
    std::from_chars(text.data(), text.data() + text.size(), v);
    return v;
}

std::optional<std::string> optional_text(const result& r, std::size_t row, std::size_t col) {
    if (r.is_null(row, col))
        return std::nullopt;
    return std::string(r.value(row, col));
}

/// The directory of the document at @p path, empty at the root.
std::string parent_directory(std::string_view path) {
    const auto slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string() : std::string(path.substr(0, slash));
}

/**
 * @brief The path from the root of the environment that a file: link
 * written in a document in @p directory, or a proj: link, names; empty when
 * it is absolute or leaves the root. A search option after :: is not part
 * of it.
 */
std::string environment_path(std::string_view type, std::string_view directory,
                             std::string_view path) {
    path = path.substr(0, path.find("::"));
    if (path.starts_with('/') || path.starts_with('~') || path.empty())
        return {};
    std::vector<std::string_view> parts;
    const auto push = [&](std::string_view from) {
        while (!from.empty()) {
            const auto slash = from.find('/');
            const auto part = from.substr(0, slash);
            from = slash == std::string_view::npos ? std::string_view{} : from.substr(slash + 1);
            if (part.empty() || part == ".")
                continue;
            if (part == "..") {
                if (parts.empty())
                    return false;
                parts.pop_back();
            } else {
                parts.push_back(part);
            }
        }
        return true;
    };
    if ((type == "file" && !push(directory)) || !push(path))
        return {};
    std::string out;
    for (const auto part : parts) {
        if (!out.empty())
            out += '/';
        out += part;
    }
    return out;
}

std::string lower_extension(std::string_view path) {
    const auto dot = path.rfind('.');
    if (dot == std::string_view::npos || path.find('/', dot) != std::string_view::npos)
        return {};
    std::string out(path.substr(dot + 1));
    std::ranges::transform(out, out.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    });
    return out;
}

/// The media type of an image at @p path by its extension, empty when it is not one.
std::string media_type(std::string_view path) {
    const auto ext = lower_extension(path);
    if (ext == "png" || ext == "gif" || ext == "webp")
        return "image/" + ext;
    if (ext == "jpg" || ext == "jpeg")
        return "image/jpeg";
    if (ext == "svg")
        return "image/svg+xml";
    return {};
}

std::optional<std::filesystem::path> checkout_root(db::io::connection& c,
                                                   const std::string& environment_id) {
    const auto r = c.exec("SELECT root FROM corpus.environment WHERE id = $1::bigint",
                          {environment_id});
    if (r.rows() == 0 || r.is_null(0, 0) || r.value(0, 0).empty())
        return std::nullopt;
    return std::filesystem::path(std::string(r.value(0, 0)));
}

struct checkout_image final {
    std::filesystem::path file;
    std::string media_type;
};

bool inside_checkout_outside_git(const std::filesystem::path& base,
                                 const std::filesystem::path& file) {
    const auto [outside, inside] = std::ranges::mismatch(base, file);
    return outside == base.end() && std::find(inside, file.end(), ".git") == file.end();
}

std::optional<checkout_image> image_file(const std::filesystem::path& root,
                                         const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto base = fs::canonical(root, ec);
    if (ec)
        return std::nullopt;
    const auto file = fs::canonical(base / path, ec);
    if (ec)
        return std::nullopt;
    if (!inside_checkout_outside_git(base, file))
        return std::nullopt;
    auto type = media_type(file.filename().string());
    if (type.empty() || !fs::is_regular_file(file, ec) || ec)
        return std::nullopt;
    const auto size = fs::file_size(file, ec);
    if (ec || size > max_image_bytes)
        return std::nullopt;
    return checkout_image{file, std::move(type)};
}

std::string path_segment(std::string_view text) {
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string out;
    for (const auto c : text) {
        const auto b = static_cast<unsigned char>(c);
        if ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') ||
            b == '-' || b == '.' || b == '_' || b == '~') {
            out += c;
        } else {
            out += '%';
            out += hex[b >> 4U];
            out += hex[b & 0x0FU];
        }
    }
    return out;
}

/**
 * @brief The holder of each :ID: the links of the document @p hash name:
 * the first document by path in the environment @p environment_id that has
 * it as its own :ID: or a heading's, found by the :ID: indexes.
 */
std::unordered_map<std::string, link_holder> link_holders(db::io::connection& c,
                                                          const db::types::view_filter& v,
                                                          const std::string& hash,
                                                          const std::string& environment_id) {
    std::unordered_map<std::string, link_holder> out;
    const auto holders = c.exec(R"sql(
WITH target AS (
    SELECT DISTINCT l.target_id FROM corpus.link l
    WHERE l.hash = decode($1, 'hex') AND l.target_id IS NOT NULL),
holder AS (
    SELECT t.target_id, d.hash, '' AS anchor FROM target t
    JOIN corpus.document d ON d.org_id = t.target_id
    UNION
    SELECT t.target_id, h.hash, h.anchor FROM target t
    JOIN corpus.heading h ON h.org_id = t.target_id)
SELECT DISTINCT ON (ho.target_id) ho.target_id, d.org_id, coalesce(d.title, ''), ho.anchor,
       ()sql" + v.condition + R"sql()
FROM holder ho
JOIN corpus.document d ON d.hash = ho.hash AND d.org_id IS NOT NULL
JOIN corpus.placement p ON p.hash = d.hash AND p.environment = $2::bigint
ORDER BY ho.target_id, p.path, ho.anchor
)sql", {hash, environment_id});
    for (std::size_t row = 0; row < holders.rows(); ++row)
        out.emplace(holders.value(row, 0),
                    link_holder{std::string(holders.value(row, 1)),
                                std::string(holders.value(row, 2)),
                                std::string(holders.value(row, 3)),
                                holders.value(row, 4) == "t"});
    return out;
}

/**
 * @brief The bytes of @p hex, as PostgreSQL's encode(..., 'hex') writes them.
 */
std::string from_hex(std::string_view hex) {
    const auto digit = [](char ch) { return ch <= '9' ? ch - '0' : ch - 'a' + 10; };
    std::string out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out += static_cast<char>((digit(hex[i]) << 4) | digit(hex[i + 1]));
    return out;
}

namespace ot = compass::org::types;

/// About how many bytes of the paragraph around a backlink its excerpt keeps.
constexpr std::size_t excerpt_bytes = 600;

bool blank(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/**
 * @brief Where an excerpt cut at @p at may start: after the next blank before
 * @p limit, and after the link it would otherwise start inside.
 */
std::size_t start_after(std::string_view s, std::size_t at, std::size_t limit) {
    while (at < limit && !blank(s[at]))
        ++at;
    while (at < limit && blank(s[at]))
        ++at;
    const auto open = s.rfind("[[", at);
    const auto close = s.rfind("]]", at);
    if (open != std::string_view::npos && (close == std::string_view::npos || close < open)) {
        const auto end = s.find("]]", at);
        if (end != std::string_view::npos && end + 2 <= limit)
            at = end + 2;
    }
    return at;
}

/**
 * @brief Where an excerpt cut at @p at may end: at the last blank after
 * @p limit, and before the link it would otherwise end inside.
 */
std::size_t end_before(std::string_view s, std::size_t at, std::size_t limit) {
    while (at > limit && !blank(s[at - 1]))
        --at;
    while (at > limit && blank(s[at - 1]))
        --at;
    const auto open = s.rfind("[[", at == 0 ? 0 : at - 1);
    if (open != std::string_view::npos && open >= limit) {
        const auto close = s.find("]]", open);
        if (close == std::string_view::npos || close + 2 > at)
            at = open;
    }
    return at;
}

/**
 * @brief Where the text of the line at @p lo starts once a heading's stars or
 * a keyword's name are left out, so the excerpt is drawn as plain text; never
 * past @p link, where the link starts.
 */
std::size_t line_text(std::string_view s, std::size_t lo, std::size_t link) {
    auto at = lo;
    if (s.substr(lo, 2) == "#+") {
        const auto colon = s.find(':', lo);
        if (colon != std::string_view::npos && colon < link)
            at = colon + 1;
    } else {
        while (at < link && s[at] == '*')
            ++at;
        if (at == lo || at == link || !blank(s[at]))
            return lo;
    }
    while (at < link && blank(s[at]))
        ++at;
    return at;
}

/**
 * @brief The org of the paragraph or table row that holds the link at
 * @p link, else of its line, cut to about excerpt_bytes around the link.
 */
std::string excerpt_of(std::string_view source, const ot::tables_view& t, ot::source_range link) {
    std::optional<ot::element_id> holder;
    for (std::uint32_t e = 0; e < t.elements.size(); ++e) {
        const ot::element_id id{e};
        const auto r = t.elements.ranges[id];
        if (r.begin > link.begin)
            break;
        if (link.begin < r.end)
            holder = id;
    }
    const auto kind = holder ? std::optional(t.elements.kinds[*holder]) : std::nullopt;
    const bool row = kind == ot::element_kind::table_row;
    std::size_t lo = 0;
    std::size_t hi = 0;
    if (row || kind == ot::element_kind::paragraph) {
        lo = t.elements.ranges[*holder].begin;
        hi = t.elements.ranges[*holder].end;
    } else {
        const auto line = source.rfind('\n', link.begin == 0 ? 0 : link.begin - 1);
        lo = line == std::string_view::npos || link.begin == 0 ? 0 : line + 1;
        hi = std::min(source.find('\n', link.end), source.size());
    }
    while (hi > lo && blank(source[hi - 1]))
        --hi;
    while (lo < hi && blank(source[lo]))
        ++lo;
    if (!row && kind != ot::element_kind::paragraph)
        lo = line_text(source, lo, link.begin);
    std::string before;
    std::string after;
    if (hi - lo > excerpt_bytes) {
        const std::size_t room = (excerpt_bytes - std::min<std::size_t>(link.size(), excerpt_bytes)) / 2;
        if (link.begin > lo + room) {
            lo = start_after(source, link.begin - room, link.begin);
            before = row ? "| … " : "… ";
        }
        if (link.end + room < hi) {
            hi = end_before(source, link.end + room, link.end);
            after = row ? " … |" : " …";
        }
    }
    return before + std::string(source.substr(lo, hi - lo)) + after;
}

struct outline_heading {
    int level = 0;
    messages::backlink_heading heading;
};

/// The headings from the top down to heading @p at of @p outline.
std::vector<messages::backlink_heading> heading_path(
    const std::vector<outline_heading>& outline, std::size_t at) {
    std::vector<messages::backlink_heading> out;
    if (at >= outline.size())
        return out;
    auto level = outline[at].level;
    out.push_back(outline[at].heading);
    for (auto h = at; h-- > 0;) {
        if (outline[h].level < level) {
            level = outline[h].level;
            out.push_back(outline[h].heading);
        }
    }
    std::ranges::reverse(out);
    return out;
}

/// The bytes of link @p l, without the blanks after it.
ot::source_range link_range(const ot::tables_view& t, ot::link_id l) {
    const auto o = t.links.objects[l];
    auto r = t.objects.ranges[o];
    r.end -= std::min<std::uint32_t>(t.objects.post_blanks[o], r.size());
    return r;
}

std::string utc(std::string_view column) {
    return "coalesce(to_char(" + std::string(column) +
        " AT TIME ZONE 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'), '')";
}

}

std::string sees_document(const db::types::view_filter& v, std::string_view environment,
                          std::string_view id) {
    return "EXISTS (SELECT 1 FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n"
        "    WHERE p.environment = " + std::string(environment) + "::bigint AND d.org_id = " +
        std::string(id) + " AND (" + v.condition + "))";
}

messages::list_documents_response list_documents(db::io::connection& c,
                                                 const db::types::view_filter& v,
                                                 const messages::list_documents_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    statement s;
    s.sql = "WITH listed AS (\nSELECT " + summary_columns(r.owner_field.value_or(""),
            r.found_by_field.value_or(""), r.answered_heading.value_or("")) +
        "\nFROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n";
    db::query::where_documents(s, e.id, v, to_db(r.filter));
    s.sql += ")\nSELECT (SELECT count(*) FROM listed), listed.* FROM listed\n"
        "ORDER BY 6 LIMIT " + s.bind(std::to_string(r.limit)) + "::bigint OFFSET " +
        s.bind(std::to_string(r.offset)) + "::bigint";
    const auto rows = c.exec(s.sql, s.parameters);
    messages::list_documents_response out;
    out.synced_at = e.synced_at;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        out.total = to_number<std::uint64_t>(rows.value(row, 0));
        out.documents.push_back(summary_at(rows, row, 1));
    }
    if (rows.rows() == 0 && r.offset > 0) {
        statement count;
        count.sql = "SELECT count(*) FROM corpus.placement p "
            "JOIN corpus.document d ON d.hash = p.hash\n";
        db::query::where_documents(count, e.id, v, to_db(r.filter));
        out.total = to_number<std::uint64_t>(c.exec(count.sql, count.parameters).value(0, 0));
    }
    return out;
}

std::optional<document_source> read_document(db::io::connection& c,
                                             const db::types::view_filter& v,
                                             const messages::get_document_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    statement s;
    s.sql = "SELECT " + summary_columns({}, {}, {}) + ", d.source, encode(d.hash, 'hex')\n"
        "FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n";
    db::query::where_documents(s, e.id, v, {});
    s.sql += "  AND d.org_id = " + s.bind(r.id) + "\nORDER BY p.path LIMIT 1";
    const auto found = c.exec(s.sql, s.parameters);
    if (found.rows() == 0)
        return std::nullopt;
    document_source out;
    out.summary = summary_at(found, 0, 0);
    out.source = found.value(0, 14);
    out.hash = found.value(0, 15);
    out.synced_at = e.synced_at;
    out.environment_id = e.id;

    out.holders = link_holders(c, v, out.hash, e.id);
    return out;
}

document_references references(db::io::connection& c, const db::types::view_filter& v,
                               const std::string& environment, const document_source& d) {
    document_references out;
    const auto headings = c.exec(
        "SELECT anchor FROM corpus.heading WHERE hash = decode($1, 'hex') ORDER BY ord",
        {d.hash});
    for (std::size_t row = 0; row < headings.rows(); ++row)
        out.anchors.emplace_back(headings.value(row, 0));

    const auto root = checkout_root(c, d.environment_id);
    const auto directory = parent_directory(d.summary.path);
    const auto rows = c.exec("SELECT ord, type, path, coalesce(target_id, path) FROM corpus.link\n"
        "WHERE hash = decode($1, 'hex') AND type IN ('id', 'file', 'proj') ORDER BY ord",
        {d.hash});
    std::unordered_set<std::string> written;
    std::vector<std::pair<std::size_t, std::string>> by_path;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        const std::string type(rows.value(row, 1));
        const std::string path(rows.value(row, 2));
        auto w = type + ":" + path;
        if (!written.insert(w).second)
            continue;
        if (type == "id") {
            messages::document_link l;
            l.written = std::move(w);
            const auto it = d.holders.find(std::string(rows.value(row, 3)));
            if (it != d.holders.end() && it->second.visible)
                l.target = messages::link_target{it->second.org_id, it->second.anchor,
                                                 it->second.title};
            out.links.push_back(std::move(l));
            continue;
        }
        const auto resolved = environment_path(type, directory, path);
        if (!media_type(path.substr(0, path.find("::"))).empty()) {
            messages::document_image i;
            i.written = std::move(w);
            if (root && image_file(*root, resolved))
                i.address = "/v1/" + path_segment(environment) + "/documents/" +
                    path_segment(d.summary.org_id) + "/images/" + std::string(rows.value(row, 0));
            out.images.push_back(std::move(i));
            continue;
        }
        messages::document_link l;
        l.written = std::move(w);
        out.links.push_back(std::move(l));
        if (!resolved.empty())
            by_path.emplace_back(out.links.size() - 1, resolved);
    }
    if (by_path.empty())
        return out;

    std::string paths;
    for (const auto& [_, path] : by_path) {
        if (!paths.empty())
            paths += '\x1f';
        paths += path;
    }
    const auto placed = c.exec("SELECT p.path, d.org_id, coalesce(d.title, ''), (" +
        v.condition + ")\n"
        "FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n"
        "WHERE p.environment = $1::bigint AND d.org_id IS NOT NULL\n"
        "  AND p.path = ANY(string_to_array($2, E'\\x1f'))",
        {d.environment_id, paths});
    std::unordered_map<std::string, messages::link_target> visible;
    for (std::size_t row = 0; row < placed.rows(); ++row)
        if (placed.value(row, 3) == "t")
            visible.emplace(placed.value(row, 0),
                            messages::link_target{std::string(placed.value(row, 1)), "",
                                                  std::string(placed.value(row, 2))});
    for (const auto& [at, path] : by_path)
        if (const auto it = visible.find(path); it != visible.end())
            out.links[at].target = it->second;
    return out;
}

std::optional<messages::get_image_response> read_image(db::io::connection& c,
                                                       const db::types::view_filter& v,
                                                       const messages::get_image_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    statement s;
    s.sql = "SELECT p.path, l.type, l.path\n"
        "FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n"
        "JOIN corpus.link l ON l.hash = d.hash AND l.ord = " +
        s.bind(std::to_string(r.link)) + "::integer\n";
    db::query::where_documents(s, e.id, v, {});
    s.sql += "  AND d.org_id = " + s.bind(r.id) + "\nORDER BY p.path LIMIT 1";
    const auto found = c.exec(s.sql, s.parameters);
    if (found.rows() == 0)
        return std::nullopt;
    const std::string type(found.value(0, 1));
    if (type != "file" && type != "proj")
        return std::nullopt;
    const auto resolved = environment_path(type, parent_directory(found.value(0, 0)),
                                           found.value(0, 2));
    const auto root = checkout_root(c, e.id);
    if (!root)
        return std::nullopt;
    const auto file = image_file(*root, resolved);
    if (!file)
        return std::nullopt;
    std::ifstream in(file->file, std::ios::binary);
    messages::get_image_response out;
    out.media_type = file->media_type;
    out.bytes.bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (!in.good() && !in.eof())
        return std::nullopt;
    return out;
}

std::optional<messages::backlinks_response> backlinks(db::io::connection& c,
                                                      const db::types::view_filter& v,
                                                      const messages::backlinks_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    statement target;
    target.sql = "SELECT 1 FROM corpus.placement p JOIN corpus.document d ON d.hash = p.hash\n";
    db::query::where_documents(target, e.id, v, {});
    target.sql += "  AND d.org_id = " + target.bind(r.id) + " LIMIT 1";
    if (c.exec(target.sql, target.parameters).rows() == 0)
        return std::nullopt;

    statement s;
    s.sql = "SELECT " + summary_columns({}, {}, {}) + ", coalesce(h.anchor, ''),\n"
        "       CASE WHEN l.text <> '' THEN l.text ELSE l.path END,\n"
        "       encode(l.hash, 'hex'), l.ord, coalesce(l.heading_ord, -1), l.path\n"
        "FROM corpus.link l\n"
        "JOIN corpus.placement p ON p.hash = l.hash\n"
        "JOIN corpus.document d ON d.hash = l.hash\n"
        "LEFT JOIN corpus.heading h ON h.hash = l.hash AND h.ord = l.heading_ord\n";
    db::query::where_documents(s, e.id, v, {});
    s.sql += "  AND l.target_id = " + s.bind(r.id) + "\nORDER BY p.path, l.ord";
    const auto rows = c.exec(s.sql, s.parameters);

    statement holders;
    std::unordered_set<std::string> hashes;
    for (std::size_t row = 0; row < rows.rows(); ++row)
        hashes.emplace(rows.value(row, 16));
    std::string in;
    for (const auto& hash : hashes)
        in += (in.empty() ? "decode(" : ", decode(") + holders.bind(hash) + ", 'hex')";
    std::unordered_map<std::string, std::string> sources;
    std::unordered_map<std::string, std::vector<outline_heading>> outlines;
    if (!hashes.empty()) {
        const auto texts = c.exec("SELECT encode(hash, 'hex'), source FROM corpus.document\n"
            "WHERE hash IN (" + in + ")", holders.parameters);
        for (std::size_t row = 0; row < texts.rows(); ++row)
            sources.emplace(texts.value(row, 0), texts.value(row, 1));
        const auto headings = c.exec("SELECT encode(hash, 'hex'), level, title, anchor\n"
            "FROM corpus.heading WHERE hash IN (" + in + ") ORDER BY hash, ord",
            holders.parameters);
        for (std::size_t row = 0; row < headings.rows(); ++row)
            outlines[std::string(headings.value(row, 0))].push_back(
                {to_number<int>(headings.value(row, 1)),
                 {std::string(headings.value(row, 2)), std::string(headings.value(row, 3))}});
    }

    messages::backlinks_response out;
    out.synced_at = e.synced_at;
    std::string parsed;
    std::string_view source;
    ot::tables tables;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        messages::backlink b;
        b.document = summary_at(rows, row, 0);
        b.anchor = rows.value(row, 14);
        b.text = rows.value(row, 15);
        const std::string hash(rows.value(row, 16));
        if (hash != parsed) {
            parsed = hash;
            source = sources[hash];
            tables = {};
            compass::ingest::org::parse(source, tables);
        }
        const auto heading = to_number<int>(rows.value(row, 18));
        if (heading >= 0)
            b.headings = heading_path(outlines[hash], static_cast<std::size_t>(heading));
        const auto t = ot::view(tables);
        const auto ord = to_number<std::uint32_t>(rows.value(row, 17));
        if (ord < t.links.size() &&
            t.links.paths[ot::link_id{ord}].of(source) == rows.value(row, 19))
            b.excerpt = excerpt_of(source, t, link_range(t, ot::link_id{ord}));
        out.backlinks.push_back(std::move(b));
    }
    return out;
}

messages::list_environments_response list_environments(db::io::connection& c,
                                                       const db::types::view_filter& v) {
    const auto rows = c.exec("SELECT e.name, e.kind, " + utc("e.synced_at") + ", count(*)\n"
        "FROM corpus.environment e\n"
        "JOIN corpus.placement p ON p.environment = e.id\n"
        "JOIN corpus.document d ON d.hash = p.hash\n"
        "WHERE (" + v.condition + ")\n"
        "GROUP BY e.id, e.name, e.kind, e.synced_at ORDER BY e.name");
    messages::list_environments_response out;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        messages::environment_summary s;
        s.name = rows.value(row, 0);
        assign_text(s.kind, rows.value(row, 1));
        s.synced_at = rows.value(row, 2);
        s.documents = to_number<std::uint64_t>(rows.value(row, 3));
        out.environments.push_back(std::move(s));
    }
    return out;
}

std::optional<messages::get_run_response> get_run(db::io::connection& c,
                                                  const db::types::view_filter& v,
                                                  const messages::get_run_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    const auto id = std::to_string(r.run);
    const auto run = c.exec("SELECT r.id, r.campaign, r.scenario_id, r.tester, "
        "encode(r.definition, 'hex'), " + utc("r.started_at") + ", " +
        utc("r.finished_at") + ", r.outcome\n"
        "FROM activity.run r JOIN activity.campaign ca ON ca.id = r.campaign\n"
        "WHERE r.id = $1::bigint AND ca.environment = $2\n"
        "  AND " + sees_document(v, "$3", "r.scenario_id"), {id, r.environment, e.id});
    if (run.rows() == 0)
        return std::nullopt;
    messages::get_run_response out;
    out.id = to_number<std::int64_t>(run.value(0, 0));
    out.campaign = to_number<std::int64_t>(run.value(0, 1));
    out.scenario_id = run.value(0, 2);
    out.tester = run.value(0, 3);
    out.definition = run.value(0, 4);
    out.started_at = run.value(0, 5);
    if (!run.is_null(0, 7)) {
        messages::run_finish f;
        f.at = run.value(0, 6);
        assign_text(f.outcome, run.value(0, 7));
        out.finished = std::move(f);
    }
    const auto steps = c.exec(R"sql(
SELECT st.ord, st.title, st.body, sr.outcome, sr.notes
FROM activity.run r
JOIN test.step st ON st.hash = r.scenario_hash
LEFT JOIN activity.step_result sr ON sr.run = r.id AND sr.step_ord = st.ord
WHERE r.id = $1::bigint
ORDER BY st.ord
)sql", {id});
    for (std::size_t row = 0; row < steps.rows(); ++row) {
        messages::step_result s;
        s.ord = to_number<std::int32_t>(steps.value(row, 0));
        s.title = steps.value(row, 1);
        s.body = steps.value(row, 2);
        if (!steps.is_null(row, 3)) {
            s.outcome.emplace();
            assign_text(*s.outcome, steps.value(row, 3));
        }
        s.notes = optional_text(steps, row, 4);
        out.steps.push_back(std::move(s));
    }
    const auto shots = c.exec(R"sql(
SELECT at.id, at.step_ord, a.media_type, at.caption, encode(a.hash, 'hex')
FROM activity.attached at JOIN activity.attachment a ON a.hash = at.attachment
WHERE at.run = $1::bigint
ORDER BY at.id
)sql", {id});
    for (std::size_t row = 0; row < shots.rows(); ++row) {
        messages::run_attachment a;
        a.attached = to_number<std::int64_t>(shots.value(row, 0));
        if (!shots.is_null(row, 1))
            a.step_ord = to_number<std::int32_t>(shots.value(row, 1));
        a.media_type = shots.value(row, 2);
        a.caption = optional_text(shots, row, 3);
        a.attachment = shots.value(row, 4);
        a.address = "/v1/" + path_segment(r.environment) + "/attachments/" +
            std::to_string(a.attached);
        out.attachments.push_back(std::move(a));
    }
    return out;
}

std::optional<messages::get_attachment_response> get_attachment(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_attachment_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    const auto found = c.exec(R"sql(
SELECT a.media_type, at.caption, encode(a.bytes, 'hex')
FROM activity.attached at
JOIN activity.attachment a ON a.hash = at.attachment
LEFT JOIN activity.run ru ON ru.id = at.run
LEFT JOIN activity.note n ON n.id = at.note
JOIN activity.campaign ca ON ca.id = coalesce(ru.campaign, n.campaign)
WHERE at.id = $1::bigint AND ca.environment = $2
  AND CASE WHEN ru.id IS NOT NULL THEN )sql" + sees_document(v, "$3", "ru.scenario_id") +
        "\n      ELSE " + sees_document(v, "$3", "ca.story_id") +
        " AND (n.scenario_id IS NULL OR " + sees_document(v, "$3", "n.scenario_id") +
        ") END", {std::to_string(r.attached), r.environment, e.id});
    if (found.rows() == 0)
        return std::nullopt;
    messages::get_attachment_response out;
    out.media_type = found.value(0, 0);
    out.caption = optional_text(found, 0, 1);
    out.bytes.bytes = from_hex(found.value(0, 2));
    return out;
}

std::optional<messages::get_scenario_response> get_scenario(
    db::io::connection& c, const db::types::view_filter& v,
    const messages::get_scenario_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    const auto scenario = c.exec(R"sql(
SELECT s.org_id, coalesce(s.title, ''), p.path, coalesce(s.story_id, ''),
       coalesce(s.task_id, ''), coalesce(s.target, ''),
       (SELECT count(*) FROM test.step st WHERE st.hash = s.hash),
       coalesce((SELECT d.title FROM corpus.placement sp
                 JOIN corpus.document d ON d.hash = sp.hash
                 WHERE sp.environment = $1::bigint AND d.org_id = s.story_id
                   AND ()sql" + v.condition + R"sql()
                 ORDER BY sp.path LIMIT 1), ''),
       encode(s.definition, 'hex')
FROM test.scenario s
JOIN corpus.placement p ON p.hash = s.hash AND p.environment = $1::bigint
JOIN corpus.document d ON d.hash = s.hash
WHERE s.org_id = $2 AND ()sql" + v.condition + R"sql()
ORDER BY p.path LIMIT 1
)sql", {e.id, r.id});
    if (scenario.rows() == 0)
        return std::nullopt;
    messages::get_scenario_response out;
    out.org_id = scenario.value(0, 0);
    out.title = scenario.value(0, 1);
    out.path = scenario.value(0, 2);
    out.story_id = scenario.value(0, 3);
    out.task_id = scenario.value(0, 4);
    out.target = scenario.value(0, 5);
    out.steps = to_number<std::uint64_t>(scenario.value(0, 6));
    out.story_title = scenario.value(0, 7);
    out.synced_at = e.synced_at;
    const std::string definition(scenario.value(0, 8));

    const auto campaign = c.exec(R"sql(
SELECT ca.id, (SELECT count(*) FROM activity.note n
               WHERE n.campaign = ca.id AND n.scenario_id = $3 AND n.state = 'open')
FROM activity.campaign ca WHERE ca.environment = $1 AND ca.story_id = $2
)sql", {r.environment, out.story_id, out.org_id});
    if (campaign.rows() != 0) {
        out.campaign = to_number<std::int64_t>(campaign.value(0, 0));
        out.open_notes = to_number<std::uint64_t>(campaign.value(0, 1));
    }

    const auto runs = c.exec("SELECT r.id, r.tester, " + utc("r.started_at") + ", " +
        utc("r.finished_at") + R"sql(, r.outcome, encode(r.definition, 'hex') = $3,
       r.id = (SELECT l.id FROM activity.run l
               JOIN activity.campaign lc ON lc.id = l.campaign
               WHERE lc.environment = $1 AND l.scenario_id = $2 AND l.outcome IS NOT NULL
               ORDER BY l.finished_at DESC, l.id DESC LIMIT 1)
FROM activity.run r JOIN activity.campaign ca ON ca.id = r.campaign
WHERE ca.environment = $1 AND r.scenario_id = $2
ORDER BY r.started_at DESC, r.id DESC
)sql", {r.environment, out.org_id, definition});
    std::optional<std::size_t> latest;
    for (std::size_t row = 0; row < runs.rows(); ++row) {
        messages::scenario_run run;
        run.id = to_number<std::int64_t>(runs.value(row, 0));
        run.tester = runs.value(row, 1);
        run.started_at = runs.value(row, 2);
        if (!runs.is_null(row, 4)) {
            messages::run_finish f;
            f.at = runs.value(row, 3);
            assign_text(f.outcome, runs.value(row, 4));
            run.finished = std::move(f);
        }
        run.current_definition = runs.value(row, 5) == "t";
        if (runs.value(row, 6) == "t")
            latest = out.runs.size();
        out.runs.push_back(std::move(run));
    }
    using enum messages::scenario_state;
    if (!latest)
        out.state = untested;
    else if (const auto& run = out.runs[*latest];
             run.finished->outcome != messages::run_outcome::passed)
        out.state = failed;
    else
        out.state = run.current_definition ? passed : changed;
    return out;
}

std::optional<messages::list_notes_response> list_notes(db::io::connection& c,
                                                        const db::types::view_filter& v,
                                                        const messages::list_notes_request& r) {
    const auto e = db::query::find_environment(c, r.environment);
    const auto id = std::to_string(r.campaign);
    if (c.exec("SELECT 1 FROM activity.campaign ca\n"
               "WHERE ca.id = $1::bigint AND ca.environment = $2\n"
               "  AND " + sees_document(v, "$3", "ca.story_id"),
               {id, r.environment, e.id})
            .rows() == 0)
        return std::nullopt;
    const auto rows = c.exec("SELECT n.id, n.scenario_id, n.step_ord, n.kind, n.text, "
        "n.author, " + utc("n.created_at") + ", n.addressed_by, " + utc("n.addressed_at") +
        ", n.reply\nFROM activity.note n WHERE n.campaign = $1::bigint\n"
        "  AND (n.scenario_id IS NULL OR " + sees_document(v, "$2", "n.scenario_id") +
        ")\nORDER BY n.id", {id, e.id});
    messages::list_notes_response out;
    for (std::size_t row = 0; row < rows.rows(); ++row) {
        messages::campaign_note n;
        n.id = to_number<std::int64_t>(rows.value(row, 0));
        n.scenario_id = optional_text(rows, row, 1);
        if (!rows.is_null(row, 2))
            n.step_ord = to_number<std::int32_t>(rows.value(row, 2));
        n.kind = rows.value(row, 3);
        n.text = rows.value(row, 4);
        n.author = rows.value(row, 5);
        n.created_at = rows.value(row, 6);
        if (!rows.is_null(row, 7)) {
            messages::note_address a;
            a.by = rows.value(row, 7);
            a.at = rows.value(row, 8);
            a.reply = optional_text(rows, row, 9);
            n.addressed = std::move(a);
        }
        out.notes.push_back(std::move(n));
    }
    return out;
}

}
