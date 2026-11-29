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

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>
#include "test_checkout.hpp"

namespace {

using namespace compass::cpp;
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
    CHECK(std::get<2>(fails.findings[0]).starts_with(
        "MSVC stops with C1202 here in unity unit 0 of "
        "projects/ores.x/core/src (s0 to s0), on the unit's 1026th column "
        "binding, the 26th of this chain"));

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
    CHECK(std::get<2>(r.findings[1]).contains(
        " in unity unit 1 of projects/ores.x/core/src (s16 to s16), "));

    t["cmake/unity_exclusions.cmake"] = "set_source_files_properties(\n"
        "    \"${CMAKE_SOURCE_DIR}/" + src + "s12.cpp\"\n"
        "    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)\n";
    const auto excluded = tests::run(codecs::msvc_template_limits, t);
    CHECK(tests::places(excluded.findings) == places{{inc + "e55.hpp", 19}});
    REQUIRE(excluded.findings.size() == 1);
    CHECK(std::get<2>(excluded.findings[0]).contains(
        " in unity unit 0 of projects/ores.x/core/src (s0 to s16), "));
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
