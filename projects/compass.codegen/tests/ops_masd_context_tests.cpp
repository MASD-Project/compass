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
#include "compass.codegen/ops/masd_context.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.codegen/ops/compile.hpp"
#include "compass.codegen/ops/context.hpp"
#include "compass.codegen/ops/output.hpp"
#include "compass.model/ops/load.hpp"

namespace {

namespace mtypes = compass::model::types;
using namespace compass::codegen;
using Catch::Matchers::ContainsSubstring;
using compass::model::ops::model_error;

mtypes::masd_column column(std::string name, std::string type) {
    mtypes::masd_column c;
    c.name = name;
    c.member = std::move(name);
    c.sql_type = std::move(type);
    return c;
}

mtypes::masd_entity table(std::string schema, std::string entity) {
    mtypes::masd_entity e;
    e.product = "compass";
    e.component = "db";
    e.schema = std::move(schema);
    e.row_type = entity + "_row";
    e.entity = std::move(entity);
    return e;
}

/**
 * @brief The template of the MASD library that compass ships, as its
 * archetype page tangles it.
 */
std::string library_template(const std::string& name) {
    std::ifstream is(std::string(COMPASS_MASD_TEMPLATES_DIR) + "/" + name,
        std::ios::binary);
    REQUIRE(is);
    return {std::istreambuf_iterator<char>(is), {}};
}

/**
 * @brief The bytes of the expected output @p name under data/masd.
 */
std::string golden(const std::string& name) {
    std::ifstream is(std::string(COMPASS_CODEGEN_TEST_DATA_DIR) + "/masd/" +
        name, std::ios::binary);
    REQUIRE(is);
    return {std::istreambuf_iterator<char>(is), {}};
}

/**
 * @brief @p name rendered from the context @p make builds.
 */
template <typename Make>
std::string rendered(const std::string& name, Make make) {
    mtypes::model_tables tables;
    compass::model::ops::builder b(tables);
    const auto library = ops::library_values(b, "Licence.", "", 2026);
    const auto context = make(b, library);
    std::string out;
    ops::render_output(out, name, ops::compile(library_template(name)),
        tables, context);
    return out;
}

/**
 * @brief A run of a campaign: an identity key, a now() default the
 * database writes, a nullable value list and a foreign key.
 */
mtypes::masd_entity run() {
    auto e = table("activity", "run");
    e.retained = true;
    auto id = column("id", "bigint");
    id.primary_key = true;
    id.key = mtypes::key_kind::identity;
    auto campaign = column("campaign", "bigint");
    auto started = column("started_at", "timestamptz");
    started.default_value = "now()";
    started.writer = mtypes::written_by::database;
    auto outcome = column("outcome", "text");
    outcome.nullable = true;
    outcome.values = {"passed", "failed"};
    outcome.enum_name = "run_outcome";
    e.columns = {id, campaign, started, outcome};
    e.foreign_keys = {{"campaign", "activity.campaign", false}};
    e.indexes = {{"campaign", {"campaign"}, false, "", "", ""}};
    return e;
}

mtypes::masd_entity campaign() {
    auto e = table("activity", "campaign");
    auto id = column("id", "bigint");
    id.primary_key = true;
    id.key = mtypes::key_kind::identity;
    e.columns = {id, column("story_id", "text"), column("environment", "text")};
    e.uniques = {{"environment", "story_id"}};
    return e;
}

/**
 * @brief A heading of a document: an owner's hash and an ord as its key,
 * a member named apart from its column, and a value list with a default.
 */
mtypes::masd_entity heading() {
    auto e = table("corpus", "heading");
    auto hash = column("hash", "bytea");
    hash.cpp_type = "store::types::blob_id";
    hash.primary_key = true;
    hash.key = mtypes::key_kind::content_hash;
    auto ord = column("ord", "integer");
    ord.primary_key = true;
    ord.key = mtypes::key_kind::ord;
    auto parent = column("parent_ord", "integer");
    parent.member = "parent";
    parent.nullable = true;
    auto state = column("state", "text");
    state.values = {"open", "closed"};
    state.default_value = "'closed'";
    state.enum_name = "heading_state";
    auto tags = column("tags", "text[]");
    e.columns = {hash, ord, parent, state, tags};
    e.indexes = {{"tags", {"tags"}, false, "gin", "", "parent_ord > 0"}};
    return e;
}

}

