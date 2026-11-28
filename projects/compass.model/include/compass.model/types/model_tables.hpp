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
#ifndef COMPASS_MODEL_TYPES_MODEL_TABLES_HPP
#define COMPASS_MODEL_TYPES_MODEL_TABLES_HPP

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>
#include "compass.org/types/column.hpp"
#include "compass.org/types/handle.hpp"

namespace compass::model::types {

using compass::org::types::column;

using model_id = compass::org::types::handle<struct model_tag>;
using value_id = compass::org::types::handle<struct value_tag>;
using text_id = compass::org::types::handle<struct text_tag>;

/**
 * @brief The codegen model types: ORE Studio's, whose #+type: starts with
 * ores.codegen., and the MASD library's, whose #+type: starts with
 * masd.codegen.
 */
enum class model_type : std::uint8_t {
    entity,
    component,
    operation,
    field_group,
    junction,
    family,
    service_registry,
    asset_class_catalogue,
    trade_type_catalogue,
    outcome_catalogue,
    masd_entity,
    masd_schema,
    masd_component,
    masd_operation
};

inline constexpr model_type model_types[] = {
    model_type::entity, model_type::component, model_type::operation,
    model_type::field_group, model_type::junction, model_type::family,
    model_type::service_registry, model_type::asset_class_catalogue,
    model_type::trade_type_catalogue, model_type::outcome_catalogue,
    model_type::masd_entity, model_type::masd_schema,
    model_type::masd_component, model_type::masd_operation};

/**
 * @brief A model type, the #+type: value that declares it, and the key
 * load_model writes its values under in the model's root, which the
 * templates name it by.
 */
struct model_type_name {
    model_type type;
    std::string_view declared;
    std::string_view key;
};

inline constexpr model_type_name model_type_names[] = {
    {model_type::entity, "ores.codegen.entity", "domain_entity"},
    {model_type::component, "ores.codegen.component", "component"},
    {model_type::operation, "ores.codegen.operation", "operation"},
    {model_type::field_group, "ores.codegen.field_group", "field_group"},
    {model_type::junction, "ores.codegen.junction", "junction"},
    {model_type::family, "ores.codegen.family", "family"},
    {model_type::service_registry, "ores.codegen.service_registry",
        "service_registry"},
    {model_type::asset_class_catalogue, "ores.codegen.asset_class_catalogue",
        "asset_class_catalogue"},
    {model_type::trade_type_catalogue, "ores.codegen.trade_type_catalogue",
        "trade_type_catalogue"},
    {model_type::outcome_catalogue, "ores.codegen.outcome_catalogue",
        "outcome_catalogue"},
    {model_type::masd_entity, "masd.codegen.entity", "masd_entity"},
    {model_type::masd_schema, "masd.codegen.schema", "masd_schema"},
    {model_type::masd_component, "masd.codegen.component", "masd_component"},
    {model_type::masd_operation, "masd.codegen.operation", "masd_operation"}};

static_assert(std::size(model_type_names) == std::size(model_types));
static_assert([] {
    for (std::size_t i = 0; i < std::size(model_type_names); ++i)
        if (model_type_names[i].type != static_cast<model_type>(i))
            return false;
    return true;
}(), "model_type_names lists the types in the order model_type does");

[[nodiscard]] constexpr const model_type_name& names_of(model_type t) noexcept {
    return model_type_names[static_cast<std::size_t>(t)];
}

/**
 * @brief The #+type: value that declares a model of type @p t.
 */
[[nodiscard]] constexpr std::string_view declared_name_of(
    model_type t) noexcept {
    return names_of(t).declared;
}

/**
 * @brief The key load_model writes a model of type @p t under.
 */
[[nodiscard]] constexpr std::string_view key_of(model_type t) noexcept {
    return names_of(t).key;
}

/**
 * @brief Whether @p t is a type of the MASD library.
 */
[[nodiscard]] constexpr bool is_masd(model_type t) noexcept {
    return declared_name_of(t).starts_with("masd.codegen.");
}

/**
 * @brief What a value is. A boolean, integer or string holds its payload in
 * scalars; a list or object holds its children.
 */
enum class value_kind : std::uint8_t {
    null,
    boolean,
    integer,
    string,
    list,
    object
};

/**
 * @brief The values of every model: one row per object, list or scalar.
 *
 * The children of a list or object are a chain: firsts and lasts give its
 * first and last child, nexts the following sibling. A child of an object
 * has a key; any other value's key is none. scalars holds 0 or 1 for a
 * boolean, the number for an integer and the text_id for a string. A value
 * that is replaced or removed stays as a row nothing points to.
 */
struct value_table {
    column<value_id, value_kind> kinds;
    column<value_id, text_id> keys;
    column<value_id, std::int64_t> scalars;
    column<value_id, value_id> firsts;
    column<value_id, value_id> lasts;
    column<value_id, value_id> nexts;

    [[nodiscard]] std::size_t size() const noexcept { return kinds.size(); }
};

/**
 * @brief Distinct strings, keys and values alike, end to end in bytes.
 */
struct text_table {
    column<text_id, std::uint32_t> firsts;
    std::vector<char> bytes;

    [[nodiscard]] std::size_t size() const noexcept { return firsts.size(); }
};

/**
 * @brief One row per loaded model: where it was read, its type and the
 * object ores.codegen's loader returns for it.
 */
struct model_table {
    column<model_id, text_id> paths;
    column<model_id, model_type> types;
    column<model_id, value_id> roots;

    [[nodiscard]] std::size_t size() const noexcept { return paths.size(); }
};

/**
 * @brief The loaded models of a checkout.
 */
struct model_tables {
    model_table models;
    value_table values;
    text_table texts;
};

/**
 * @brief The text of @p t.
 */
[[nodiscard]] inline std::string_view text_of(const text_table& texts,
    text_id t) noexcept {
    const auto first = texts.firsts[t];
    const auto end = t.next().value < texts.size()
        ? texts.firsts[t.next()]
        : static_cast<std::uint32_t>(texts.bytes.size());
    return {texts.bytes.data() + first, end - first};
}

}

#endif
