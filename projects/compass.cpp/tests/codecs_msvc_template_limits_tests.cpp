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
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "test_checkout.hpp"

namespace {

using namespace compass::cpp;
namespace ct = compass::codec::types;
using tests::files;
using place = std::pair<std::string, std::uint32_t>;
using places = std::vector<place>;

const std::string src = "projects/ores.x/core/src/";
const std::string inc = "projects/ores.x/core/include/ores.x.core/";

/**
 * @brief An entity header whose columns() chains @p width bindings with
 * operator|, one per line from line 3, or builds them in one make_columns
 * call when @p flat.
 */
std::string entity(std::size_t width, bool flat = false) {
    std::string out = "#pragma once\n#include \"ores.database/columns.hpp\"\n";
    out += flat ? "return qb::make_columns<e>(\n" : "return qb::columns<e>()\n";
    for (std::size_t i = 0; i < width; ++i) {
        const auto call = std::string(i == 0 ? "qb::key" : "qb::bind") +
            "(\"m\", &e::m" + std::to_string(i) + ")";
        out += flat ? (i == 0 ? "    " : "  , ") + call + "\n"
                    : "  | " + call + "\n";
    }
    out += flat ? ");\n" : ";\n";
    return out;
}

/**
 * @brief A target of @p sources, each a .cpp that includes the entity
 * headers of its widths, in order. Header e<n>.hpp has the n-th width.
 */
files target(const std::vector<std::vector<std::size_t>>& sources,
    bool flat = false) {
    files out{{"projects/ores.database/include/ores.database/columns.hpp",
        "#pragma once\n"}};
    std::string list = "set(files\n";
    std::size_t n = 0;
    for (std::size_t s = 0; s < sources.size(); ++s) {
        const auto name = "s" + std::to_string(s) + ".cpp";
        list += "    \"" + name + "\"\n";
        std::string body;
        for (const auto w : sources[s]) {
            const auto h = "e" + std::to_string(n++) + ".hpp";
            out[inc + h] = entity(w, flat);
            body += "#include \"ores.x.core/" + h + "\"\n";
        }
        out[src + name] = body;
    }
    out[src + "component_files.cmake"] = list + ")\n";
    return out;
}

/**
 * @brief The codec with each option of @p values defaulting to its value.
 */
ct::descriptor with(
    const std::vector<std::pair<std::string_view, std::string_view>>& values) {
    using options = std::array<ct::option, 6>;
    static std::vector<std::unique_ptr<options>> kept;
    auto d = codecs::msvc_template_limits;
    auto& o = *kept.emplace_back(std::make_unique<options>());
    std::ranges::copy(d.options, o.begin());
    for (const auto& [name, value] : values) {
        std::ranges::find(o, name, &ct::option::key)->default_value = value;
    }
    d.options = o;
    return d;
}

/**
 * @brief The path and message of each of @p findings, which a ratchet
 * compares with the rule.
 */
std::vector<std::pair<std::string, std::string>> identities(
    const std::vector<tests::finding>& findings) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& [path, line, message] : findings)
        out.emplace_back(path, message);
    return out;
}

std::vector<std::size_t> repeat(std::size_t count, std::size_t width) {
    return std::vector<std::size_t>(count, width);
}

std::vector<std::size_t> then(std::vector<std::size_t> v, std::size_t w) {
    v.push_back(w);
    return v;
}

}

TEST_CASE("a unit fails at the first binding of a long chain once it has "
    "applied the budget, as MSVC did on pin_budget",
    "[codecs][msvc_template_limits]") {
    const auto fails = tests::run(codecs::msvc_template_limits,
        target({then(repeat(100, 10), 26)}));
    CHECK(tests::places(fails.findings) == places{{inc + "e100.hpp", 27}});
    REQUIRE(fails.findings.size() == 1);
    CHECK(std::get<2>(fails.findings[0]) == "MSVC stops with C1202 on this "
        "column list in a unity unit of projects/ores.x/core/src, at the "
        "first binding that is binding 1026 of the unit or later and binding "
        "18 of its chain or later");
    CHECK(fails.fixes[0].ends_with("unity unit 0 of projects/ores.x/core/src "
        "(s0 to s0) reaches binding 26 of this chain as its binding 1026"));

    const auto compiles = tests::run(codecs::msvc_template_limits,
        target({then(repeat(100, 10), 25)}));
    CHECK(compiles.findings.empty());
}

TEST_CASE("a chain shorter than the length never fails, however late, as "
    "MSVC did on pin_length", "[codecs][msvc_template_limits]") {
    CHECK(tests::run(codecs::msvc_template_limits,
        target({then(repeat(110, 10), 17)})).findings.empty());
    const auto fails = tests::run(codecs::msvc_template_limits,
        target({then(repeat(110, 10), 18)}));
    CHECK(tests::places(fails.findings) == places{{inc + "e110.hpp", 19}});
}

