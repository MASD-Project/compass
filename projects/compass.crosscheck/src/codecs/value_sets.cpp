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
#include "compass.crosscheck/codecs/value_sets.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "compass.codec/ops/data_tables.hpp"
#include "compass.codec/types/corpus_view.hpp"
#include "compass.cpp/ops/report.hpp"
#include "compass.cpp/ops/text.hpp"
#include "compass.crosscheck/ops/value_sets.hpp"
#include "compass.platform/text/decoding.hpp"
#include "compass.platform/text/regex.hpp"

namespace compass::crosscheck::codecs {

namespace {

namespace ct = compass::codec::types;
namespace co = compass::cpp::ops;
namespace pt = compass::platform::text;
namespace vs = compass::crosscheck::ops::value_sets;
namespace cops = compass::codec::ops;

constexpr std::string_view data_fix = "Give the tables the message names.";
constexpr std::string_view storage_fix = "Name each role's entity in the "
    "table, and give that entity one model under a modeling/ directory.";

void write(const ct::corpus_view& v, ct::file_output& out) {
    const auto data = vs::read_tables(v, "ore_value_sets");
    const auto names = data.and_then([&](const auto& d) {
        return vs::read_storage(v, d, "ore_value_sets");
    });
    if (!names) {
        const auto& why = names.error();
        const auto fix = data ? storage_fix : data_fix;
        co::refuse(out, vs::terms_path, why.message, fix);
        co::report(out.refusals, why.path, 0, 0, "the value set seed, with "
            "the element map, is not generated: " + why.message, fix);
        return;
    }
    const auto r = vs::evaluate(v, *data);
    vs::write_convention_kind_terms(v, r.terms ? r.terms
        : ops::convention_terms(v, *data), *names, out);
    const auto seed = names->seed_path(vs::role::value_set);
    if (r.stopped || !r.problems.empty()) {
        co::refuse(out, seed, "the value set curation does not resolve",
            "Correct what parameter_value_sets reports.");
        return;
    }
    out.files.add(seed, vs::render_seed(r.data, *names));
    const auto map = names->seed_path(vs::role::vocabulary);
    if (!r.rows || !r.columns) {
        co::refuse(out, map, "the element map cannot be built",
            "Correct what parameter_value_sets reports.");
        return;
    }
    out.files.add(names->seed_path(vs::role::element_map_column),
        vs::render_columns(*r.columns, *names));
    out.files.add(map, vs::render_map(*r.rows, *names));
}

constexpr std::array<ct::rule, 12> rules{{
    {"unresolved", "The value set curation resolves: every file reads, and "
        "no generator stops on it."},
    {"unlinked_parameter", "Every parameter a screen draws names a value "
        "set, by a curated link."},
    {"clash", "A convention, curve or engine run settings set or link does "
        "not restate one another source holds, and names a set that exists."},
    {"unknown_set", "Every link names a set the curation states."},
    {"unnamed_set", "Every set is named by a link, or generated for a leaf."},
    {"impossible_set", "A set states only a rule its own kind can hold."},
    {"unruled_leaf", "Every leaf of the element map names an authority for "
        "its rule, beyond the count the Unread leaves allowed table "
        "permits."},
    {"override_column", "No pair setting table, model or reader states a "
        "per-pair control the value set states."},
    {"value_check", "No engine settings part states a value as a column "
        "check."},
    {"missing_file", "Every file the override rules guard exists."},
    {"unreadable", "Every table the value sets are resolved with is there "
        "and reads, and every entity it names has one model."},
    co::unconfigured_rule}};

std::uint32_t rule_of(std::string_view name) {
    for (std::uint32_t k = 0; k < rules.size(); ++k)
        if (rules[k].name == name)
            return k;
    return 0;
}

constexpr std::array<std::string_view, 2> guarded_columns{"path", "column"};
constexpr std::array<std::string_view, 1> unchecked_columns{"path"};
constexpr std::array<std::string_view, 2> reads_columns{"path", "pattern"};

/**
 * @brief The tables of the check document that state the override rules
 * check_parameter_value_sets.py kept as literals. Each is optional: a
 * table that is not there states no rule.
 */
constexpr std::array<cops::table_need, 3> override_tables{{
    {"Guarded override columns", guarded_columns},
    {"Files without value checks", unchecked_columns},
    {"Retired override reads", reads_columns}}};

/**
 * @brief A file guarded against a per-pair override, and the columns it
 * must not state, in the order the table states them.
 */
struct guarded {
    std::string path;
    std::vector<std::string> columns;
};

/**
 * @brief A file that must not read a retired pair setting, and the
 * pattern that finds a read.
 */
struct retired_read {
    std::string path;
    std::string pattern;
    std::shared_ptr<const pt::regex> compiled;
};

/**
 * @brief The override rules, from the tables of override_tables; set
 * names which of the tables are there.
 */
struct override_config {
    std::vector<guarded> guarded_files;
    std::vector<std::string> no_value_checks;
    std::vector<retired_read> reads;
    std::array<co::path_setting, 3> set{{{override_tables[0].name},
        {override_tables[1].name}, {override_tables[2].name}}};
    std::string source;
};

/**
 * @brief The override rules the data option of @p v states, reporting to
 * @p out each table that lacks a column and each pattern that does not
 * compile; neither states a rule.
 */
override_config override_config_of(const ct::corpus_view& v,
    ct::diagnostic_table& out) {
    override_config c;
    const auto decoded = cops::decode_data_tables(v.option(cops::data_option));
    c.source = decoded ? decoded->source
                       : "compass/checks/parameter_value_sets.org";
    if (!decoded)
        return c;
    const auto wrong = [&](std::uint32_t line, const std::string& what) {
        co::report(out, c.source, 0, rule_of("unreadable"), c.source + ":" +
            std::to_string(line) + ": " + what, data_fix);
    };
    std::array<const cops::data_table*, 3> tables{};
    for (std::size_t k = 0; k < override_tables.size(); ++k) {
        const auto* t = decoded->find(override_tables[k].name);
        if (t == nullptr)
            continue;
        c.set[k].set = true;
        const auto lacking = std::ranges::find_if(override_tables[k].columns,
            [&](auto column) { return t->column(column) == t->columns.size(); });
        if (lacking != override_tables[k].columns.end()) {
            wrong(t->line, "the table \"" + t->name + "\" has no column " +
                std::string(*lacking));
            continue;
        }
        tables[k] = t;
    }
    if (const auto* t = tables[0])
        for (const auto& row : t->rows) {
            const auto& path = row[t->column("path")];
            auto it = std::ranges::find(c.guarded_files, path,
                &guarded::path);
            if (it == c.guarded_files.end())
                it = c.guarded_files.insert(it, guarded{path, {}});
            it->columns.push_back(row[t->column("column")]);
        }
    if (const auto* t = tables[1])
        for (const auto& row : t->rows)
            c.no_value_checks.push_back(row[t->column("path")]);
    if (const auto* t = tables[2])
        for (std::size_t r = 0; r < t->rows.size(); ++r) {
            const auto& row = t->rows[r];
            retired_read x{row[t->column("path")], row[t->column("pattern")],
                nullptr};
            try {
                x.compiled = std::make_shared<const pt::regex>(x.pattern);
            } catch (const std::invalid_argument& e) {
                wrong(t->row_lines[r], "the pattern of " + x.path +
                    " does not compile: " + e.what());
                continue;
            }
            c.reads.push_back(std::move(x));
        }
    return c;
}

void override_rules(const ct::corpus_view& v, ct::diagnostic_table& out) {
    const auto c = override_config_of(v, out);
    if (co::report_unconfigured(out, rule_of("unconfigured"),
            "parameter_value_sets", c.set, co::setting_kind::table,
            c.source))
        return;
    const auto missing = [&](std::string_view path) {
        co::report(out, path, 0, rule_of("missing_file"), std::string(path) +
            ": does not exist", "Restore the file, or drop it from the rule.");
    };
    for (const auto& g : c.guarded_files) {
        const auto bytes = v.read_file(g.path);
        if (!bytes) {
            missing(g.path);
            continue;
        }
        for (const auto& column : g.columns) {
            auto at = bytes->find("\"" + column + "\"");
            if (at == std::string::npos)
                at = bytes->find("** " + column);
            if (at == std::string::npos)
                continue;
            co::report(out, g.path, static_cast<std::uint32_t>(at),
                rule_of("override_column"), g.path +
                ": states the override column " + column, "State the rule in "
                "the setting's value set; a per-pair column has no place here.");
        }
    }
    static const pt::regex value_check(
        R"(check\s*\([^)]*(>=|<=|\bin\s*\(|\bbetween\b))", {.ignorecase = true});
    for (const auto& path : c.no_value_checks) {
        const auto bytes = v.read_file(path);
        if (!bytes) {
            missing(path);
            continue;
        }
        const auto text = pt::universal_newlines(pt::decode_replacing(*bytes));
        std::size_t start = 0;
        for (std::uint32_t line = 1; start <= text.size(); ++line) {
            const auto end = std::min(text.find('\n', start), text.size());
            if (value_check.search(std::string_view(text).substr(start,
                    end - start)))
                co::report(out, path, co::offset_of_line(*bytes, line),
                    rule_of("value_check"), path + ": states a "
                    "value as a column check; the set states it", "Drop the "
                    "check and state the bound in the setting's value set.");
            start = end + 1;
        }
    }
    for (const auto& x : c.reads) {
        const auto bytes = v.read_file(x.path);
        if (!bytes) {
            missing(x.path);
            continue;
        }
        std::set<std::string> seen;
        for (const auto& m : x.compiled->find_all(*bytes)) {
            const auto column = std::string(m.groups() > 0 && m.matched(1)
                ? m.group(1) : m.group());
            if (!seen.insert(column).second)
                continue;
            co::report(out, x.path, static_cast<std::uint32_t>(m.start()),
                rule_of("override_column"), x.path +
                ": reads the retired pair setting " + column, "Read the rule "
                "from the setting's value set.");
        }
    }
}

void check(const ct::corpus_view& v, ct::diagnostic_table& out) {
    const auto data = vs::read_tables(v, "parameter_value_sets");
    if (!data) {
        co::report(out, data.error().path, 0, rule_of("unreadable"),
            data.error().message, data_fix);
        override_rules(v, out);
        return;
    }
    if (const auto names = vs::read_storage(v, *data, "parameter_value_sets");
        !names)
        co::report(out, names.error().path, 0, rule_of("unreadable"),
            names.error().message, storage_fix);
    const auto r = vs::evaluate(v, *data);
    if (r.stopped) {
        co::report(out, vs::generator_path, 0, rule_of("unresolved"),
            "the value sets cannot be resolved: " + *r.stopped, "Correct the "
            "curation the message names.");
    }
    for (const auto& p : r.problems)
        co::report(out, vs::generator_path, 0, rule_of(p.rule), p.message,
            "Correct the curation, then regenerate the seed.");
    if (!r.stopped && r.problems.empty() && r.map_stopped)
        co::report(out, vs::map_generator_path, 0, rule_of("unresolved"),
            "the element map cannot be built: " + *r.map_stopped, "Correct "
            "the source the message names.");
    if (r.rows) {
        std::vector<const vs::map_row*> gap;
        for (const auto& row : *r.rows)
            if (row.source == "ore_schema")
                gap.push_back(&row);
        if (static_cast<long long>(gap.size()) > r.unread_allowed)
            for (const auto* row : gap)
                co::report(out, vs::map_generator_path, 0, rule_of("unruled_leaf"),
                    row->schema + "|" + row->xpath + " names no authority for "
                    "its rule", "Teach the extractor the form the leaf is read "
                    "in, or state the rule another way.");
    }
    override_rules(v, out);
}

}

constexpr std::array<ct::option, 1> options{{
    {compass::codec::ops::data_option, "", "The tables of the check document "
        "whose Definition names ore_value_sets and parameter_value_sets: the "
        "curation the value sets, the element map and the convention kind "
        "terms are resolved with, and the entities, by role, whose models "
        "name the tables, functions, seeds and writer they are stored with. "
        "parameter_value_sets also reads the override rules from its "
        "optional tables Guarded override columns (path, column), Files "
        "without value checks (path) and Retired override reads (path, "
        "pattern); a table that is not there states no rule, and a | in a "
        "pattern is written \\vert{}."}}};

const ct::descriptor ore_value_sets{
    .name = "ore_value_sets",
    .version = 5,
    .summary = "Writes the parameter value set seed, the ORE element map and "
               "its columns from one resolution of the value set curation.",
    .reads = ct::inputs::of_types({}),
    .options = options,
    .rules = co::refusal_rules,
    .enabled_by_default = false,
    .run = ct::corpus_function<ct::file_output>{write}};

const ct::descriptor parameter_value_sets{
    .name = "parameter_value_sets",
    .version = 5,
    .summary = "Reports every rule the parameter value sets break, from the "
               "same resolution the seed is written from.",
    .reads = ct::inputs::of_types({}),
    .options = options,
    .rules = rules,
    .enabled_by_default = false,
    .run = ct::corpus_function<ct::diagnostic_table>{check}};

}
