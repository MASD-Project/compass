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
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "load_fixture.hpp"

namespace {

using compass::model::tests::checkout;
namespace types = compass::model::types;

constexpr std::string_view model_path =
    "projects/compass.db/modeling/compass.db.step_result.org";

const std::string retained_profile = R"org(#+title: Profile: Activity record
#+type: profile

* Assignments

| Feature  | Value |
|----------+-------|
| retained | true  |
)org";

std::string model(std::string_view flags, std::string_view outcome_extra,
    std::string_view rest = {}) {
    return std::string(R"org(#+title: compass.db.step_result
#+type: masd.codegen.entity
#+entity_singular: step_result
#+brief: The outcome of one step of a run.

* Flags
:PROPERTIES:
:product:  compass
:component: db
:schema:   activity
)org") + std::string(flags) + R"org(:END:

* Columns

** run
:PROPERTIES:
:type:         bigint
:primary_key:  true
:key_kind:     owner
:END:

** step_ord
:PROPERTIES:
:type:         integer
:primary_key:  true
:key_kind:     natural
:END:

** outcome
:PROPERTIES:
:type:    text
:values:  pass fail blocked skipped
)org" + std::string(outcome_extra) + R"org(:END:

** heading_ord
:PROPERTIES:
:type:      integer
:nullable:  true
:member:    heading
:END:

* Foreign keys

** run
:PROPERTIES:
:references:  activity.run
:on_delete:   cascade
:END:
)org" + std::string(rest);
}

checkout with(std::string source) {
    checkout c;
    c.add("projects/modeling/variability_activity_record.org",
        retained_profile);
    c.add(std::string(model_path), std::move(source));
    return c;
}

}