TEST_CASE("column lists built in one call do not count",
    "[codecs][msvc_template_limits]") {
    CHECK(tests::run(codecs::msvc_template_limits,
        target({repeat(60, 20)}, true)).findings.empty());
    CHECK(tests::places(tests::run(codecs::msvc_template_limits,
        target({repeat(60, 20)})).findings) ==
        places{{inc + "e51.hpp", 19}});
}

TEST_CASE("the budget is per unity unit of 16 sources, and a source the "
    "exclusions name is a unit of its own", "[codecs][msvc_template_limits]") {
    std::vector<std::vector<std::size_t>> sources(16, repeat(4, 20));
    sources.push_back(repeat(52, 20));
    auto t = target(sources);
    const auto r = tests::run(codecs::msvc_template_limits, t);
    CHECK(tests::places(r.findings) == places{
        {inc + "e51.hpp", 19}, {inc + "e115.hpp", 19}});
    REQUIRE(r.findings.size() == 2);
    CHECK(r.fixes[1].contains(
        ": unity unit 1 of projects/ores.x/core/src (s16 to s16) reaches "));

    t["cmake/unity_exclusions.cmake"] = "set_source_files_properties(\n"
        "    \"${CMAKE_SOURCE_DIR}/" + src + "s12.cpp\"\n"
        "    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)\n";
    const auto excluded = tests::run(codecs::msvc_template_limits, t);
    CHECK(tests::places(excluded.findings) == places{{inc + "e55.hpp", 19}});
    REQUIRE(excluded.findings.size() == 1);
    CHECK(excluded.fixes[0].contains(
        ": unity unit 0 of projects/ores.x/core/src (s0 to s16) reaches "));
}

TEST_CASE("a header two sources include counts once, where the first "
    "includes it", "[codecs][msvc_template_limits]") {
    auto t = target({repeat(51, 20), {}});
    t[src + "s1.cpp"] = "#include \"ores.x.core/e0.hpp\"\n";
    t[src + "s0.cpp"] += "#include \"ores.x.core/e0.hpp\"\n";
    CHECK(tests::run(codecs::msvc_template_limits, t).findings.empty());
}

TEST_CASE("a chain longer than the widest MSVC compiled alone is the "
    "struct's, reported once whichever units include it",
    "[codecs][msvc_template_limits]") {
    auto t = target({{1026}, {}});
    t[src + "s1.cpp"] = "#include \"ores.x.core/e0.hpp\"\n";
    t["cmake/unity_exclusions.cmake"] =
        "\"${CMAKE_SOURCE_DIR}/" + src + "s1.cpp\"\n";
    const auto r = tests::run(codecs::msvc_template_limits, t);
    CHECK(tests::places(r.findings) == places{{inc + "e0.hpp", 604}});
    REQUIRE(r.findings.size() == 1);
    CHECK(std::get<2>(r.findings[0]).starts_with(
        "this column list chains 1026 bindings, past the 600 MSVC was "
        "measured to compile alone"));
    CHECK(tests::run(codecs::msvc_template_limits,
        target({{600}})).findings.empty());
    CHECK(tests::places(tests::run(codecs::msvc_template_limits,
        target({{601}})).findings) == places{{inc + "e0.hpp", 604}});
}

TEST_CASE("bindings in a comment or an excluded branch do not count",
    "[codecs][msvc_template_limits]") {
    auto t = target({then(repeat(100, 10), 26)});
    auto& last = t[inc + "e100.hpp"];
    last = "#if 0\n" + last + "#endif\n/*\n" + entity(26) + "*/\n";
    CHECK(tests::run(codecs::msvc_template_limits, t).findings.empty());
}

TEST_CASE("a source added earlier in the list moves the unit's count, not "
    "what its finding says", "[codecs][msvc_template_limits]") {
    const auto before = target({then(repeat(100, 10), 26)});
    auto after = before;
    after[inc + "z.hpp"] = entity(3) + entity(3).substr(13);
    after[src + "a.cpp"] = "#include \"ores.x.core/z.hpp\"\n";
    auto& list = after[src + "component_files.cmake"];
    list.insert(list.find('\n') + 1, "    \"a.cpp\"\n");
    const auto first = tests::run(codecs::msvc_template_limits, before);
    const auto second = tests::run(codecs::msvc_template_limits, after);
    REQUIRE(first.findings.size() == 1);
    CHECK(identities(second.findings) == identities(first.findings));
    CHECK(tests::places(second.findings) == places{{inc + "e100.hpp", 21}});
    CHECK(second.fixes[0].ends_with("unity unit 0 of projects/ores.x/core/src "
        "(a to s0) reaches binding 20 of this chain as its binding 1026"));
}

