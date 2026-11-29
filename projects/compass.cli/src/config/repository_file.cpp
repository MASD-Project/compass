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
#include "compass.cli/config/repository_file.hpp"
#include "compass.cli/config/org_reader.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <vector>
#include "compass.codec/ops/exceptions.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.org/ops/document_fields.hpp"
#include "compass.org/types/tables.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::cli::config {

namespace {

namespace ot = compass::org::types;
using compass::org::ops::trimmed;

using failure = std::unexpected<std::string>;

/**
 * @brief Reads the document after parsing: knows the text, the tables
 * and the label errors start with.
 */
struct reader : org_reader {
    std::string_view label;

    [[nodiscard]] failure error(std::uint32_t offset,
        std::string_view what, std::string_view fix) const {
        return failure(std::format("{}:{}: {}; fix: {}", label,
            line_of(text, offset), what, fix));
    }

    [[nodiscard]] std::expected<std::optional<types::sourced_path>,
        std::string> path(std::string_view key) const {
        const auto k = compass::org::ops::find_keyword(t, key);
        if (k.is_none())
            return std::nullopt;
        const auto value = trimmed(text, t.keywords.values[k]);
        const auto begin = t.elements.ranges[t.keywords.elements[k]].begin;
        if (value.empty())
            return error(begin, std::format("#+{}: has no path", key),
                std::format("write a path after #+{}:, relative to the "
                            "checkout", key));
        return types::sourced_path{std::string(value.of(text)),
            {types::origin_kind::file, line_of(text, begin)}};
    }

    void exception_row(ot::element_id row,
        codec::types::exception_set& out) const {
        const auto line = line_of(text, t.elements.ranges[row].begin);
        const auto c = cells(row);
        if (c.size() != 6) {
            out.malformed.push_back({std::string(repository_file_name), line,
                std::format("the row has {} cells, not 6; write | path | "
                    "line | rule | expires | approver | reason |",
                    c.size())});
            return;
        }
        codec::ops::add_exception_row(out, repository_file_name, line, {
            .path = verbatim(c[0]), .line = c[1], .rule = verbatim(c[2]),
            .expires = c[3], .approver = c[4], .reason = c[5]});
    }

    [[nodiscard]] std::expected<void, std::string> codec_row(
        ot::element_id row, types::layer& out) const {
        const auto begin = t.elements.ranges[row].begin;
        const auto line = line_of(text, begin);
        const auto c = cells(row);
        if (c.size() != 3)
            return error(begin, std::format("the row has {} cells, not 3",
                c.size()), "write | name | enabled | options |");
        const auto name = std::string(c[0]);
        if (name.empty())
            return error(begin, "the row names no codec",
                "write the codec's name in the first cell");
        const auto previous = std::ranges::find(out.settings, name,
            &types::setting::codec);
        if (previous != out.settings.end())
            return error(begin, std::format("codec '{}' is configured "
                "twice, first on line {}", name, previous->from.line),
                "keep one row per codec");
        if (c[1] != "yes" && c[1] != "no")
            return error(begin, std::format("enabled is '{}'", c[1]),
                "write yes or no");
        const types::origin from{types::origin_kind::file, line};
        out.settings.push_back({name, "enabled",
            c[1] == "yes" ? "true" : "false", from});

        auto rest = c[2];
        while (!(rest = trim(rest)).empty()) {
            const auto space = rest.find_first_of(" \t");
            const auto pair = rest.substr(0, space);
            rest = space == std::string_view::npos ? std::string_view{}
                                                   : rest.substr(space);
            const auto equals = pair.find('=');
            if (equals == std::string_view::npos || equals == 0)
                return error(begin, std::format("option '{}' is not "
                    "key=value", pair), "write each option as key=value, "
                    "separated by spaces");
            const auto key = pair.substr(0, equals);
            if (key == "enabled")
                return error(begin, "enabled is set among the options",
                    "use the enabled column");
            out.settings.push_back({name, std::string(key),
                std::string(pair.substr(equals + 1)), from});
        }
        return {};
    }