TEST_CASE("schema.sql creates each table after the tables it references",
    "[codegen][masd]") {
    mtypes::masd_schema s;
    s.schemas = {"activity"};
    s.functions = {"CREATE FUNCTION activity.f() RETURNS int "
        "LANGUAGE sql AS $$ SELECT 1 $$;\n"};
    auto attached = table("activity", "attached");
    attached.columns = {column("run", "bigint")};
    attached.foreign_keys = {{"run", "activity.run", true}};
    auto bookkeeping = table("other", "ignored");
    bookkeeping.bookkeeping = true;
    const std::vector tables{attached, run(), campaign(), bookkeeping};
    const auto sql = rendered("masd_sql_schema.sql.mustache",
        [&](auto& b, auto library) {
            return ops::masd_schema_context(b, library, s, tables);
        });
    const auto at = [&](std::string_view text) { return sql.find(text); };
    CHECK(at("CREATE SCHEMA activity;") < at("CREATE TABLE activity.campaign"));
    CHECK(at("CREATE TABLE activity.campaign") < at("CREATE TABLE activity.run"));
    CHECK(at("CREATE TABLE activity.run") <
        at("CREATE TABLE activity.attached"));
    CHECK_THAT(sql, ContainsSubstring(
        "    run bigint NOT NULL REFERENCES activity.run ON DELETE CASCADE\n"));
    CHECK(at("CREATE FUNCTION") > at("CREATE TABLE activity.run"));
    CHECK(at("other.ignored") == std::string::npos);
    CHECK_THAT(sql, ContainsSubstring(
        "    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,\n"
        "    story_id text NOT NULL,\n"
        "    environment text NOT NULL,\n"
        "    UNIQUE (environment, story_id)\n);"));
    CHECK_THAT(sql, ContainsSubstring(
        "-- activity.run is retained: its rows exist nowhere else"));
    CHECK_THAT(sql, ContainsSubstring(
        "    campaign bigint NOT NULL REFERENCES activity.campaign,\n"
        "    started_at timestamptz NOT NULL DEFAULT now(),\n"
        "    outcome text CHECK (outcome IN ('passed', 'failed'))\n);"));
    CHECK_THAT(sql, ContainsSubstring(
        "CREATE INDEX run_campaign ON activity.run (campaign);"));
}

TEST_CASE("schema.sql refuses tables that reference each other",
    "[codegen][masd]") {
    mtypes::masd_schema s;
    s.schemas = {"activity"};
    auto a = campaign();
    a.foreign_keys = {{"story_id", "activity.run", false}};
    const std::vector tables{run(), a};
    mtypes::model_tables t;
    compass::model::ops::builder b(t);
    CHECK_THROWS_AS(ops::masd_schema_context(b, b.detached_object(), s,
        tables), model_error);
}

TEST_CASE("schema.sql refuses a table in a schema it does not list unless "
    "the table is bookkeeping", "[codegen][masd]") {
    mtypes::masd_schema s;
    s.schemas = {"activity"};
    auto misspelt = campaign();
    misspelt.schema = "activty";
    mtypes::model_tables t;
    compass::model::ops::builder b(t);
    const std::vector tables{run(), misspelt};
    CHECK_THROWS_MATCHES(ops::masd_schema_context(b, b.detached_object(), s,
        tables), model_error, Catch::Matchers::MessageMatches(
        ContainsSubstring("the table activty.campaign is in the schema "
            "activty, which the schema model does not list")));
    misspelt.bookkeeping = true;
    const std::vector kept{campaign(), misspelt};
    CHECK_NOTHROW(ops::masd_schema_context(b, b.detached_object(), s, kept));
}

TEST_CASE("schema.sql and a row's headers render whole as the fixture "
    "states them", "[codegen][masd]") {
    mtypes::masd_schema s;
    s.schemas = {"corpus", "activity"};
    s.functions = {"CREATE FUNCTION activity.f() RETURNS int "
        "LANGUAGE sql AS $$ SELECT 1 $$;\n"};
    auto attached = table("activity", "attached");
    attached.columns = {column("run", "bigint")};
    attached.foreign_keys = {{"run", "activity.run", true}};
    const std::vector tables{attached, run(), campaign(), heading()};
    CHECK(rendered("masd_sql_schema.sql.mustache", [&](auto& b, auto library) {
        return ops::masd_schema_context(b, library, s, tables);
    }) == golden("schema.sql"));

    const compass::model::ops::custom_types custom{
        {"store::types::blob_id", "\"compass.store/types/blob_id.hpp\""}};
    const auto make = [&](auto& b, auto library) {
        return ops::masd_entity_context(b, library, heading(), custom, {});
    };
    CHECK(rendered("masd_cpp_row.hpp.mustache", make) ==
        golden("heading_row.hpp"));
    CHECK(rendered("masd_cpp_copy.hpp.mustache", make) ==
        golden("heading_copy.hpp"));
    CHECK(rendered("masd_cpp_copy.cpp.mustache", make) ==
        golden("heading_copy.cpp"));
}

