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
#include "compass.cli/ops/open_reports.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <tuple>
#include "compass.cli/config/org_reader.hpp"
#include "compass.codec/ops/exceptions.hpp"
#include "compass.org/ops/document_fields.hpp"

namespace compass::cli::ops {

namespace {

std::string_view unmarked(std::string_view s) noexcept {
    s = config::trim(s);
    for (const char mark : {'`', '=', '~'})
        if (s.size() >= 2 && s.front() == mark && s.back() == mark)
            return config::trim(s.substr(1, s.size() - 2));
    return s;
}

/**
 * @brief The keyword @p key of the document @p tables of @p source, or
 * nothing when it has none.
 */
std::string_view keyword(std::string_view source,
    const org::types::tables_view& tables, std::string_view key) {
    const auto k = org::ops::find_keyword(tables, key);
    if (k.is_none())
        return {};
    return org::ops::trimmed(source, tables.keywords.values[k]).of(source);
}

/**
 * @brief The fields of the * Status table of a document, by the first
 * cell of each row; empty when it has no such table.
 */
struct status_table {
    std::vector<std::pair<std::string_view, std::string_view>> rows;
    bool found = false;

    [[nodiscard]] std::optional<std::string_view> operator[](
        std::string_view field) const {
        const auto it = std::ranges::find(rows, field,
            &std::pair<std::string_view, std::string_view>::first);
        if (it == rows.end())
            return std::nullopt;
        return it->second;
    }
};

status_table status_of(std::string_view source,
    const org::types::tables_view& tables) {
    const config::org_reader r{source, tables};
    status_table out;
    const auto table = r.table_under("Status");
    if (table.is_none())
        return out;
    out.found = true;
    for (const auto row : r.rows(table, "Field")) {
        const auto c = r.cells(row);
        if (c.size() >= 2)
            out.rows.emplace_back(c[0], c[1]);
    }
    return out;
}

}

std::vector<std::string> names_in(std::string_view cell) {
    constexpr std::string_view separators = ", \t";
    std::vector<std::string> out;
    const auto add = [&out](std::string_view word) {
        word = unmarked(word);
        if (!word.empty() && word != "and")
            out.emplace_back(word);
    };
    std::size_t at = 0;
    while (at < cell.size()) {
        if (cell.substr(at).starts_with("[[")) {
            if (const auto end = cell.find("]]", at);
                end != std::string_view::npos) {
                const auto link = cell.substr(at + 2, end - at - 2);
                const auto split = link.find("][");
                add(split == std::string_view::npos ? link
                                                    : link.substr(split + 2));
                at = end + 2;
                continue;
            }
        }
        if (separators.contains(cell[at])) {
            ++at;
            continue;
        }
        const auto end = std::min({cell.find_first_of(separators, at),
            cell.find("[[", at + 1), cell.size()});
        add(cell.substr(at, end - at));
        at = end;
    }
    return out;
}

bool is_plain_name(std::string_view name) noexcept {
    return !name.empty() &&
        name.find_first_of(" \t`=~*/+[]") == std::string_view::npos;
}

std::vector<std::string> open_keywords(std::string_view todo) {
    std::vector<std::string> words;
    bool bar = false;
    std::size_t at = 0;
    while (at < todo.size()) {
        const auto start = todo.find_first_not_of(" \t", at);
        if (start == std::string_view::npos)
            break;
        const auto end = std::min(todo.find_first_of(" \t", start),
            todo.size());
        const auto word = todo.substr(start, end - start);
        at = end;
        if (word == "|") {
            bar = true;
            break;
        }
        // A keyword may carry its fast-access key and logging, as
        // STARTED(s!); the state is the word before the parenthesis.
        words.emplace_back(word.substr(0, word.find('(')));
    }
    if (!bar && !words.empty())
        words.pop_back();
    return words;
}

namespace {

/**
 * @brief The open states of every #+todo: line of a document, in order:
 * org reads each line as a sequence of its own.
 */
std::vector<std::string> open_states(std::string_view source,
    const org::types::tables_view& tables) {
    std::vector<std::string> out;
    for (std::uint32_t k = 0; k < tables.keywords.size(); ++k) {
        const org::types::keyword_id id{k};
        const auto name = org::ops::name_text(tables,
            tables.keywords.names[id]);
        if (name != "todo" && name != "seq_todo" && name != "typ_todo")
            continue;
        for (auto& w : open_keywords(org::ops::trimmed(source,
                 tables.keywords.values[id]).of(source)))
            if (!std::ranges::contains(out, w))
                out.push_back(std::move(w));
    }
    return out;
}

}

types::open_reports select_open_reports(
    std::span<const types::report_kind> kinds,
    const codec::types::corpus& corpus, std::string_view environment,
    std::string_view owner_prefix, std::chrono::year_month_day today) {
    types::open_reports out;
    out.environment = std::string(environment);
    out.configured = !kinds.empty();
    if (kinds.empty())
        return out;
    for (std::size_t row = 0; row < corpus.size(); ++row) {
        const auto source = corpus.sources[row];
        const auto& tables = corpus.tables[row];
        const auto type = keyword(source, tables, "type");
        const auto kind = std::ranges::find(kinds, type,
            &types::report_kind::type);
        if (kind == kinds.end() || org::ops::is_evidence(source, tables))
            continue;
        const auto path = std::string(corpus.paths[row]);
        const auto status = status_of(source, tables);
        if (!status.found) {
            out.problems.push_back(path + ": no table under * Status; fix: "
                "add the | Field | Value | table its type's contract gives");
            continue;
        }
        const auto state = status["State"];
        if (!state || unmarked(*state).empty()) {
            out.problems.push_back(path + ": * Status has no State; fix: add "
                "| State | <state> | to the table");
            continue;
        }
        const auto open = kind->open.empty()
            ? open_states(source, tables) : kind->open;
        if (open.empty()) {
            out.problems.push_back(path + ": no #+todo: says which states "
                "are open; fix: add #+todo: to the page, or name the open "
                "states in * Open reports of .compass.org");
            continue;
        }
        const auto current = unmarked(*state);
        if (!std::ranges::contains(open, current))
            continue;
        types::open_report r;
        r.path = path;
        r.type = std::string(type);
        r.title = std::string(keyword(source, tables, "title"));
        r.state = std::string(current);
        if (const auto owner = status[kind->owner_field])
            r.owners = names_in(*owner);
        for (const auto& o : r.owners)
            if (!is_plain_name(o))
                out.problems.push_back(path + ": the owner '" + o + "' is "
                    "not an environment's name; fix: write each owner bare, "
                    "separated by commas");
        r.owned = std::ranges::any_of(r.owners,
            [&](const std::string& o) {
                return o == environment || (!owner_prefix.empty() &&
                    environment.size() == owner_prefix.size() + o.size() &&
                    environment.starts_with(owner_prefix) &&
                    environment.ends_with(o));
            });
        if (const auto created = codec::ops::parse_date(
                keyword(source, tables, "created")))
            r.age = static_cast<int>((std::chrono::sys_days(today) -
                std::chrono::sys_days(*created)).count());
        r.surface = kind->surface;
        out.reports.push_back(std::move(r));
    }
    std::ranges::sort(out.reports, {}, [](const types::open_report& r) {
        return std::tuple(!r.owned, -r.age.value_or(-1), r.path);
    });
    std::ranges::sort(out.problems);
    return out;
}

}
