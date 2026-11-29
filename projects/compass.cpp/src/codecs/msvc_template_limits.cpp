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
#include "compass.cpp/codecs/msvc_template_limits.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include "compass.codec/types/corpus_view.hpp"
#include "compass.cpp/ops/column_chains.hpp"
#include "compass.cpp/ops/lexer.hpp"
#include "compass.cpp/ops/paths.hpp"
#include "compass.cpp/ops/report.hpp"
#include "compass.cpp/ops/source_model.hpp"
#include "compass.platform/text/regex.hpp"

namespace compass::cpp::codecs {

namespace {

namespace ct = compass::codec::types;
namespace pt = compass::platform::text;

constexpr std::array<ct::rule, 3> rules{{
    {"unit_over_budget", "No translation unit applies a column binding that "
        "is at least the budget-th of the unit and the length-th of its "
        "operator| chain: MSVC stops there with C1202."},
    {"struct_over_budget", "No operator| column list is longer than the "
        "widest one MSVC was measured to compile alone."},
    {"bad_option", "budget, length, widest and batch are whole numbers.",
        {}, ct::blame_method::line}}};

constexpr std::array<ct::option, 6> options{{
    {"budget", "1026", "The binding of a unit from which MSVC can fail, "
        "measured by the MSVC probes."},
    {"length", "18", "The shortest chain MSVC fails on, measured by the "
        "MSVC probes."},
    {"widest", "600", "The longest chain MSVC compiled alone; it ran out "
        "of heap on 1,000 and 1,025 and stopped with C1202 on 1,026."},
    {"batch", "16", "The sources of a unity unit, ORE Studio's "
        "ORES_UNITY_BUILD_BATCH_SIZE; 0 compiles each source alone."},
    {"lists", "component_files.cmake", "The name of a target's source "
        "list, under projects/: a set(files ...) of paths relative to it."},
    {"exclusions", "cmake/unity_exclusions.cmake", "The sources kept out "
        "of the unity build, as ${CMAKE_SOURCE_DIR}/<path>.cpp."}}};

constexpr std::string_view include_dir = "/include/";

struct header {
    std::vector<std::string> includes;
    std::vector<ops::column_chain> chains;
};

struct unit {
    std::string name;
    std::vector<std::string> sources;
};

std::optional<std::uint32_t> number(std::string_view s) {
    std::uint32_t n = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (ec != std::errc{} || end != s.data() + s.size())
        return std::nullopt;
    return n;
}

bool is_source(std::string_view p) {
    return p.ends_with(".cpp") || p.ends_with(".cc") || p.ends_with(".cxx");
}

std::vector<unit> units_of(const ct::corpus_view& v, std::uint32_t batch) {
    static const pt::regex excluded(
        R"re("\$\{CMAKE_SOURCE_DIR\}/([^"]+)")re");
    static const pt::regex entry(R"re("([^"]+)")re");
    std::set<std::string, std::less<>> alone;
    if (const auto text = v.read_file(v.option("exclusions"))) {
        for (const auto& m : excluded.find_all(*text))
            alone.emplace(m.group(1));
    }
    std::vector<unit> out;
    const auto list_name = "/" + std::string(v.option("lists"));
    for (const auto list : v.list_files("projects/", list_name)) {
        const auto text = v.read_file(list).value_or("");
        const auto open = text.find("set(files");
        if (open == std::string::npos)
            continue;
        const auto close = text.find(')', open);
        const auto dir = std::string(ops::parent_of(list));
        std::vector<std::string> unity;
        for (const auto& m : entry.find_all(
                 std::string_view(text).substr(open, close - open))) {
            auto path = dir + "/" + std::string(m.group(1));
            if (!is_source(path))
                continue;
            if (batch == 0 || alone.contains(path))
                out.push_back({path + ", compiled alone", {path}});
            else
                unity.push_back(std::move(path));
        }
        for (std::size_t i = 0; i < unity.size(); i += batch) {
            const auto end = std::min(unity.size(), i + batch);
            unit u{"unity unit " + std::to_string(i / batch) + " of " + dir +
                    " (" + std::string(ops::stem_of(unity[i])) + " to " +
                    std::string(ops::stem_of(unity[end - 1])) + ")",
                {unity.begin() + i, unity.begin() + end}};
            out.push_back(std::move(u));
        }
    }
    return out;
}

class includes final {
public:
    explicit includes(const ct::corpus_view& v)
        : v_(v), files_(v.list_files("projects/")), set_(files_) {
        for (const auto p : files_) {
            const auto at = p.rfind(include_dir);
            if (at != std::string_view::npos)
                index_.try_emplace(std::string(p.substr(at +
                    include_dir.size())), p);
        }
    }

    const header& of(const std::string& path) {
        const auto found = headers_.find(path);
        if (found != headers_.end())
            return found->second;
        header h;
        const auto bytes = v_.read_file(path).value_or("");
        const auto lexed = ops::lex(bytes);
        for (const auto& i : ops::model_of(bytes, lexed,
                 ops::model_parts::directives).includes) {
            if (auto target = resolve(path, i.target, i.angled))
                h.includes.push_back(std::move(*target));
        }
        h.chains = ops::column_chains(lexed);
        return headers_.emplace(path, std::move(h)).first->second;
    }

private:
    std::optional<std::string> resolve(std::string_view includer,
        std::string_view name, bool angled) const {
        if (!angled) {
            if (auto beside = set_.find(ops::parent_of(includer), name))
                return beside;
        }
        const auto found = index_.find(name);
        if (found == index_.end())
            return std::nullopt;
        return std::string(found->second);
    }

    const ct::corpus_view& v_;
    std::vector<std::string_view> files_;
    ops::file_set set_;
    std::map<std::string, std::string_view, std::less<>> index_;
    std::map<std::string, header, std::less<>> headers_;
};

/**
 * @brief The files @p u compiles, each once, after the files it includes.
 */
std::vector<std::string> order_of(const unit& u, includes& graph) {
    std::vector<std::string> out;
    std::set<std::string, std::less<>> seen;
    const std::function<void(const std::string&)> visit =
        [&](const std::string& p) {
            if (!seen.insert(p).second)
                return;
            for (const auto& i : graph.of(p).includes)
                visit(i);
            out.push_back(p);
        };
    for (const auto& s : u.sources)
        visit(s);
    return out;
}

void run(const ct::corpus_view& v, ct::diagnostic_table& out) {
    const auto budget = number(v.option("budget"));
    const auto length = number(v.option("length"));
    const auto widest = number(v.option("widest"));
    const auto batch = number(v.option("batch"));
    if (!budget || !length || !widest || !batch) {
        ops::report(out, ".compass.org", 0, 2, "msvc_template_limits takes "
            "its budget, length, widest and batch as whole numbers",
            "set budget, length, widest and batch to whole numbers");
        return;
    }
    includes graph(v);
    std::set<std::string, std::less<>> reported;
    for (const auto& u : units_of(v, *batch)) {
        std::uint64_t applied = 0;
        bool failed = false;
        for (const auto& path : order_of(u, graph)) {
            for (const auto& chain : graph.of(path).chains) {
                if (chain.size() > *widest && reported.insert(path).second)
                    ops::report(out, path, chain[*widest], 1,
                        "this column list chains " +
                        std::to_string(chain.size()) + " bindings, past the " +
                        std::to_string(*widest) + " MSVC was measured to "
                        "compile alone; it fails alone at 1,000", "build the "
                        "list in one call, with make_columns, or split the "
                        "table");
                for (std::size_t i = 0; i < chain.size() && !failed; ++i) {
                    ++applied;
                    if (applied < *budget || i + 1 < *length)
                        continue;
                    failed = true;
                    // MSVC names the line of the binding two before the
                    // one whose operator| it stops on, in every probe.
                    if (chain.size() <= *widest)
                        ops::report(out, path, chain[i < 2 ? 0 : i - 2], 0,
                            "MSVC stops with C1202 here in " + u.name +
                            ", on the unit's " + std::to_string(applied) +
                            "th column binding, the " + std::to_string(i + 1) +
                            "th of this chain: the first that is the " +
                            std::to_string(*budget) + "th of its unit or "
                            "later and the " + std::to_string(*length) +
                            "th of its chain or later",
                            "build the column lists in one call, with "
                            "make_columns, or move sources out of the "
                            "unit");
                }
            }
        }
    }
}

}

const ct::descriptor msvc_template_limits{
    .name = "msvc_template_limits",
    .version = 1,
    .summary = "Reports, by the rule measured on MSVC, a translation unit "
        "whose operator| column lists exhaust MSVC's instantiation context, "
        "and a column list longer than MSVC compiles alone.",
    .reads = ct::inputs::of_types({}),
    .options = options,
    .rules = rules,
    .enabled_by_default = false,
    .run = ct::corpus_function<ct::diagnostic_table>{run}};

}