TEST_CASE("a custom type's header is included for that type, not for a "
    "longer name it begins", "[codegen][masd]") {
    auto e = table("geo", "site");
    auto where = column("location", "bytea");
    where.cpp_type = "geo::pointer";
    e.columns = {where};
    const compass::model::ops::custom_types custom{
        {"geo::point", "\"geo/point.hpp\""}};
    const auto row = rendered("masd_cpp_row.hpp.mustache",
        [&](auto& b, auto library) {
            return ops::masd_entity_context(b, library, e, custom, {});
        });
    CHECK(row.find("geo/point.hpp") == std::string::npos);
    CHECK_THAT(row, ContainsSubstring("    geo::pointer location;\n"));
}

TEST_CASE("a composite key, a partial index and a value list render as "
    "PostgreSQL states them", "[codegen][masd]") {
    mtypes::masd_schema s;
    s.schemas = {"corpus"};
    const std::vector tables{heading()};
    const auto sql = rendered("masd_sql_schema.sql.mustache",
        [&](auto& b, auto library) {
            return ops::masd_schema_context(b, library, s, tables);
        });
    CHECK_THAT(sql, ContainsSubstring(
        "    state text NOT NULL DEFAULT 'closed' CHECK (state IN ('open', "
        "'closed')),\n"));
    CHECK_THAT(sql, ContainsSubstring("    PRIMARY KEY (hash, ord)\n);"));
    CHECK_THAT(sql, ContainsSubstring("CREATE INDEX heading_tags ON "
        "corpus.heading USING gin (tags) WHERE parent_ord > 0;"));
}

TEST_CASE("a row holds what the row writes, and its key columns are the "
    "COPY writer's arguments", "[codegen][masd]") {
    const compass::model::ops::custom_types custom{
        {"store::types::blob_id", "\"compass.store/types/blob_id.hpp\""}};
    const auto make = [&](auto& b, auto library) {
        return ops::masd_entity_context(b, library, heading(), custom, {});
    };
    const auto row = rendered("masd_cpp_row.hpp.mustache", make);
    CHECK_THAT(row, ContainsSubstring(
        "struct heading_row {\n"
        "    std::optional<std::int32_t> parent;\n"
        "    heading_state state = heading_state::closed;\n"
        "    std::vector<std::string> tags;\n"
        "\n"
        "    bool operator==(const heading_row&) const = default;\n"
        "};"));
    CHECK_THAT(row, ContainsSubstring(
        "constexpr std::optional<heading_state> heading_state_of("));
    CHECK_THAT(row, ContainsSubstring("#include <cstdint>\n#include "
        "<optional>\n#include <string>\n#include <string_view>\n#include "
        "<vector>\n\nnamespace compass::db::types {"));

    const auto header = rendered("masd_cpp_copy.hpp.mustache", make);
    CHECK_THAT(header, ContainsSubstring(
        "inline constexpr std::string_view heading_copy_columns =\n"
        "    \"hash, ord, parent_ord, state, tags\";"));
    CHECK_THAT(header, ContainsSubstring(
        "void write_copy(ops::copy_writer& w,\n"
        "    const store::types::blob_id& hash,\n"
        "    std::size_t ord,\n"
        "    const types::heading_row& r);"));
    CHECK_THAT(header, ContainsSubstring(
        "#include \"compass.store/types/blob_id.hpp\""));

    const auto impl = rendered("masd_cpp_copy.cpp.mustache", make);
    CHECK_THAT(impl, ContainsSubstring(
        "    w.field(hash);\n    w.field(ord);\n    w.field(r.parent);\n"
        "    w.field(r.state);\n    w.field(r.tags);\n    w.end();"));
}