TEST_CASE("a ) in a comment of the list does not end it",
    "[codecs][msvc_template_limits]") {
    auto t = target({repeat(51, 20), repeat(1, 20)});
    auto& list = t[src + "component_files.cmake"];
    list.insert(list.find('\n') + 1, "    # in list order (see the unity "
        "build)\n");
    CHECK(tests::places(tests::run(codecs::msvc_template_limits,
        t).findings) == places{{inc + "e51.hpp", 19}});
}

TEST_CASE("a target's units are the sources its list(FILTER) keeps, as "
    "ORE Studio's services keep main.cpp out of the library",
    "[codecs][msvc_template_limits]") {
    files t{{"projects/ores.database/include/ores.database/columns.hpp",
        "#pragma once\n"}};
    std::string list = "set(files\n";
    for (const std::string s : {"a", "b", "c", "main", "d", "e", "f", "g",
             "h"}) {
        list += "    \"" + s + ".cpp\"\n";
        t[inc + s + ".hpp"] = entity(1);
        t[src + s + ".cpp"] = "#include \"ores.x.core/" + s + ".hpp\"\n";
    }
    t[src + "component_files.cmake"] = list + ")\n";
    const auto one_each = with({{"budget", "1"}, {"length", "1"},
        {"batch", "4"}});
    const auto unfiltered = tests::run(one_each, t);
    CHECK(tests::places(unfiltered.findings) == places{
        {inc + "a.hpp", 4}, {inc + "d.hpp", 4}, {inc + "h.hpp", 4}});
    const auto before = t;

    t[src + "CMakeLists.txt"] = "include(component_files.cmake)\n"
        "set(lib_files ${files})\n"
        "list(FILTER lib_files EXCLUDE REGEX \"main.cpp\")\n"
        "add_library(${lib_target_name} ${lib_files})\n"
        "# add_library(${other} ${files})\n"
        "set(exe_files ${files})\n"
        "list(FILTER exe_files INCLUDE REGEX \"main.cpp\")\n"
        "add_executable(${exe_target_name} ${exe_files})\n";
    const auto r = tests::run_after_edit(one_each, before, t);
    CHECK(tests::places(r.findings) == places{
        {inc + "a.hpp", 4}, {inc + "e.hpp", 4}, {inc + "main.hpp", 4}});
    REQUIRE(r.fixes.size() == 3);
    CHECK(r.fixes[0].contains(": unity unit 0 of the lib_files of " +
        src.substr(0, src.size() - 1) + " (a to d) "));
    CHECK(r.fixes[1].contains(": unity unit 1 of the lib_files of " +
        src.substr(0, src.size() - 1) + " (e to h) "));
    CHECK(r.fixes[2].contains(": unity unit 0 of the exe_files of " +
        src.substr(0, src.size() - 1) + " (main to main) "));
    CHECK(std::get<2>(r.findings[0]).contains(
        " in a unity unit of the lib_files of projects/ores.x/core/src, "));
}

TEST_CASE("a unit that fails on its chain's first or second binding is "
    "reported on the chain's first", "[codecs][msvc_template_limits]") {
    CHECK(tests::places(tests::run(with({{"budget", "2"}, {"length", "1"}}),
        target({{1, 5}})).findings) == places{{inc + "e1.hpp", 4}});
    CHECK(tests::places(tests::run(with({{"budget", "2"}, {"length", "2"}}),
        target({{1, 5}})).findings) == places{{inc + "e1.hpp", 4}});
    CHECK(tests::places(tests::run(with({{"budget", "2"}, {"length", "3"}}),
        target({{1, 5}})).findings) == places{{inc + "e1.hpp", 4}});
}

TEST_CASE("every chain of a header past the widest is reported",
    "[codecs][msvc_template_limits]") {
    auto t = target({{601}});
    t[inc + "e0.hpp"] += entity(602).substr(13);
    CHECK(tests::places(tests::run(codecs::msvc_template_limits,
        t).findings) == places{{inc + "e0.hpp", 604}, {inc + "e0.hpp", 1208}});
}

TEST_CASE("an option that is not a whole number is reported and nothing "
    "else is", "[codecs][msvc_template_limits]") {
    const auto r = tests::run(with({{"batch", "sixteen"}}),
        target({then(repeat(100, 10), 26)}));
    CHECK(tests::places(r.findings) == places{{".compass.org", 0}});
}
