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
#include "compass.codegen/ops/context.hpp"

#include <string>
#include <catch2/catch_test_macros.hpp>
#include "compass.codegen/ops/compile.hpp"
#include "compass.codegen/ops/render.hpp"
#include "compass.model/io/json.hpp"

namespace {

using namespace compass;

constexpr std::string_view modeline_org = R"(* ores.modelines :module:
*** ores.modelines.emacs.sql :modeline:
**** content :attribute:
:PROPERTIES:
:masd.codec.value: mode: s
:END:
*** ores.modelines.emacs.c++ :modeline:
:masd.codec.value: mode: c++
*** ores.modelines.emacs.cmake :modeline:
:masd.codec.value: mode: x
*** ores.modelines.emacs.typescript :modeline:
:masd.codec.value: mode: y
)";

std::string render(const model::types::model_tables& t,
    model::types::value_id context, std::string source) {
    std::string out;
    codegen::ops::render(out, codegen::ops::compile(std::move(source)), t,
        context);
    return out;
}

}

/*
 * The licence blocks are what core.generate_license_with_header returns
 * for the same text, modeline and year.
 */
TEST_CASE("the library values hold a licence block per language",
    "[codegen][context]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto library = codegen::ops::library_values(b,
        "Line one.\n\nLine two.", modeline_org, 2026);
    CHECK(render(t, library, "{{{cmake_license}}}") ==
        "# -*- mode: x -*-\n#\n"
        "# Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>\n"
        "#\n# Line one.\n#\n# Line two.");
    CHECK(render(t, library, "{{{cpp_license}}}") ==
        "/* -*- mode: c++ -*-\n *\n"
        " * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>\n"
        " *\n * Line one.\n *\n * Line two.\n */");
    CHECK(render(t, library, "{{ts_license}}").starts_with(
        "/** -*- mode: y -*-\n"));
    CHECK(render(t, library, "{{modelines.sql}}|{{sql_modeline}}") ==
        "mode: s|mode: s");
}

TEST_CASE("a component context derives the names generation uses",
    "[codegen][context]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto library = codegen::ops::library_values(b, "L", modeline_org,
        2026);
    b.set(library, "product", "ores");
    const auto part = model::io::read_json(b, R"({"component": {
        "name": "refdata.api", "full_name": "ores.refdata.api",
        "implementations": {"2CD994C9-83FF-4C41-8909-5AD2BF3DECCC": ["x"]}}})");
    const auto context = codegen::ops::model_context(b, library, part,
        "component_overview", "component");
    CHECK(render(t, context,
        "{{#component}}{{full_name_upper}} {{name_upper}} {{namespace}} "
        "{{base_name}} {{segment}} {{api_full_name}} {{core_full_name}} "
        "{{service_full_name}} {{has_app_run_body}} "
        "{{has_app_config_decl}}{{/component}}") ==
        "ORES_REFDATA_API REFDATA_API ores::refdata::api refdata api "
        "ores.refdata.api ores.refdata.core ores.refdata.service True False");
    CHECK(render(t, context, "{{component_overview.component.namespace}}") ==
        "ores::refdata::api");

    const auto flat = model::io::read_json(b, R"({"component":
        {"name": "iam"}})");
    const auto flat_context = codegen::ops::model_context(b, library, flat,
        "component_overview", "component");
    CHECK(render(t, flat_context,
        "{{#component}}{{namespace}}|{{segment}}|{{api_full_name}}"
        "{{/component}}") == "ores::iam||ores.iam.api");

    b.set(library, "product", "compass");
    const auto other = codegen::ops::model_context(b, library, flat,
        "component_overview", "component");
    CHECK(render(t, other,
        "{{product}} {{#component}}{{namespace}}|{{api_full_name}}"
        "{{/component}}") == "compass compass::iam|compass.iam.api");
}