TEST_CASE("a SQL type with no C++ type is refused unless the model states "
    "one", "[codegen][masd]") {
    auto e = table("corpus", "section");
    e.columns = {column("tsv", "tsvector")};
    mtypes::model_tables t;
    compass::model::ops::builder b(t);
    CHECK_THROWS_MATCHES(ops::masd_entity_context(b, b.detached_object(), e,
        {}, {}), model_error, Catch::Matchers::MessageMatches(
        ContainsSubstring("the column 'tsv' of corpus.section is of SQL type "
            "tsvector")));
    e.columns[0].writer = mtypes::written_by::writer;
    CHECK_NOTHROW(ops::masd_entity_context(b, b.detached_object(), e, {}, {}));
}

namespace {

mtypes::masd_field message_field(std::string name, std::string type,
    std::vector<std::string> values = {}, std::string encoding = "",
    mtypes::http_in in = mtypes::http_in::none) {
    mtypes::masd_field f;
    f.name = std::move(name);
    f.cpp_type = std::move(type);
    f.values = std::move(values);
    f.encoding = std::move(encoding);
    f.http_in = in;
    return f;
}

mtypes::masd_message message(std::string name,
    std::vector<mtypes::masd_field> fields, std::string method = "") {
    mtypes::masd_message m;
    m.name = std::move(name);
    m.fields = std::move(fields);
    if (!method.empty()) {
        m.http_method = std::move(method);
        m.http_path = "/v1/{environment}/x";
    }
    return m;
}

mtypes::masd_operation writes_model() {
    mtypes::masd_operation op;
    op.component = "http";
    op.entity = "writes";
    op.ns = "compass::http::messages";
    op.includes = {"<vector>", "<string>"};
    op.messages = {
        message("start_response",
            {message_field("steps", "std::vector<run_step>"),
             message_field("outcome", "std::optional<step_outcome>",
                 {"pass", "fail"})}),
        message("run_step",
            {message_field("ord", "std::int32_t"),
             message_field("outcome", "step_outcome", {"pass", "fail"}),
             message_field("bytes", "std::string", {}, "base64")})};
    return op;
}

}

TEST_CASE("an operation's messages follow the messages they hold, declare "
    "each enumeration once and carry base64 as bytes", "[codegen][masd]") {
    const auto op = writes_model();
    const auto header = rendered("masd_cpp_protocol.hpp.mustache",
        [&](auto& b, auto library) {
            return ops::masd_operation_context(b, library, op, "compass",
                "db");
        });
    CHECK(header.find("struct run_step {") <
        header.find("struct start_response {"));
    CHECK_THAT(header, ContainsSubstring(
        "#include <optional>\n#include <stdexcept>\n#include <string>\n"
        "#include <string_view>\n#include <type_traits>\n#include <vector>\n"));
    CHECK_THAT(header, ContainsSubstring(
        "enum class step_outcome { pass, fail };"));
    CHECK(header.find("enum class step_outcome") ==
        header.rfind("enum class step_outcome"));
    CHECK_THAT(header, ContainsSubstring("    step_outcome outcome{};\n"
        "    compass::db::codec::base64_bytes bytes;\n"));
    CHECK_THAT(header, ContainsSubstring(
        "#include \"compass.db/codec/base64.hpp\""));
    CHECK_THAT(header, ContainsSubstring(
        "struct wire_traits<compass::http::messages::run_step> {"));
}

