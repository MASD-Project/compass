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
#include <stdexcept>
#include <system_error>
#include <utility>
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
    {"unit_over_budget", "No translation unit reaches a column binding "
        "that is binding budget of the unit or later and binding length of "
        "its operator| chain or later: MSVC stops there with C1202."},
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
        "ORES_UNITY_BUILD_BATCH_SIZE; 0 compiles each source alone, as "
        "ORE Studio's ORES_UNITY_BUILD=OFF does, not as CMake's "
        "UNITY_BUILD_BATCH_SIZE of 0, which puts every source in one "
        "unit."},
    {"lists", "component_files.cmake", "The name of a target's source "
        "list, under projects/: a set(files ...) of paths relative to it."},
    {"exclusions", "cmake/unity_exclusions.cmake", "The sources kept out "
        "of the unity build, as ${CMAKE_SOURCE_DIR}/<path>.cpp."}}};

constexpr std::string_view include_dir = "/include/";

struct header {
    std::vector<std::string> includes;
    std::vector<ops::column_chain> chains;
};

/**
 * @brief A translation unit: @p where says which, in words that stay the
 * same when unrelated sources join its target, and @p name which, by its
 * position and its first and last sources.
 */
struct unit {
    std::string where;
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

/**
 * @brief @p text with each CMake line comment blanked, so that a ) or a
 * quote in a comment is not read as CMake's.
 */
std::string uncommented(std::string_view text) {
    std::string out(text);
    bool quoted = false;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (quoted && out[i] == '\\')
            ++i;
        else if (out[i] == '"')
            quoted = !quoted;
        else if (!quoted && out[i] == '#') {
            for (; i < out.size() && out[i] != '\n'; ++i)
                out[i] = ' ';
        }
    }
    return out;
}

/**
 * @brief The quoted entries of the set(files ...) of @p text, comments
 * blanked, in order.
 */
std::vector<std::string> entries_of(std::string_view text) {
    std::vector<std::string> out;
    constexpr std::string_view open = "set(files";
    auto at = text.find(open);
    if (at == std::string_view::npos)
        return out;
    for (at += open.size(); at < text.size() && text[at] != ')'; ++at) {
        if (text[at] != '"')
            continue;
        const auto close = text.find('"', at + 1);
        if (close == std::string_view::npos)
            break;
        out.emplace_back(text.substr(at + 1, close - at - 1));
        at = close;
    }
    return out;
}

/**
 * @brief A target that compiles sources of a list: the variable it takes
 * them from and the entries left after that variable's list(FILTER)s.
 */
struct target {
    std::string variable;
    std::vector<std::string> entries;
};

/**
 * @brief The targets the CMakeLists.txt @p lists, comments blanked, builds
 * from @p entries, the list's files: each add_library or add_executable
 * whose sources are ${files}, or a variable set to ${files}, filtered by
 * that variable's list(FILTER ... INCLUDE|EXCLUDE REGEX ...) in order, as
 * CMake filters it. A pattern PCRE2 does not compile filters nothing. With
 * no CMakeLists.txt, the list is one target.
 */
std::vector<target> targets_of(std::optional<std::string_view> lists,
    const std::vector<std::string>& entries) {
    if (!lists)
        return {{"files", entries}};
    static const pt::regex added(R"re(\badd_(?:library|executable)\(\s*)re"
        R"re([^\s)]+\s+(?:(?:STATIC|SHARED|MODULE|OBJECT|WIN32|)re"
        R"re(MACOSX_BUNDLE|EXCLUDE_FROM_ALL)\s+)*\$\{(\w+)\})re");
    static const pt::regex copied(
        R"re(\bset\(\s*(\w+)\s+\$\{files\}\s*\))re");
    static const pt::regex filter(R"re(\blist\(\s*FILTER\s+(\w+)\s+)re"
        R"re((INCLUDE|EXCLUDE)\s+REGEX\s+"([^"]*)"\s*\))re");
    std::set<std::string, std::less<>> of_files{"files"};
    for (const auto& m : copied.find_all(*lists))
        of_files.emplace(m.group(1));
    std::vector<target> out;
    for (const auto& m : added.find_all(*lists)) {
        const auto variable = m.group(1);
        if (!of_files.contains(variable) ||
            std::ranges::any_of(out, [&](const target& t) {
                return t.variable == variable; }))
            continue;
        target t{std::string(variable), entries};
        for (const auto& f : filter.find_all(*lists)) {
            if (f.group(1) != variable)
                continue;
            std::optional<pt::regex> pattern;
            try {
                pattern.emplace(f.group(3));
            } catch (const std::invalid_argument&) {
                continue;
            }
            const bool keep = f.group(2) == "INCLUDE";
            std::erase_if(t.entries, [&](const std::string& e) {
                return pattern->search(e).has_value() != keep; });
        }
        out.push_back(std::move(t));
    }
    return out;
}

std::vector<unit> units_of(const ct::corpus_view& v, std::uint32_t batch) {
    static const pt::regex excluded(
        R"re("\$\{CMAKE_SOURCE_DIR\}/([^"]+)")re");
    std::set<std::string, std::less<>> alone;
    if (const auto text = v.read_file(v.option("exclusions"))) {
        for (const auto& m : excluded.find_all(uncommented(*text)))
            alone.emplace(m.group(1));
    }
    std::vector<unit> out;
    const auto list_name = "/" + std::string(v.option("lists"));
    for (const auto list : v.list_files("projects/", list_name)) {
        const auto dir = std::string(ops::parent_of(list));
        const auto lists = v.read_file(dir + "/CMakeLists.txt");
        const auto cmake = lists ? std::optional(uncommented(*lists))
                                 : std::nullopt;
        const auto entries = entries_of(
            uncommented(v.read_file(list).value_or("")));
        for (const auto& t : targets_of(cmake, entries)) {
            const auto label = t.variable == "files" ? dir
                : "the " + t.variable + " of " + dir;
            std::vector<std::string> unity;
            for (const auto& e : t.entries) {
                auto path = dir + "/" + e;
                if (!is_source(path))
                    continue;
                if (batch == 0 || alone.contains(path)) {
                    const auto name = path + ", compiled alone";
                    out.push_back({name, name, {path}});
                } else
                    unity.push_back(std::move(path));
            }
            for (std::size_t i = 0; i < unity.size(); i += batch) {
                const auto end = std::min(unity.size(), i + batch);
                out.push_back({"a unity unit of " + label,
                    "unity unit " + std::to_string(i / batch) + " of " +
                        label + " (" + std::string(ops::stem_of(unity[i])) +
                        " to " + std::string(ops::stem_of(unity[end - 1])) +
                        ")",
                    {unity.begin() + i, unity.begin() + end}});
            }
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
    std::set<std::pair<std::string, std::uint32_t>, std::less<>> wide;
    for (const auto& u : units_of(v, *batch)) {
        std::uint64_t applied = 0;
        bool failed = false;
        for (const auto& path : order_of(u, graph)) {
            for (const auto& chain : graph.of(path).chains) {
                if (chain.size() > *widest &&
                    wide.emplace(path, chain[0]).second)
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
                            "MSVC stops with C1202 on this column list in " +
                            u.where + ", at the first binding that is "
                            "binding " + std::to_string(*budget) + " of the "
                            "unit or later and binding " +
                            std::to_string(*length) + " of its chain or later",
                            "build the column lists in one call, with "
                            "make_columns, or move sources out of the unit: " +
                            u.name + " reaches binding " +
                            std::to_string(i + 1) + " of this chain as its "
                            "binding " + std::to_string(applied));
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
