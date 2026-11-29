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
#include "compass.crosscheck/codecs/paste_block_symbols.hpp"

#include <catch2/catch_test_macros.hpp>
#include "test_checkout.hpp"

namespace {

using namespace compass::crosscheck;
using tests::files;

std::vector<std::string> messages(const tests::outcome& r) {
    std::vector<std::string> out;
    for (const auto& [path, line, message] : r.findings)
        out.push_back(path + ":" + std::to_string(line) + ": " + message);
    return out;
}

const std::string model_path =
    "projects/ores.reporting/modeling/ores.reporting.risk_report_config.org";

const std::string model =
    "* Pasted\n"
    "#+begin_src cpp :name body :implements 2D4EA0F9\n"
    "auto q = ores::database::query_builder(ctx);\n"
    "auto t = ores::platform::time::datetime::now();\n"
    "auto k = ores::reporting::domain::kind::daily;\n"
    "auto again = ores::database::query_builder(ctx);\n"
    "#+end_src\n"
    "#+begin_src cpp :name plain\n"
    "auto x = ores::nowhere::thing();\n"
    "#+end_src\n";

const std::string builder_path =
    "projects/ores.database/include/ores.database/repository/"
    "query_builder.hpp";

const files headers{
    {builder_path,
     "namespace ores::database {\n"
     "// class old_builder { };\n"
     "class ORES_DATABASE_EXPORT query_builder final : public base {\n"
     "public:\n    void run();\n};\n}\n"},
    {"projects/ores.platform/include/ores.platform/time/datetime.hpp",
     "namespace ores {\nnamespace platform::time {\n"
     "struct datetime { static datetime now(); };\n}\n}\n"},
    {"projects/ores.reporting/api/include/ores.reporting.api/domain/kind.hpp",
     "namespace ores::reporting::domain {\n"
     "enum class kind : int { daily, weekly };\n}\n"},
    {"projects/ores.database/src/hidden.hpp",
     "namespace ores::database { class hidden_builder {}; }\n"}};

files with(files t, const std::string& path, const std::string& text) {
    t[path] = text;
    return t;
}

}

TEST_CASE("a name a pasted block spells resolves through the scopes of the "
    "tree's headers", "[codecs][paste_block_symbols]") {
    CHECK(messages(tests::run(codecs::paste_block_symbols,
        with(headers, model_path, model))).empty());
}

TEST_CASE("a name no header declares is reported where the block first "
    "spells it", "[codecs][paste_block_symbols]") {
    auto renamed = headers;
    renamed[builder_path] =
        "namespace ores::database {\nclass query_runner { };\n}\n";
    const std::string uses_hidden = model +
        "#+begin_src cpp :implements 3E5F\n"
        "ores::database::hidden_builder h;\n#+end_src\n";
    CHECK(messages(tests::run(codecs::paste_block_symbols,
        with(renamed, model_path, uses_hidden))) ==
        std::vector<std::string>{
            model_path + ":3: ores::database::query_builder: nothing in "
                "namespace or type ores::database declares query_builder",
            model_path + ":12: ores::database::hidden_builder: nothing in "
                "namespace or type ores::database declares hidden_builder"});
}

TEST_CASE("renaming the symbol a block names reports the block after the "
    "edit", "[codecs][paste_block_symbols]") {
    auto renamed = headers;
    renamed[builder_path] =
        "namespace ores::database {\nclass query_runner { };\n}\n";
    const auto r = tests::run_after_edit(codecs::paste_block_symbols,
        with(headers, model_path, model), with(renamed, model_path, model));
    CHECK(messages(r).size() == 1);
}

TEST_CASE("a namespace a chain opens resolves as a name of its parent, as "
    "ORE Studio's 8997f77aed made its gate count it",
    "[codecs][paste_block_symbols]") {
    const files t{
        {"projects/ores.database/include/ores.database/query/builder.hpp",
         "namespace ores::database::query_builder {\nvoid select();\n}\n"},
        {model_path,
         "#+begin_src cpp :implements 2D4EA0F9\n"
         "namespace qb = ores::database::query_builder;\n"
         "#+end_src\n"}};
    CHECK(messages(tests::run(codecs::paste_block_symbols, t)).empty());
}

TEST_CASE("a tree with nothing to check is reported, not passed",
    "[codecs][paste_block_symbols]") {
    const std::string plain_model = "* Pasted\n#+begin_src cpp\n"
        "auto x = ores::database::query_builder(ctx);\n#+end_src\n";
    const std::string unrooted_model =
        "#+begin_src cpp :implements 2D4EA0F9\nauto x = run(ctx);\n"
        "#+end_src\n";
    CHECK(messages(tests::run(codecs::paste_block_symbols,
        with(headers, model_path, plain_model))) == std::vector<std::string>{
            "projects:0: no :implements block is found under any modeling "
            "directory"});
    CHECK(messages(tests::run(codecs::paste_block_symbols,
        files{{model_path, model}})) == std::vector<std::string>{
            "projects:0: no header is found under an include directory of "
            "projects/"});
    CHECK(messages(tests::run(codecs::paste_block_symbols,
        with(headers, model_path, unrooted_model))) ==
        std::vector<std::string>{
            "projects:0: no name rooted at ores is spelled by any of the 1 "
            ":implements blocks"});
}