TEST_CASE("an operation's enumerations are named by their fields' types and "
    "agree across the models of one namespace", "[codegen][masd]") {
    mtypes::model_tables t;
    compass::model::ops::builder b(t);
    SECTION("two fields of one model that disagree") {
        auto op = writes_model();
        op.messages.push_back(message("other",
            {message_field("outcome", "step_outcome", {"pass", "blocked"})}));
        CHECK_THROWS_AS(ops::masd_operation_context(b, b.detached_object(),
            op, "compass", "db"), std::runtime_error);
    }
    SECTION("a string field that lists values holds an enumeration of them") {
        auto op = writes_model();
        auto format = message_field("format", "std::optional<std::string>",
            {"html", "org"});
        format.default_value = "\"org\"";
        op.messages.push_back(message("other", {format}));
        const auto header = rendered("masd_cpp_protocol.hpp.mustache",
            [&](auto& builder, auto library) {
                return ops::masd_operation_context(builder, library, op,
                    "compass", "db");
            });
        CHECK_THAT(header, ContainsSubstring(
            "enum class other_format { html, org };"));
        CHECK_THAT(header, ContainsSubstring(
            "    std::optional<other_format> format = other_format::org;\n"));
    }
    SECTION("values on a type that is neither a string nor an enumeration") {
        auto op = writes_model();
        op.messages.push_back(message("other",
            {message_field("count", "std::int32_t", {"1", "2"})}));
        CHECK_THROWS_WITH(ops::masd_operation_context(b, b.detached_object(),
            op, "compass", "db"), ContainsSubstring("other.count lists "
            ":values: on std::int32_t"));
    }
    SECTION("two models of one namespace that disagree") {
        auto sibling = writes_model();
        sibling.messages[0].fields[1].values = {"pass", "fail", "skipped"};
        sibling.messages[1].fields[1].values = {"pass", "fail", "skipped"};
        const ops::sibling_operation siblings[] = {
            {"projects/compass.http/modeling/other.org", sibling}};
        CHECK_THROWS_WITH(ops::masd_operation_context(b, b.detached_object(),
            writes_model(), "compass", "db", siblings), ContainsSubstring(
            "compass::http::messages::step_outcome lists pass, fail here "
            "and pass, fail, skipped in "
            "projects/compass.http/modeling/other.org"));
        sibling.ns = "compass::other";
        const ops::sibling_operation elsewhere[] = {
            {"projects/compass.http/modeling/other.org", sibling}};
        CHECK_NOTHROW(ops::masd_operation_context(b, b.detached_object(),
            writes_model(), "compass", "db", elsewhere));
    }
}

TEST_CASE("a routed request states which fields a document may leave out "
    "and the shape of its body", "[codegen][masd]") {
    auto op = writes_model();
    auto limit = message_field("limit", "std::uint32_t", {}, "",
        mtypes::http_in::query);
    limit.default_value = "20";
    auto q = message_field("q", "std::string", {}, "", mtypes::http_in::query);
    q.required = false;
    auto ord = message_field("ord", "std::int32_t", {}, "",
        mtypes::http_in::path);
    ord.default_value = "0";
    op.messages.push_back(message("note_request",
        {message_field("environment", "std::string", {}, "",
             mtypes::http_in::path),
         ord, limit, q,
         message_field("text", "std::string", {}, "", mtypes::http_in::body),
         message_field("tags", "std::vector<std::string>", {}, "",
             mtypes::http_in::body),
         message_field("step", "run_step", {}, "", mtypes::http_in::body)},
        "post"));
    const auto make = [&](auto& b, auto library) {
        return ops::masd_operation_context(b, library, op, "compass", "db");
    };
    const auto header = rendered("masd_cpp_protocol.hpp.mustache", make);
    CHECK_THAT(header, ContainsSubstring(
        "field{\"environment\", &note_request::environment},\n"
        "        ::compass::db::codec::field{\"ord\", &note_request::ord},\n"
        "        ::compass::db::codec::field{\"limit\", &note_request::limit, true},\n"
        "        ::compass::db::codec::field{\"q\", &note_request::q, true},\n"
        "        ::compass::db::codec::field{\"text\", &note_request::text},\n"
        "        ::compass::db::codec::field{\"tags\", &note_request::tags, true},\n"
        "        ::compass::db::codec::field{\"step\", &note_request::step, true},\n"));
    CHECK_THAT(header, ContainsSubstring(
        "body_fields(std::type_identity<note_request>) {\n"
        "    return ::compass::db::codec::field_list{\n"
        "        ::compass::db::codec::field{\"text\", &note_request::text},\n"
        "        ::compass::db::codec::field{\"tags\", &note_request::tags, true},\n"
        "        ::compass::db::codec::field{\"step\", &note_request::step, true},\n"
        "    };"));
    CHECK(header.find("body_fields(std::type_identity<run_step>)") ==
        std::string::npos);
    CHECK_THAT(header, ContainsSubstring(
        "static compass::http::messages::note_request read_body_json("));
    const auto impl = rendered("masd_cpp_protocol.cpp.mustache", make);
    CHECK_THAT(impl, ContainsSubstring("return json_schema(body_fields("
        "std::type_identity<compass::http::messages::note_request>{}));"));
}