TEST_CASE("a registry service gives every text and every list item as a SQL "
    "literal too, each single quote doubled", "[codegen][context]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto library = codegen::ops::library_values(b, "L", modeline_org,
        2026);
    const auto registry = model::io::read_json(b, R"({"service_registry": {
        "services": [{"name": "n", "replicas": 1, "enabled": true,
        "display_name": "a'b", "description": "c'd", "summary": "e''f",
        "email": "g'h", "psql_var": "i'j", "env_key": "k'l",
        "iam_role": "m'n", "account_var": "o'p", "role": "q'r",
        "vault_consumer": "s't", "password_secret": "u'v",
        "runtime": "w'x", "entry_point": "y'z",
        "depends_on": ["d'1"], "publisher_keys": ["k'1"],
        "placed_secrets": ["s'1"], "extra_args": ["a'1"],
        "dml_prefixes": [{"prefix": "p'1", "comment": "it's"}],
        "select_prefixes": [{"prefix": "p'2"}],
        "execute_prefixes": [{"prefix": "p'3"}],
        "select_tables": [{"ta'ble": "t'1"}]}]}})");
    const auto context = codegen::ops::model_context(b, library, registry,
        "service_registry", "service_registry");
    CHECK(render(t, context,
        "{{#service_registry.services}}"
        "{{display_name}} {{display_name_sql}}\n"
        "{{description}} {{description_sql}}\n"
        "{{summary}} {{summary_sql}}\n"
        "{{email}} {{email_sql}}\n"
        "{{psql_var}} {{psql_var_sql}}\n"
        "{{env_key}} {{env_key_sql}}\n"
        "{{iam_role}} {{iam_role_sql}}\n"
        "{{account_var}} {{account_var_sql}}\n"
        "{{role}} {{role_sql}}\n"
        "{{vault_consumer}} {{vault_consumer_sql}}\n"
        "{{password_secret}} {{password_secret_sql}}\n"
        "{{runtime}} {{runtime_sql}}\n"
        "{{entry_point}} {{entry_point_sql}}\n"
        "{{#depends_on}}{{name}} {{name_sql}}\n{{/depends_on}}"
        "{{#publisher_keys}}{{key}} {{key_sql}}\n{{/publisher_keys}}"
        "{{#placed_secrets}}{{name}} {{name_sql}}\n{{/placed_secrets}}"
        "{{#extra_args}}{{value}} {{value_sql}}\n{{/extra_args}}"
        "{{#dml_prefixes}}{{prefix}} {{prefix_sql}} {{comment}}\n"
        "{{/dml_prefixes}}"
        "{{#select_prefixes}}{{prefix}} {{prefix_sql}}\n{{/select_prefixes}}"
        "{{#execute_prefixes}}{{prefix}} {{prefix_sql}}\n"
        "{{/execute_prefixes}}"
        "{{#select_tables}}{{key}} {{key_sql}} {{value}} {{value_sql}}\n"
        "{{#pairs}}{{key}} {{key_sql}} {{value}} {{value_sql}}\n{{/pairs}}"
        "{{/select_tables}}"
        "{{/service_registry.services}}") ==
        "a'b a''b\nc'd c''d\ne''f e''''f\ng'h g''h\ni'j i''j\nk'l k''l\n"
        "m'n m''n\no'p o''p\nq'r q''r\ns't s''t\nu'v u''v\nw'x w''x\n"
        "y'z y''z\n"
        "d'1 d''1\nk'1 k''1\ns'1 s''1\na'1 a''1\n"
        "p'1 p''1 it's\np'2 p''2\np'3 p''3\n"
        "ta'ble ta''ble t'1 t''1\nta'ble ta''ble t'1 t''1\n");
}

/*
 * A name a context lacks is looked up in the contexts around it, so a
 * service that only left an absent field out would print the library's.
 */