TEST_CASE("a masd.codegen.entity model reads into its table and row",
    "[ops][load][masd]") {
    const auto c = with(model(":profile:  activity-record\n",
        ":enum:    step_outcome\n", R"org(
* SQL

** Unique

| columns           |
|-------------------|
| run, heading_ord  |
)org"));
    REQUIRE(c.load_error(model_path).empty());
    const auto e = c.masd_entity(model_path);
    CHECK(e.schema == "activity");
    CHECK(e.row_type == "step_result_row");
    CHECK(e.retained);
    REQUIRE(e.columns.size() == 4);
    CHECK(e.columns[0].key == types::key_kind::owner);
    CHECK(e.columns[2].enum_name == "step_outcome");
    CHECK(e.columns[2].values.size() == 4);
    CHECK(e.columns[3].member == "heading");
    CHECK(e.columns[3].nullable);
    REQUIRE(e.foreign_keys.size() == 1);
    CHECK(e.foreign_keys[0].cascade);
    REQUIRE(e.uniques.size() == 1);
    CHECK(e.uniques[0] == std::vector<std::string>{"run", "heading_ord"});
}

TEST_CASE("a column's value list names its enumeration after the entity "
    "unless the model names it", "[ops][load][masd]") {
    const auto c = with(model("", ""));
    CHECK(c.masd_entity(model_path).columns[2].enum_name ==
        "step_result_outcome");
    CHECK_FALSE(c.masd_entity(model_path).retained);
}

TEST_CASE("a property the format does not have is a diagnostic",
    "[ops][load][masd]") {
    SECTION("on a column") {
        const auto c = with(model("", ":colour:  blue\n"));
        const auto error = c.load_error(model_path);
        CHECK(error.find("the column 'outcome' has the property 'colour'") !=
            std::string::npos);
    }
    SECTION("in * Flags") {
        const auto c = with(model(":tenant:  true\n", ""));
        CHECK(c.load_error(model_path).find(
            "* Flags has the property 'tenant'") != std::string::npos);
    }
    SECTION("as a value outside the property's list") {
        const auto c = with(model("", ":written_by:  someone\n"));
        CHECK(c.load_error(model_path).find("'someone'") !=
            std::string::npos);
    }
}

TEST_CASE("an unknown profile or one with an unknown feature is a "
    "diagnostic", "[ops][load][masd]") {
    SECTION("a profile with no page") {
        const auto c = with(model(":profile:  record-everything\n", ""));
        CHECK(c.load_error(model_path).find(
            "unknown profile 'record-everything'") != std::string::npos);
    }
    SECTION("a profile of ORE Studio's entities") {
        auto c = with(model(":profile:  simple-lookup\n", ""));
        c.add_modeling_documents();
        CHECK(c.load_error(model_path).find(
            "has the property 'has_tenant_id'") != std::string::npos);
    }
}

TEST_CASE("a foreign key or constraint on a column the model lacks is a "
    "diagnostic", "[ops][load][masd]") {
    const auto c = with(model("", "", R"org(
* SQL

** Unique

| columns      |
|--------------|
| run, steps   |
)org"));
    CHECK(c.load_error(model_path).find("names the column 'steps'") !=
        std::string::npos);
}

namespace {

constexpr std::string_view schema_path =
    "projects/compass.db/modeling/compass.db.schema.org";

std::string schema_model(std::string_view flags, std::string_view header,
    std::string_view rest = {}) {
    return std::string(R"org(#+title: compass.db.schema
#+type: masd.codegen.schema

* Flags
:PROPERTIES:
:product:    compass
:component:  db
)org") + std::string(flags) + R"org(:END:

* Schemas

| name     | )org" + std::string(header) + R"org( |
|----------+-------------|
| activity | The runs.   |
)org" + std::string(rest);
}

/**
 * @brief The diagnostic the entity model gives when @p rest follows its
 * foreign keys and @p outcome_extra is a property of its outcome column.
 */
std::string entity_error(std::string_view rest,
    std::string_view outcome_extra = {}, std::string_view flags = {}) {
    return with(model(flags, outcome_extra, rest)).load_error(model_path);
}

/**
 * @brief The diagnostic the entity model gives with @p column, a heading
 * and its drawer, among its columns.
 */
std::string column_error(std::string_view column) {
    auto source = model("", "");
    source.insert(source.find("** heading_ord"), std::string(column) + "\n");
    return with(std::move(source)).load_error(model_path);
}

bool has(const std::string& error, std::string_view text) {
    return error.find(text) != std::string::npos;
}

}

TEST_CASE("every closed list of the entity model refuses what it does not "
    "list", "[ops][load][masd]") {
    SECTION("a misspelt top-level section") {
        CHECK(has(entity_error(R"org(
* Foreign key

** step_ord
:PROPERTIES:
:references:  activity.step
:END:
)org"), "the model has the section '* Foreign key', which a "
            "masd.codegen.entity model does not have"));
    }
    SECTION("a top-level section stated twice") {
        CHECK(has(entity_error(R"org(
* Foreign keys

** step_ord
:PROPERTIES:
:references:  activity.step
:END:
)org"), "the model states the section '* Foreign keys' twice"));
    }
    SECTION("a section under * SQL") {
        CHECK(has(entity_error("\n* SQL\n\n** Triggers\n"),
            "* SQL has the section 'Triggers'"));
    }
    SECTION("a column of the Indexes table") {
        CHECK(has(entity_error(R"org(
* SQL

** Indexes

| name | columns | colour |
|------+---------+--------|
| run  | run     | blue   |
)org"), "the Indexes table has the column 'colour'"));
    }
    SECTION("a column of the Checks table") {
        CHECK(has(entity_error(R"org(
* SQL

** Checks

| sql      |
|----------|
| run > 0  |
)org"), "the Checks table has the column 'sql'"));
    }
    SECTION("a column of the Unique table") {
        CHECK(has(entity_error(R"org(
* SQL

** Unique

| cols |
|------|
| run  |
)org"), "the Unique table has the column 'cols'"));
    }
    SECTION("an index with no name") {
        CHECK(has(entity_error(R"org(
* SQL

** Indexes

| name | columns |
|------+---------|
|      | run     |
)org"), "an index states no name or no columns"));
    }
    SECTION("an opclass on an index of several columns") {
        CHECK(has(entity_error(R"org(
* SQL

** Indexes

| name | columns       | opclass          |
|------+---------------+------------------|
| both | run, step_ord | text_pattern_ops |
)org"), "the index 'both' states an opclass on more than one column"));
    }
    SECTION("a property of a foreign key") {
        CHECK(has(entity_error(R"org(
** step_ord
:PROPERTIES:
:references:  activity.step
:on_update:   cascade
:END:
)org"), "the foreign key 'step_ord' has the property 'on_update'"));
    }
    SECTION("an on_delete other than cascade") {
        CHECK(has(entity_error(R"org(
** step_ord
:PROPERTIES:
:references:  activity.step
:on_delete:   restrict
:END:
)org"), "the foreign key 'step_ord''s on_delete is 'restrict'"));
    }
    SECTION("the property computed, which written_by replaced") {
        CHECK(has(entity_error({}, ":computed:  writer\n"),
            "has the property 'computed'"));
    }
    SECTION("a value that cannot name an enumerator") {
        CHECK(has(column_error(R"org(** state
:PROPERTIES:
:type:    text
:values:  in-progress done
:END:
)org"), "the column 'state' has the value 'in-progress', which cannot "
            "name an enumerator"));
    }
    SECTION("a default outside the column's values") {
        CHECK(entity_error({}, ":default:  'pass'\n").empty());
        CHECK(has(entity_error({}, ":default:  'passed'\n"),
            "the column 'outcome' defaults to 'passed', which is not among "
            "its values"));
    }
}

TEST_CASE("a column the entity model states wrongly is a diagnostic",
    "[ops][load][masd]") {
    SECTION("stated twice") {
        CHECK(has(column_error(R"org(** run
:PROPERTIES:
:type:  bigint
:END:
)org"), "the column 'run' is stated twice"));
    }
    SECTION("a key_kind on a column that is not a primary key") {
        CHECK(has(entity_error({}, ":key_kind:  natural\n"),
            "the column 'outcome' has a key_kind but is not a primary key"));
    }
    SECTION("values on a column that is not text") {
        CHECK(has(column_error(R"org(** count
:PROPERTIES:
:type:    integer
:values:  one two
:END:
)org"), "the column 'count' has values but is not text"));
    }
}

TEST_CASE("the profile bookkeeping marks a table schema.sql leaves out",
    "[ops][load][masd]") {
    auto c = with(model(":profile:  bookkeeping\n", ""));
    c.add("projects/modeling/variability_bookkeeping.org",
        R"org(#+title: Profile: Bookkeeping
#+type: profile

* Assignments

| Feature     | Value |
|-------------+-------|
| bookkeeping | true  |
)org");
    REQUIRE(c.load_error(model_path).empty());
    CHECK(c.masd_entity(model_path).bookkeeping);
    CHECK_FALSE(with(model("", "")).masd_entity(model_path).bookkeeping);
}

TEST_CASE("every closed list of the schema model refuses what it does not "
    "list", "[ops][load][masd]") {
    const auto error = [](std::string source) {
        checkout c;
        c.add(std::string(schema_path), std::move(source));
        return c.load_error(schema_path);
    };
    CHECK(error(schema_model("", "description")).empty());
    SECTION("a misspelt top-level section") {
        CHECK(has(error(schema_model("", "description",
            "\n* Function\n")), "the model has the section '* Function', "
            "which a masd.codegen.schema model does not have"));
    }
    SECTION("a property in * Flags") {
        CHECK(has(error(schema_model(":schema:  activity\n", "description")),
            "* Flags has the property 'schema'"));
    }
    SECTION("a column of the Schemas table") {
        CHECK(has(error(schema_model("", "created_by ")),
            "the Schemas table has the column 'created_by'"));
    }
    SECTION("no schema") {
        CHECK(has(error(R"org(#+title: compass.db.schema
#+type: masd.codegen.schema

* Schemas
)org"), "the model names no schema under * Schemas"));
    }
}

TEST_CASE("the component model refuses a section it does not have",
    "[ops][load][masd]") {
    checkout c;
    constexpr std::string_view path =
        "projects/compass.db/modeling/compass.db.component.org";
    c.add(std::string(path), R"org(#+title: compass.db.component
#+type: masd.codegen.component

* Flags
:PROPERTIES:
:product:    compass
:component:  db
:END:

* Physical spaces
)org");
    CHECK(has(c.load_error(path), "the model has the section "
        "'* Physical spaces', which a masd.codegen.component model does not "
        "have"));
}