TEST_CASE("a routed request binds each field where :http_in: puts it and "
    "declares its route", "[codegen][masd]") {
    mtypes::masd_operation op;
    op.component = "http";
    op.entity = "queries";
    op.ns = "compass::http::messages";
    auto limit = message_field("limit", "std::uint32_t");
    limit.default_value = "50";
    limit.http_name = "max";
    auto tags = message_field("tags", "std::vector<std::string>");
    tags.http_name = "tag";
    tags.description = "A tag each page has.";
    auto q = message_field("q", "std::string", {}, "", mtypes::http_in::query);
    q.description = "The \"words\" to find.";
    auto search = message("search_request",
        {message_field("environment", "std::string", {}, "",
             mtypes::http_in::path),
         q,
         message_field("filter", "filter", {}, "", mtypes::http_in::query),
         message_field("note", "std::string", {}, "", mtypes::http_in::body)},
        "post");
    search.http_path = "/v1/{environment}/search";
    search.response = "search_response";
    search.description = "Sections \"matching\" a query.";
    search.route = {"search_documents", "documents", "document", false, false,
        false, "Search", "view", ""};
    op.messages = {
        message("filter",
            {message_field("type", "std::optional<std::string>"), limit,
             tags}),
        search, message("search_response", {})};

    const auto impl = rendered("masd_cpp_http_routes.cpp.mustache",
        [&](auto& b, auto library) {
            return ops::masd_operation_context(b, library, op, "compass",
                "db");
        });
    CHECK_THAT(impl, ContainsSubstring(
        "    b.body(r);\n"
        "    b.path(\"environment\", r.environment);\n"
        "    b.query(\"q\", r.q, true);\n"
        "    b.query(\"type\", r.filter.type, false);\n"
        "    b.query(\"max\", r.filter.limit, false);\n"
        "    b.query(\"tag\", r.filter.tags, false);\n"
        "    b.finish();\n"));
    CHECK_THAT(impl, ContainsSubstring(
        "r.add_route(r.post(\"/v1/{environment}/search\")\n"
        "        .summary(\"Search\")\n"
        "        .description(\"Sections \\\"matching\\\" a query.\")\n"
        "        .catalogue(\"search_documents\", \"documents\", \"document\", "
        "false)\n"
        "        .caller(domain::caller_need::view)\n"
        "        .query_param(\"q\", \"string\", \"\", true, "
        "\"The \\\"words\\\" to find.\")\n"
        "        .query_param(\"type\", \"string\", \"\", false, \"\")\n"
        "        .query_param(\"max\", \"integer\", \"\", false, \"\")\n"
        "        .query_array(\"tag\", \"string\", false, "
        "\"A tag each page has.\")\n"
        "        .body<compass::http::messages::search_request>()\n"));
    CHECK_THAT(impl, ContainsSubstring(
        ".response<compass::http::messages::search_response>()"));
    CHECK(impl.find("no_body") == std::string::npos);
    CHECK(impl.find("bind_filter") == std::string::npos);
    CHECK(impl.find("bind_search_response") == std::string::npos);

    const auto header = rendered("masd_cpp_http_routes.hpp.mustache",
        [&](auto& b, auto library) {
            return ops::masd_operation_context(b, library, op, "compass",
                "db");
        });
    CHECK_THAT(header, ContainsSubstring(
        "using search_documents_handler = std::function<"
        "compass::http::messages::search_response(\n"
        "    const domain::caller&, const "
        "compass::http::messages::search_request&)>;"));
    CHECK_THAT(header, ContainsSubstring(
        "@brief Adds POST /v1/{environment}/search, the tool "
        "search_documents"));

    CHECK_THAT(impl, ContainsSubstring(
        "        .tool_call([h](const domain::caller& c, std::string_view "
        "arguments) {\n"
        "            return net::call_tool<compass::http::messages::"
        "search_request>(c, arguments, h);\n"));
    CHECK(impl.find(".destructive()") == std::string::npos);
    CHECK(impl.find(".idempotent()") == std::string::npos);

    const auto hinted = [&](bool writes) {
        auto hinted_op = op;
        auto& route = hinted_op.messages[1].route;
        route.writes = writes;
        route.destructive = true;
        route.idempotent = true;
        return rendered("masd_cpp_http_routes.cpp.mustache",
            [&](auto& b, auto library) {
                return ops::masd_operation_context(b, library, hinted_op,
                    "compass", "db");
            });
    };
    CHECK_THAT(hinted(true), ContainsSubstring(
        "\"document\", true)\n"
        "        .destructive()\n"
        "        .idempotent()\n"
        "        .caller("));
    const auto read = hinted(false);
    CHECK(read.find(".destructive()") == std::string::npos);
    CHECK(read.find(".idempotent()") == std::string::npos);
}