TEST_CASE("a registry service without a text or a list gives the empty text "
    "and the empty list, whatever the context around it holds",
    "[codegen][context]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto library = codegen::ops::library_values(b, "L", modeline_org,
        2026);
    for (const auto key : {"display_name", "description", "summary", "email",
        "psql_var", "env_key", "iam_role", "account_var", "role",
        "vault_consumer", "password_secret", "runtime", "entry_point",
        "comment"}) {
        b.set(library, key, "outer");
        b.set(library, std::string(key) + "_sql", "outer");
    }
    for (const auto key : {"depends_on", "publisher_keys", "placed_secrets",
        "extra_args", "dml_prefixes", "select_prefixes", "execute_prefixes",
        "select_tables"})
        b.append(b.list(library, key), "outer");
    const auto registry = model::io::read_json(b, R"({"service_registry": {
        "services": [{"name": "n", "replicas": 1, "enabled": false,
        "dml_prefixes": [{"prefix": "p"}]}]}})");
    const auto context = codegen::ops::model_context(b, library, registry,
        "service_registry", "service_registry");
    CHECK(render(t, context,
        "{{#service_registry.services}}"
        "[{{display_name}}{{display_name_sql}}{{description}}"
        "{{description_sql}}{{summary}}{{summary_sql}}{{email}}{{email_sql}}"
        "{{psql_var}}{{psql_var_sql}}{{env_key}}{{env_key_sql}}{{iam_role}}"
        "{{iam_role_sql}}{{account_var}}{{account_var_sql}}{{role}}"
        "{{role_sql}}{{vault_consumer}}{{vault_consumer_sql}}"
        "{{password_secret}}{{password_secret_sql}}{{runtime}}"
        "{{runtime_sql}}{{entry_point}}{{entry_point_sql}}]"
        "[{{#depends_on}}x{{/depends_on}}{{#publisher_keys}}x"
        "{{/publisher_keys}}{{#placed_secrets}}x{{/placed_secrets}}"
        "{{#extra_args}}x{{/extra_args}}{{#select_prefixes}}x"
        "{{/select_prefixes}}{{#execute_prefixes}}x{{/execute_prefixes}}"
        "{{#select_tables}}x{{/select_tables}}]"
        "[{{#dml_prefixes}}{{prefix}}{{comment}}{{/dml_prefixes}}]"
        "[{{#has_database}}x{{/has_database}}{{#has_account}}x"
        "{{/has_account}}{{#uses_vault}}x{{/uses_vault}}{{#has_secrets}}x"
        "{{/has_secrets}}{{#enabled}}x{{/enabled}}]"
        "{{/service_registry.services}}") == "[][][p][]");
}

TEST_CASE("a registry service says whether it has a database, an account, "
    "a vault consumer and secrets", "[codegen][context]") {
    model::types::model_tables t;
    model::ops::builder b(t);
    const auto library = codegen::ops::library_values(b, "L", modeline_org,
        2026);
    const auto registry = model::io::read_json(b, R"({"service_registry": {
        "services": [
        {"name": "database", "replicas": 1, "psql_var": "d"},
        {"name": "account", "replicas": 1, "account_var": "a"},
        {"name": "vault", "replicas": 1, "vault_consumer": "v"},
        {"name": "keys", "replicas": 1, "publisher_keys": ["k"]},
        {"name": "placed", "replicas": 1, "placed_secrets": ["s"]},
        {"name": "none", "replicas": 1}]}})");
    const auto context = codegen::ops::model_context(b, library, registry,
        "service_registry", "service_registry");
    CHECK(render(t, context,
        "{{#service_registry.services}}{{name}}:"
        "{{#has_database}} database{{/has_database}}"
        "{{#has_account}} account{{/has_account}}"
        "{{#uses_vault}} vault{{/uses_vault}}"
        "{{#has_secrets}} secrets{{/has_secrets}}\n"
        "{{/service_registry.services}}") ==
        "database: database account\naccount: account\nvault: vault\n"
        "keys: secrets\nplaced: secrets\nnone:\n");
}
