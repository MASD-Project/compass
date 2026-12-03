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
#include "compass.codegen/ops/render.hpp"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "compass.codegen/ops/compile.hpp"
#include "compass.model/io/json.hpp"
#include "compass.model/ops/builder.hpp"

namespace {

using namespace compass;

/**
 * @brief @p source rendered against the JSON object @p data with no
 * escaping, as ores.codegen's renderer is configured.
 */
std::string render(std::string source, std::string_view data) {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto context = model::io::read_json(b, data);
    std::string out;
    codegen::ops::render(out, codegen::ops::compile(std::move(source)), t,
        context);
    return out;
}

}

/*
 * Each expected text is what pystache.Renderer(escape=lambda s: s) renders
 * for the same template and data, the cases the Mustache spec leaves out.
 */
TEST_CASE("values render as Python's str() writes them",
    "[codegen][render]") {
    CHECK(render("{{t}} {{f}} {{n}} {{i}} {{z}}",
        R"({"t": true, "f": false, "n": null, "i": 3, "z": 0})") ==
        "True False None 3 0");
    CHECK(render("{{l}}",
        R"({"l": ["a", 1, true, null, {"k": "it's"}]})") ==
        R"(['a', 1, True, None, {'k': "it's"}])");
}

TEST_CASE("nothing is escaped", "[codegen][render]") {
    CHECK(render("{{x}}", R"({"x": "<'&>"})") == "<'&>");
}

TEST_CASE("an empty object and zero are false", "[codegen][render]") {
    CHECK(render("{{#o}}x{{/o}}{{^o}}y{{/o}}|{{#z}}x{{/z}}{{^z}}y{{/z}}",
        R"({"o": {}, "z": 0})") == "y|y");
}

TEST_CASE("a section over a string renders once with it on the stack",
    "[codegen][render]") {
    CHECK(render("a {{#s}}{{.}}{{/s}} b", R"({"s": "str"})") == "a str b");
}

TEST_CASE("a name an item lacks is looked up below it",
    "[codegen][render]") {
    CHECK(render("{{#l}}{{n}}{{/l}}",
        R"({"n": "outer", "l": [{"n": 1}, {}, "x"]})") == "1outerouter");
}

TEST_CASE("a dotted name does not fall back once its first part is found",
    "[codegen][render]") {
    CHECK(render("{{#c}}[{{a.b}}]{{/c}}",
        R"({"a": {"b": 1}, "c": {"a": {}}})") == "[]");
}

TEST_CASE("whitespace after a tag keeps it from standing alone",
    "[codegen][render]") {
    CHECK(render("{{#a}} \nx{{/a}}", R"({"a": true})") == " \nx");
    CHECK(render("  {{! one\n two }}  \nz", "{}") == "    \nz");
}

TEST_CASE("a standalone tag takes its indent and its CRLF line end",
    "[codegen][render]") {
    CHECK(render("\t{{#a}}\r\n.\n  {{/a}}\n", R"({"a": 1})") == ".\n");
}

/*
 * A template states the variables it cannot render without in a comment
 * beside itself, so a context that lost one fails here rather than writing
 * an empty interpolation into the output. The declaration covers the whole
 * template, but it is only checked where the template writes the name.
 */
TEST_CASE("a declared variable nothing holds is refused", "[codegen][render]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto context = model::io::read_json(b, R"({"x": "v"})");
    const auto compiled = codegen::ops::compile(
        "{{! required: x y }}\n{{x}} {{y}}");
    CHECK(compiled.required == std::vector<std::string>{"x", "y"});

    std::string out;
    try {
        codegen::ops::render(out, compiled, t, context);
        FAIL("rendering with y absent was expected to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()).find("nothing holds y") !=
            std::string::npos);
    }
}

TEST_CASE("a declared variable that is held renders as before",
    "[codegen][render]") {
    const auto compiled = codegen::ops::compile("{{! required: x }}\n{{x}}");
    CHECK(compiled.required == std::vector<std::string>{"x"});
    std::string out;
    model::types::model_tables t;
    model::ops::builder b(t);
    codegen::ops::render(out, compiled, t,
        model::io::read_json(b, R"({"x": "v"})"));
    CHECK(out == "v");
}

TEST_CASE("a declaration inside a false section is not checked",
    "[codegen][render]") {
    CHECK(render("{{#off}}{{! required: y }}{{y}}{{/off}}", "{}") == "");
}

TEST_CASE("a declaration is read through the template's own delimiters",
    "[codegen][render]") {
    const auto compiled = codegen::ops::compile(
        "{{=<% %>=}}<%! required: x %>[<%x%>]");
    CHECK(compiled.required == std::vector<std::string>{"x"});
    model::types::model_tables t;
    model::ops::builder b(t);
    std::string out;
    try {
        codegen::ops::render(out, compiled, t, model::io::read_json(b, "{}"));
        FAIL("rendering with x absent was expected to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()).find("nothing holds x") !=
            std::string::npos);
    }
}

TEST_CASE("a mustache comment after a delimiter change is text",
    "[codegen][render]") {
    CHECK(render("{{=<% %>=}}{{! required: x }}", "{}") ==
        "{{! required: x }}");
}

TEST_CASE("a declaration may be written with spaces around its sigil",
    "[codegen][render]") {
    const auto compiled = codegen::ops::compile("{{ ! required: x }}{{x}}");
    CHECK(compiled.required == std::vector<std::string>{"x"});
}

TEST_CASE("a partial's declaration is checked where the partial renders",
    "[codegen][render]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto context = model::io::read_json(b, "{}");
    static constexpr std::string_view source = "{{! required: y }}[{{y}}]";
    codegen::ops::render_options options;
    options.partials = [](std::string_view name)
        -> std::optional<std::string_view> {
        return name == "p" ? std::optional<std::string_view>{source}
                           : std::nullopt;
    };
    std::string out;
    try {
        codegen::ops::render(out, codegen::ops::compile("{{>p}}"), t, context,
            options);
        FAIL("rendering a partial with y absent was expected to throw");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()).find("nothing holds y") !=
            std::string::npos);
    }
}