TEST_CASE("a streamed route's handler answers the response itself and it is "
    "no tool", "[codegen][masd]") {
    mtypes::masd_operation op;
    op.component = "http";
    op.entity = "agent";
    op.ns = "compass::http::messages";
    auto ask = message("agent_request",
        {message_field("environment", "std::string", {}, "",
             mtypes::http_in::path),
         message_field("q", "std::string", {}, "", mtypes::http_in::query)},
        "get");
    ask.http_path = "/v1/{environment}/agent";
    ask.route = {"ask_agent", "documents", "agent", false, false, false,
        "Ask", "view", "", true};
    op.messages = {ask};
    const auto render = [&](const std::string& name) {
        return rendered(name, [&](auto& b, auto library) {
            return ops::masd_operation_context(b, library, op, "compass",
                "db");
        });
    };

    const auto header = render("masd_cpp_http_routes.hpp.mustache");
    CHECK_THAT(header, ContainsSubstring(
        "using ask_agent_handler = std::function<domain::http_response(\n"
        "    const domain::caller&, const "
        "compass::http::messages::agent_request&)>;"));
    const auto impl = render("masd_cpp_http_routes.cpp.mustache");
    CHECK_THAT(impl, ContainsSubstring(
        "        .input<compass::http::messages::agent_request>()\n"
        "        .no_tool()\n"
        "        .stream()\n"
        "        .handler("));
    CHECK(impl.find("tool_call") == std::string::npos);
    CHECK(impl.find(".response<") == std::string::npos);
}

TEST_CASE("a row's JSON codec states the row's members and the text form "
    "of each enumeration", "[codegen][masd]") {
    auto e = heading();
    auto source = column("source", "bytea");
    source.cpp_type = "store::types::blob_id";
    e.columns.push_back(source);
    const compass::model::ops::custom_types custom{
        {"store::types::blob_id", "\"compass.store/types/blob_id.hpp\""}};
    const compass::model::ops::custom_types text_forms{
        {"store::types::blob_id", "\"compass.db/codec/blob_id_form.hpp\""}};
    const auto make = [&](auto& b, auto library) {
        return ops::masd_entity_context(b, library, e, custom, text_forms);
    };
    const auto header = rendered("masd_cpp_json.hpp.mustache", make);
    CHECK_THAT(header, ContainsSubstring(
        "    return ::compass::db::codec::field_list{\n"
        "        ::compass::db::codec::field{\"parent\", &heading_row::parent},\n"
        "        ::compass::db::codec::field{\"state\", &heading_row::state},\n"
        "        ::compass::db::codec::field{\"tags\", &heading_row::tags},\n"
        "        ::compass::db::codec::field{\"source\", &heading_row::source},\n"
        "    };"));
    CHECK_THAT(header, ContainsSubstring(
        "struct text_form<compass::db::types::heading_state> {"));
    CHECK_THAT(header, ContainsSubstring(
        "names[] = { \"open\", \"closed\" };"));
    CHECK_THAT(header, ContainsSubstring("is not one of open, closed\");"));
    CHECK_THAT(header, ContainsSubstring(
        "#include \"compass.db/codec/blob_id_form.hpp\"\n"));
    CHECK_THAT(header, ContainsSubstring(
        "struct wire_traits<compass::db::types::heading_row> {"));

    const auto impl = rendered("masd_cpp_json.cpp.mustache", make);
    CHECK_THAT(impl, ContainsSubstring(
        "return object::read_json<compass::db::types::heading_row>(text);"));
}

TEST_CASE("an operation whose messages hold each other is a diagnostic "
    "about the model", "[codegen][masd]") {
    auto op = writes_model();
    op.messages = {message("a", {message_field("b", "b")}),
        message("b", {message_field("a", "std::optional<a>")})};
    mtypes::model_tables t;
    compass::model::ops::builder b(t);
    CHECK_THROWS_MATCHES(ops::masd_operation_context(b, b.detached_object(),
        op, "compass", "db"), model_error, Catch::Matchers::MessageMatches(
        ContainsSubstring("hold each other in a cycle")));
}