    [[nodiscard]] std::expected<void, std::string> report_row(
        ot::element_id row, std::vector<types::report_kind>& out) const {
        const auto begin = t.elements.ranges[row].begin;
        const auto c = cells(row);
        if (c.size() != 4)
            return error(begin, std::format("the * Open reports row has {} "
                "cells, not 4", c.size()), "write | type | owner | open | "
                "surface |");
        types::report_kind k{.type = std::string(verbatim(c[0])),
            .owner_field = std::string(verbatim(c[1])), .open = {},
            .surface = true, .line = line_of(text, begin)};
        if (k.type.empty() || k.owner_field.empty())
            return error(begin, "the row names no type or no owner field",
                "write the #+type: of the reports and the * Status field "
                "that names their owner");
        if (std::ranges::contains(out, k.type, &types::report_kind::type))
            return error(begin, std::format("the type '{}' is in * Open "
                "reports twice", k.type), "keep one row per type");
        auto rest = c[2];
        while (!(rest = trim(rest)).empty()) {
            const auto space = std::min(rest.find_first_of(" \t"),
                rest.size());
            k.open.emplace_back(rest.substr(0, space));
            rest = rest.substr(space);
        }
        if (c[3] != "yes" && c[3] != "no" && !c[3].empty())
            return error(begin, std::format("surface is '{}'", c[3]),
                "write yes, no, or nothing for yes");
        k.surface = c[3] != "no";
        out.push_back(std::move(k));
        return {};
    }
};

}

std::expected<types::layer, std::string> parse_repository_file(
    std::string_view text, std::string_view label) {
    ot::tables tables;
    ingest::org::parse(text, tables);
    const reader r{{text, ot::view(tables)}, label};

    types::layer out;
    auto output = r.path("output");
    if (!output)
        return failure(output.error());
    out.output = *output;
    auto meta = r.path("meta");
    if (!meta)
        return failure(meta.error());
    out.meta = *meta;

    const auto table = r.table_under("Codecs");
    if (table.is_none())
        return failure(std::format("{}: no table under a level-1 heading "
            "\"* Codecs\"; fix: add the heading and a | name | enabled | "
            "options | table under it", label));
    for (const auto row : r.rows(table, "name"))
        if (auto ok = r.codec_row(row, out); !ok)
            return failure(ok.error());
    if (const auto reports = r.table_under("Open reports");
        !reports.is_none())
        for (const auto row : r.rows(reports, "type"))
            if (auto ok = r.report_row(row, out.report_kinds); !ok)
                return failure(ok.error());
    if (const auto k = compass::org::ops::find_keyword(r.t,
            "environment_prefix"); !k.is_none())
        out.environment_prefix = std::string(trimmed(text,
            r.t.keywords.values[k]).of(text));
    if (const auto exceptions = r.table_under("Exceptions");
        !exceptions.is_none())
        for (const auto row : r.rows(exceptions, "path"))
            r.exception_row(row, out.exceptions);
    return out;
}

std::expected<types::layer, std::string> read_repository_file(
    const std::filesystem::path& checkout) {
    const auto path = checkout / repository_file_name;
    std::ifstream is(path, std::ios::binary);
    if (!is) {
        if (!std::filesystem::exists(path))
            return types::layer{};
        return failure(std::format("{}: cannot be read; fix: make it "
            "readable", path.generic_string()));
    }
    const std::string text{std::istreambuf_iterator<char>(is), {}};
    return parse_repository_file(text, repository_file_name);
}

std::expected<std::optional<types::layer>, std::string> read_repository_file(
    const store::io::git_objects& objects,
    const store::types::object_id& commit) {
    const auto text = store::io::read_commit_file(objects, commit,
        repository_file_name);
    if (!text)
        return std::nullopt;
    const auto label = store::ops::to_hex(commit).substr(0, 7) + ":" +
        std::string(repository_file_name);
    return parse_repository_file(*text, label);
}

}
