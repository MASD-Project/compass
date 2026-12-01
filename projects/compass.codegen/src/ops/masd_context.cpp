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
#include "compass.model/ops/load.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace compass::codegen::ops {

namespace {

namespace mtypes = compass::model::types;
using compass::model::ops::builder;
using mtypes::key_kind;
using mtypes::masd_column;
using mtypes::masd_entity;
using mtypes::value_id;
using mtypes::written_by;

/**
 * @brief The C++ type of each SQL type a row may hold, when the model
 * states none.
 */
constexpr std::pair<std::string_view, std::string_view> sql_to_cpp[] = {
    {"text", "std::string"},
    {"integer", "std::int32_t"},
    {"bigint", "std::int64_t"},
    {"boolean", "bool"},
    {"bytea", "std::string"},
    {"jsonb", "std::string"},
    {"text[]", "std::vector<std::string>"},
    {"timestamptz", "std::chrono::sys_time<std::chrono::microseconds>"}};

/**
 * @brief A standard name and the header it needs. A prefix names a family
 * of names, such as std::int32_t and std::int64_t.
 */
struct std_header {
    std::string_view name;
    std::string_view header;
    bool prefix = false;
};

constexpr std_header std_headers[] = {
    {"std::string_view", "<string_view>"},
    {"std::string", "<string>"},
    {"std::optional", "<optional>"},
    {"std::vector", "<vector>"},
    {"std::chrono", "<chrono>"},
    {"std::int", "<cstdint>", true},
    {"std::uint", "<cstdint>", true},
    {"std::size_t", "<cstddef>"}};

bool is_word(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

/**
 * @brief Whether @p type mentions @p name as a whole name, so
 * std::string does not match std::string_view, or, when @p prefix, as the
 * start of one.
 */
bool mentions(std::string_view type, std::string_view name,
    bool prefix = false) {
    for (auto at = type.find(name); at != std::string_view::npos;
         at = type.find(name, at + 1)) {
        const auto end = at + name.size();
        if (prefix || end == type.size() || !is_word(type[end]))
            return true;
    }
    return false;
}

std::string upper(std::string_view s) {
    std::string out;
    for (const char c : s)
        out += is_word(c) ? static_cast<char>(std::toupper(
            static_cast<unsigned char>(c))) : '_';
    return out;
}

/**
 * @brief What a column is to the row type and the COPY writer: a member
 * of the row, a parameter the writer takes beside the row, or neither,
 * when the database or the writer's own SQL writes it.
 */
enum class column_role : std::uint8_t { member, parameter, none };

column_role role_of(const masd_column& c) {
    switch (c.writer) {
    case written_by::row: break;
    case written_by::database:
    case written_by::writer: return column_role::none;
    }
    switch (c.key) {
    case key_kind::none:
    case key_kind::natural: return column_role::member;
    case key_kind::content_hash:
    case key_kind::owner:
    case key_kind::ord: return column_role::parameter;
    case key_kind::identity: return column_role::none;
    }
    return column_role::none;
}

std::string qualified(const masd_entity& e) {
    return e.schema + "." + e.entity;
}

std::string base_type(const masd_entity& e, const masd_column& c) {
    if (!c.cpp_type.empty())
        return c.cpp_type;
    if (!c.enum_name.empty())
        return c.enum_name;
    for (const auto& [sql, cpp] : sql_to_cpp)
        if (sql == c.sql_type)
            return std::string(cpp);
    throw compass::model::ops::model_error("the column '" + c.name +
        "' of " + qualified(e) + " is of SQL type " + c.sql_type +
        ", which has no C++ type; state one with :cpp_type:");
}

std::string member_type(const masd_entity& e, const masd_column& c) {
    const auto t = base_type(e, c);
    return c.nullable ? "std::optional<" + t + ">" : t;
}

bool is_arithmetic(std::string_view t) {
    return t == "bool" || t == "std::size_t" || t.starts_with("std::int") ||
        t.starts_with("std::uint");
}

/**
 * @brief The value a member starts with: zero, false, or the value of its
 * enumeration the column defaults to, else the first.
 */
std::string initializer(const masd_entity& e, const masd_column& c) {
    if (c.nullable)
        return {};
    const auto t = base_type(e, c);
    if (!c.enum_name.empty() && c.cpp_type.empty()) {
        auto value = c.values.front();
        const auto& d = c.default_value;
        if (d.size() > 2 && d.front() == '\'' && d.back() == '\'')
            value = d.substr(1, d.size() - 2);
        return " = " + c.enum_name + "::" + value;
    }
    if (t == "bool")
        return " = false";
    if (is_arithmetic(t))
        return " = 0";
    return {};
}

/**
 * @brief The includes a header holding @p types needs, standard headers
 * first, then @p project and the header of each custom type, each sorted.
 */
void add_includes(builder& b, value_id parent,
    const std::vector<std::string>& types,
    const compass::model::ops::custom_types& custom,
    std::set<std::string> project) {
    std::set<std::string> system;
    for (const auto& t : types) {
        for (const auto& h : std_headers)
            if (mentions(t, h.name, h.prefix))
                system.emplace(h.header);
        for (const auto& [name, header] : custom)
            if (mentions(t, name))
                project.insert(header);
    }
    const auto list = b.list(parent, "includes");
    for (const auto* set : {&system, &project})
        for (const auto& h : *set)
            b.set(b.append_object(list), "include", h);
}

void add_last(builder& b, value_id item, bool last) {
    b.set(item, "last", last);
}

/**
 * @brief @p words joined by ", " into lines of string literals no longer
 * than @p width, each but the last ending in the separator.
 */
std::vector<std::string> wrapped(const std::vector<std::string>& words,
    std::size_t width) {
    std::vector<std::string> lines(1);
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto piece = words[i] + (i + 1 < words.size() ? ", " : "");
        if (!lines.back().empty() && lines.back().size() + piece.size() >
            width)
            lines.emplace_back();
        lines.back() += piece;
    }
    return lines;
}

value_id with_library(builder& b, value_id library) {
    const auto context = b.detached_object();
    const auto& t = b.tables();
    for (auto c = t.values.firsts[library]; !c.is_none();
         c = t.values.nexts[c])
        b.set_copy(context, mtypes::text_of(t.texts, t.values.keys[c]), c);
    return context;
}

void add_enums(builder& b, value_id m, const masd_entity& e,
    std::string_view types_namespace) {
    const auto list = b.list(m, "enums");
    bool any = false;
    for (const auto& c : e.columns) {
        if (c.values.empty() || !c.cpp_type.empty())
            continue;
        any = true;
        const auto en = b.append_object(list);
        b.set(en, "name", c.enum_name);
        b.set(en, "qualified", std::string(types_namespace) + "::" +
            c.enum_name);
        b.set(en, "column", c.name);
        b.set(en, "first", c.values.front());
        std::string listed;
        for (const auto& v : c.values)
            listed += (listed.empty() ? "" : ", ") + v;
        b.set(en, "listed", listed);
        const auto values = b.list(en, "values");
        for (std::size_t i = 0; i < c.values.size(); ++i) {
            const auto v = b.append_object(values);
            b.set(v, "value", c.values[i]);
            add_last(b, v, i + 1 == c.values.size());
        }
    }
    b.set(m, "has_enums", any);
}

/**
 * @brief The members of the row's wire shape, in row order, and the
 * headers that state the text form of each custom type they hold, sorted.
 */
void add_codec(builder& b, value_id m, const masd_entity& e,
    const compass::model::ops::custom_types& text_forms) {
    std::set<std::string> headers;
    const auto fields = b.list(m, "wire_fields");
    for (const auto& c : e.columns) {
        if (role_of(c) != column_role::member)
            continue;
        b.set(b.append_object(fields), "member", c.member);
        for (const auto& [name, header] : text_forms)
            if (mentions(member_type(e, c), name))
                headers.insert(header);
    }
    const auto list = b.list(m, "codec_includes");
    for (const auto& h : headers)
        b.set(b.append_object(list), "include", h);
}

std::string parameter_type(const masd_entity& e, const masd_column& c) {
    return c.key == key_kind::ord ? std::string("std::size_t")
        : base_type(e, c);
}

std::string parameter_of(const masd_entity& e, const masd_column& c) {
    const auto t = parameter_type(e, c);
    return (is_arithmetic(t) ? t + " " : "const " + t + "& ") + c.member;
}

void add_copy(builder& b, value_id m, const masd_entity& e) {
    std::vector<std::string> columns;
    const auto parameters = b.list(m, "copy_parameters");
    const auto fields = b.list(m, "copy_fields");
    for (const auto& c : e.columns) {
        switch (role_of(c)) {
        case column_role::none: continue;
        case column_role::member:
            b.set(b.append_object(fields), "expression", "r." + c.member);
            break;
        case column_role::parameter:
            b.set(b.append_object(parameters), "declaration",
                parameter_of(e, c));
            b.set(b.append_object(fields), "expression", c.member);
            break;
        }
        columns.push_back(c.name);
    }
    const auto lines = wrapped(columns, 68);
    const auto list = b.list(m, "copy_column_lines");
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto l = b.append_object(list);
        b.set(l, "text", lines[i]);
        add_last(b, l, i + 1 == lines.size());
    }
}

std::string column_definition(const masd_column& c,
    const masd_entity& e, bool single_key) {
    auto out = c.name + " " + c.sql_type;
    if (c.key == key_kind::identity)
        out += " GENERATED ALWAYS AS IDENTITY";
    if (!c.generated.empty())
        out += " GENERATED ALWAYS AS (" + c.generated + ") STORED";
    if (c.primary_key && single_key)
        out += " PRIMARY KEY";
    else if (!c.nullable)
        out += " NOT NULL";
    if (c.unique)
        out += " UNIQUE";
    if (!c.default_value.empty())
        out += " DEFAULT " + c.default_value;
    for (const auto& f : e.foreign_keys) {
        if (f.column != c.name)
            continue;
        out += " REFERENCES " + f.references;
        if (f.cascade)
            out += " ON DELETE CASCADE";
    }
    if (!c.values.empty()) {
        out += " CHECK (" + c.name + " IN (";
        for (std::size_t i = 0; i < c.values.size(); ++i)
            out += (i ? ", '" : "'") + c.values[i] + "'";
        out += "))";
    }
    return out;
}

std::string joined(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names)
        out += (out.empty() ? "" : ", ") + n;
    return out;
}

void add_table(builder& b, value_id list, const masd_entity& e) {
    const auto t = b.append_object(list);
    b.set(t, "table", qualified(e));
    b.set(t, "retained", e.retained);
    std::vector<std::string> definitions;
    std::vector<std::string> keys;
    for (const auto& c : e.columns)
        if (c.primary_key)
            keys.push_back(c.name);
    for (const auto& c : e.columns)
        definitions.push_back(column_definition(c, e, keys.size() == 1));
    if (keys.size() > 1)
        definitions.push_back("PRIMARY KEY (" + joined(keys) + ")");
    for (const auto& u : e.uniques)
        definitions.push_back("UNIQUE (" + joined(u) + ")");
    for (const auto& check : e.checks)
        definitions.push_back("CHECK (" + check + ")");
    const auto defs = b.list(t, "definitions");
    for (std::size_t i = 0; i < definitions.size(); ++i) {
        const auto d = b.append_object(defs);
        b.set(d, "definition", definitions[i]);
        add_last(b, d, i + 1 == definitions.size());
    }
    const auto indexes = b.list(t, "indexes");
    for (const auto& i : e.indexes) {
        std::vector<std::string> columns;
        for (const auto& c : i.columns)
            columns.push_back(i.opclass.empty() ? c : c + " " + i.opclass);
        auto s = std::string(i.unique ? "CREATE UNIQUE INDEX " :
            "CREATE INDEX ") + e.entity + "_" + i.name + " ON " +
            qualified(e);
        if (!i.method.empty())
            s += " USING " + i.method;
        s += " (" + joined(columns) + ")";
        if (!i.where.empty())
            s += " WHERE " + i.where;
        b.set(b.append_object(indexes), "statement", s + ";");
    }
}

/**
 * @brief The tables of @p schema among @p tables, each after the tables it
 * references, ties broken by name.
 * @throws compass::model::ops::model_error when a table references one no
 * listed schema creates before it, or the tables reference each other in
 * a cycle.
 */
std::vector<const masd_entity*> ordered(std::string_view schema,
    std::span<const masd_entity> tables, std::set<std::string>& created) {
    std::map<std::string, const masd_entity*> pending;
    for (const auto& e : tables)
        if (e.schema == schema)
            pending.emplace(qualified(e), &e);
    std::vector<const masd_entity*> out;
    while (!pending.empty()) {
        const auto ready = std::ranges::find_if(pending, [&](const auto& p) {
            return std::ranges::all_of(p.second->foreign_keys,
                [&](const auto& f) {
                    return f.references == p.first ||
                        created.contains(f.references);
                });
        });
        if (ready == pending.end())
            throw compass::model::ops::model_error("the tables of the schema " +
                std::string(schema) + " reference a table no listed schema "
                "creates before them, or each other in a cycle: " +
                pending.begin()->first);
        created.insert(ready->first);
        out.push_back(ready->second);
        pending.erase(ready);
    }
    return out;
}

}

value_id masd_entity_context(builder& b, value_id library,
    const masd_entity& e, const compass::model::ops::custom_types& custom,
    const compass::model::ops::custom_types& text_forms) {
    const auto context = with_library(b, library);
    const auto m = b.object(context, "masd_entity");
    const auto component = e.product + "." + e.component;
    const auto ns = e.product + "::" + e.component;
    b.set(m, "table", qualified(e));
    b.set(m, "entity", e.entity);
    b.set(m, "row_type", e.row_type);
    b.set(m, "types_namespace", ns + "::types");
    b.set(m, "io_namespace", ns + "::io");
    b.set(m, "row_guard", upper(component + "/types/" + e.entity +
        "_row.hpp"));
    b.set(m, "copy_guard", upper(component + "/io/" + e.entity +
        "_copy.hpp"));
    b.set(m, "row_include", component + "/types/" + e.entity + "_row.hpp");
    b.set(m, "row_qualified", ns + "::types::" + e.row_type);
    b.set(m, "codec_namespace", ns + "::codec");
    b.set(m, "codec_root", component + "/codec");
    b.set(m, "codec_guard", upper(component + "/types/" + e.entity +
        "_row_codec.hpp"));
    b.set(m, "codec_include", component + "/types/" + e.entity +
        "_row_codec.hpp");
    b.set(m, "copy_include", component + "/io/" + e.entity + "_copy.hpp");
    b.set(m, "brief", e.brief);
    std::vector<std::string> row_types;
    for (const auto& c : e.columns) {
        if (role_of(c) == column_role::member)
            row_types.push_back(member_type(e, c));
        if (!c.values.empty())
            row_types.insert(row_types.end(),
                {"std::optional", "std::string_view", "std::uint8_t"});
    }
    add_includes(b, m, row_types, custom, {});
    add_enums(b, m, e, ns + "::types");
    add_codec(b, m, e, text_forms);
    const auto members = b.list(m, "members");
    for (const auto& c : e.columns) {
        if (role_of(c) != column_role::member)
            continue;
        const auto member = b.append_object(members);
        b.set(member, "member", c.member);
        b.set(member, "cpp_type", member_type(e, c));
        b.set(member, "initializer", initializer(e, c));
    }
    std::vector<std::string> parameter_types{"std::string_view"};
    for (const auto& c : e.columns)
        if (role_of(c) == column_role::parameter)
            parameter_types.push_back(parameter_type(e, c));
    const auto copy = b.object(m, "copy");
    add_includes(b, copy, parameter_types, custom,
        {"\"" + component + "/ops/copy_text.hpp\"",
            "\"" + component + "/types/" + e.entity + "_row.hpp\""});
    add_copy(b, m, e);
    return context;
}

namespace {

/**
 * @brief The type @p cpp_type holds: itself, or what an optional or a
 * vector of it holds.
 */
std::string held_type(std::string_view cpp_type) {
    for (const std::string_view wrapper : {"std::optional<", "std::vector<"})
        if (cpp_type.starts_with(wrapper) && cpp_type.ends_with(">"))
            return held_type(cpp_type.substr(wrapper.size(),
                cpp_type.size() - wrapper.size() - 1));
    return std::string(cpp_type);
}

/**
 * @brief @p messages, each after the messages of the same model its
 * fields hold, ties kept in model order.
 * @throws compass::model::ops::model_error when the messages hold each
 * other in a cycle.
 */
std::vector<const mtypes::masd_message*> declaration_order(
    const std::vector<mtypes::masd_message>& messages) {
    std::set<std::string> names;
    for (const auto& m : messages)
        names.insert(m.name);
    std::set<std::string> declared;
    std::vector<const mtypes::masd_message*> out;
    std::vector<const mtypes::masd_message*> pending;
    for (const auto& m : messages)
        pending.push_back(&m);
    while (!pending.empty()) {
        const auto ready = std::ranges::find_if(pending, [&](const auto* m) {
            return std::ranges::all_of(m->fields, [&](const auto& f) {
                const auto t = held_type(f.cpp_type);
                return t == m->name || !names.contains(t) ||
                    declared.contains(t);
            });
        });
        if (ready == pending.end())
            throw compass::model::ops::model_error("the messages " +
                (*pending.begin())->name + " and others hold each other in "
                "a cycle");
        declared.insert((*ready)->name);
        out.push_back(*ready);
        pending.erase(ready);
    }
    return out;
}

bool is_standard_or_arithmetic(std::string_view t) {
    return t.starts_with("std::") || t == "bool" || t == "double" ||
        t == "float";
}

/**
 * @brief @p op with each std::string field that lists :values: holding an
 * enumeration of them instead, named <message>_<field>, and its :default:,
 * a quoted value, that enumeration's value. So the reader refuses a text
 * outside the list and the schema lists the values.
 */
mtypes::masd_operation with_named_enumerations(mtypes::masd_operation op) {
    for (auto& msg : op.messages)
        for (auto& f : msg.fields) {
            if (f.values.empty() || held_type(f.cpp_type) != "std::string")
                continue;
            const auto name = msg.name + "_" + f.name;
            f.cpp_type.replace(f.cpp_type.find("std::string"),
                std::string_view("std::string").size(), name);
            const auto& d = f.default_value;
            if (d.size() > 1 && d.front() == '"' && d.back() == '"')
                f.default_value = name + "::" + d.substr(1, d.size() - 2);
        }
    return op;
}

/**
 * @brief Each enumeration @p op declares, by name, with the values its
 * fields' :values: list.
 * @throws compass::model::ops::model_error when two fields list different
 * values for one enumeration, or a field lists :values: on a type that is
 * neither a string, which with_named_enumerations rewrites, nor an
 * enumeration's name.
 */
std::map<std::string, std::vector<std::string>> enumerations_of(
    const mtypes::masd_operation& op) {
    std::set<std::string> message_names;
    for (const auto& msg : op.messages)
        message_names.insert(msg.name);
    std::map<std::string, std::vector<std::string>> out;
    for (const auto& msg : op.messages)
        for (const auto& f : msg.fields) {
            if (f.values.empty())
                continue;
            const auto t = held_type(f.cpp_type);
            if (is_standard_or_arithmetic(t) || message_names.contains(t))
                throw compass::model::ops::model_error(msg.name + "." +
                    f.name + " lists :values: on " + f.cpp_type + ", which "
                    "is neither a string nor an enumeration's name");
            const auto [at, added] = out.try_emplace(t, f.values);
            if (!added && at->second != f.values)
                throw compass::model::ops::model_error("the enumeration " +
                    t + " lists different values in " + msg.name + "." +
                    f.name);
        }
    return out;
}

/**
 * @brief Whether a document may leave out @p f, a field of a message of an
 * operation model, though its type is not optional: a field that is not a
 * path field and is a vector or a message, has a :default: or states
 * :required: false, as the service's binding rules say.
 */
bool may_be_absent(const mtypes::masd_field& f,
    const std::set<std::string>& message_names) {
    if (f.http_in == mtypes::http_in::path ||
        f.cpp_type.starts_with("std::optional<"))
        return false;
    return f.cpp_type.starts_with("std::vector<") ||
        message_names.contains(f.cpp_type) || !f.default_value.empty() ||
        !f.required;
}

/**
 * @brief @p text as the body of a C++ string literal on one line: its lines
 * joined by a space, quotes and backslashes escaped.
 */
std::string literal(std::string_view text) {
    std::string out;
    bool space = false;
    for (const char c : text) {
        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
            space = !out.empty();
            continue;
        }
        if (space)
            out += ' ';
        space = false;
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out;
}

/**
 * @brief The OpenAPI type of one value of C++ type @p t, an optional's held
 * type or a vector's element.
 */
std::string_view openapi_type(std::string_view t) {
    if (t == "bool")
        return "boolean";
    if (is_arithmetic(t))
        return "integer";
    if (t == "double" || t == "float")
        return "number";
    return "string";
}

/**
 * @brief How @p msg, a routed request of @p op, is declared and bound: its
 * catalogue entry and its query parameters, a message-typed query field
 * spread into one parameter per member of that message.
 */
void add_route(builder& b, value_id item, const mtypes::masd_operation& op,
    const mtypes::masd_message& msg, const std::set<std::string>& names) {
    const auto& r = msg.route;
    b.set(item, "tool", r.tool);
    b.set(item, "area", r.area);
    b.set(item, "entity", r.entity);
    b.set(item, "writes", r.writes ? "true" : "false");
    b.set(item, "destructive", r.writes && r.destructive);
    b.set(item, "idempotent", r.writes && r.idempotent);
    b.set(item, "summary", literal(r.summary));
    b.set(item, "description", literal(msg.description));
    b.set(item, "http_verb", upper(msg.http_method));
    b.set(item, "builder",
        msg.http_method == "delete" ? "delete_" : msg.http_method);
    b.set(item, "caller", r.caller);
    b.set(item, "stream", r.stream);
    b.set(item, "has_response", !msg.response.empty());
    b.set(item, "response", r.stream ? std::string("domain::http_response")
        : msg.response.empty() ? std::string("void")
        : op.ns + "::" + msg.response);
    b.set(item, "max_body_size", r.max_body_size);
    b.set(item, "has_max_body_size", !r.max_body_size.empty());
    const bool body = std::ranges::any_of(msg.fields,
        [](const auto& f) { return f.http_in == mtypes::http_in::body; });
    b.set(item, "takes_no_body", msg.http_method != "get" && !body);

    const auto params = b.list(item, "query_params");
    const auto add_param = [&](std::string member,
                               const mtypes::masd_field& f) {
        const auto p = b.append_object(params);
        const bool list = f.cpp_type.starts_with("std::vector<");
        b.set(p, "member", member);
        b.set(p, "http_name", f.http_name.empty() ? f.name : f.http_name);
        b.set(p, "required", f.cpp_type.starts_with("std::optional<") ||
            may_be_absent(f, names) ? "false" : "true");
        b.set(p, "is_array", list);
        b.set(p, "type", list ? std::string_view("array")
            : openapi_type(held_type(f.cpp_type)));
        b.set(p, "items", openapi_type(held_type(f.cpp_type)));
        b.set(p, "description", literal(f.description));
    };
    for (const auto& f : msg.fields) {
        if (f.http_in != mtypes::http_in::query)
            continue;
        const auto inner = std::ranges::find(op.messages, f.cpp_type,
            &mtypes::masd_message::name);
        if (inner == op.messages.end()) {
            add_param(f.name, f);
            continue;
        }
        for (const auto& g : inner->fields)
            add_param(f.name + "." + g.name, g);
    }
}

std::string_view http_in_name(mtypes::http_in in) {
    switch (in) {
    case mtypes::http_in::path: return "path";
    case mtypes::http_in::query: return "query";
    case mtypes::http_in::body: return "body";
    case mtypes::http_in::none: break;
    }
    return "";
}

}

value_id masd_operation_context(builder& b, value_id library,
    const mtypes::masd_operation& model, std::string_view product,
    std::string_view codec_component,
    std::span<const sibling_operation> siblings) {
    const auto op = with_named_enumerations(model);
    const auto context = with_library(b, library);
    const auto m = b.object(context, "masd_operation");
    const auto component = std::string(product) + "." + op.component;
    const auto codec = std::string(product) + "." + std::string(codec_component);
    const auto codec_ns = std::string(product) + "::" +
        std::string(codec_component) + "::codec";
    b.set(m, "codec_namespace", codec_ns);
    b.set(m, "codec_root", codec + "/codec");
    b.set(m, "namespace", op.ns);
    b.set(m, "entity", op.entity);
    b.set(m, "protocol_guard", upper(component + "/messages/" + op.entity +
        "_protocol.hpp"));
    b.set(m, "protocol_include", component + "/messages/" + op.entity +
        "_protocol.hpp");
    b.set(m, "component_root", component);
    b.set(m, "component_namespace", std::string(product) + "::" +
        op.component);
    b.set(m, "routes_guard", upper(component + "/routes/" + op.entity +
        "_routes.hpp"));
    b.set(m, "routes_include", component + "/routes/" + op.entity +
        "_routes.hpp");

    std::set<std::string> message_names;
    for (const auto& msg : op.messages)
        message_names.insert(msg.name);
    bool base64 = false;
    for (const auto& msg : op.messages)
        for (const auto& f : msg.fields)
            base64 = base64 || f.encoding == "base64";
    const auto enums = enumerations_of(op);
    // Each header declares the enumerations of its model under a guard, so
    // the first header a unit includes declares one; models that disagree
    // would give two units two definitions.
    for (const auto& sibling : siblings) {
        if (sibling.model.ns != op.ns)
            continue;
        for (const auto& [name, values] :
             enumerations_of(with_named_enumerations(sibling.model)))
            if (const auto at = enums.find(name);
                at != enums.end() && at->second != values)
                throw compass::model::ops::model_error("the enumeration " +
                    op.ns + "::" + name + " lists " + joined(at->second) +
                    " here and " + joined(values) + " in " + sibling.path);
    }
    b.set(m, "has_base64", base64);
    std::set<std::string> standard{"<optional>", "<stdexcept>", "<string>",
        "<string_view>", "<type_traits>"};
    std::set<std::string> project;
    for (const auto& i : op.includes)
        (i.starts_with("<") ? standard : project).insert(i);
    const auto includes = b.list(m, "includes");
    for (const auto* set : {&standard, &project})
        for (const auto& i : *set)
            b.set(b.append_object(includes), "include", i);

    const auto enum_list = b.list(m, "enums");
    for (const auto& [name, values] : enums) {
        const auto en = b.append_object(enum_list);
        b.set(en, "name", name);
        b.set(en, "qualified", op.ns + "::" + name);
        auto dotted = op.ns;
        for (auto at = dotted.find("::"); at != std::string::npos;
             at = dotted.find("::", at + 1))
            dotted.replace(at, 2, ".");
        b.set(en, "guard", upper(dotted + "." + name + ".enum"));
        b.set(en, "listed", joined(values));
        const auto list = b.list(en, "values");
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto v = b.append_object(list);
            b.set(v, "value", values[i]);
            add_last(b, v, i + 1 == values.size());
        }
    }

    const auto list = b.list(m, "messages");
    for (const auto* msg : declaration_order(op.messages)) {
        const auto item = b.append_object(list);
        b.set(item, "name", msg->name);
        b.set(item, "qualified", op.ns + "::" + msg->name);
        const bool routed = !msg->http_method.empty();
        b.set(item, "routed", routed);
        b.set(item, "http_method", msg->http_method);
        b.set(item, "http_path", msg->http_path);
        b.set(item, "has_body", std::ranges::any_of(msg->fields,
            [](const auto& f) { return f.http_in == mtypes::http_in::body; }));
        if (routed)
            add_route(b, item, op, *msg, message_names);
        const auto fields = b.list(item, "fields");
        const auto path_fields = b.list(item, "path_fields");
        const auto query_fields = b.list(item, "query_fields");
        const auto body_fields = b.list(item, "body_fields");
        for (const auto& f : msg->fields) {
            const auto absent = may_be_absent(f, message_names);
            const auto describe = [&](value_id field) {
                b.set(field, "member", f.name);
                b.set(field, "message", msg->name);
                b.set(field, "http_in", http_in_name(f.http_in));
                b.set(field, "http_name",
                    f.http_name.empty() ? f.name : f.http_name);
                b.set(field, "may_be_absent", absent);
            };
            if (f.http_in == mtypes::http_in::path)
                describe(b.append_object(path_fields));
            else if (f.http_in == mtypes::http_in::query)
                describe(b.append_object(query_fields));
            else if (f.http_in == mtypes::http_in::body)
                describe(b.append_object(body_fields));
            const auto field = b.append_object(fields);
            describe(field);
            const auto type = f.encoding == "base64"
                ? codec_ns + "::base64_bytes" : f.cpp_type;
            b.set(field, "cpp_type", type);
            const auto held = held_type(f.cpp_type);
            std::string init;
            if (!f.default_value.empty())
                init = " = " + (f.encoding == "base64"
                    ? codec_ns + "::base64_bytes{" + f.default_value + "}"
                    : f.default_value);
            else if (type == f.cpp_type && held == f.cpp_type &&
                (enums.contains(held) || is_arithmetic(held) ||
                    held == "double"))
                init = "{}";
            b.set(field, "initializer", init);
        }
    }
    return context;
}

value_id masd_component_context(builder& b, value_id library,
    std::string_view component_dir, std::string_view codec_dir) {
    const auto context = with_library(b, library);
    const auto m = b.object(context, "masd_component");
    const auto namespace_of = [](std::string_view dir) {
        std::string ns;
        for (const char c : dir)
            ns += c == '.' ? std::string("::") : std::string(1, c);
        return ns;
    };
    const auto ns = namespace_of(component_dir);
    b.set(m, "codec_namespace", ns + "::codec");
    b.set(m, "codec_root", std::string(component_dir) + "/codec");
    b.set(m, "codec_guard_prefix", upper(std::string(component_dir) +
        "/codec/"));
    b.set(m, "component_namespace", ns);
    b.set(m, "component_root", std::string(component_dir));
    b.set(m, "guard_prefix", upper(std::string(component_dir) + "/"));
    const auto wire = codec_dir.empty() ? component_dir : codec_dir;
    b.set(m, "wire_namespace", namespace_of(wire) + "::codec");
    b.set(m, "wire_root", std::string(wire) + "/codec");
    return context;
}

value_id masd_schema_context(builder& b, value_id library,
    const mtypes::masd_schema& s, std::span<const masd_entity> tables) {
    const auto context = with_library(b, library);
    const auto m = b.object(context, "masd_schema");
    for (const auto& e : tables)
        if (!e.bookkeeping &&
            std::ranges::find(s.schemas, e.schema) == s.schemas.end())
            throw compass::model::ops::model_error("the table " +
                qualified(e) + " is in the schema " + e.schema + ", which "
                "the schema model does not list; list it under * Schemas, "
                "or bind the profile bookkeeping when the migration runner "
                "creates the table");
    const auto schemas = b.list(m, "schemas");
    std::set<std::string> created;
    for (const auto& name : s.schemas) {
        const auto schema = b.append_object(schemas);
        b.set(schema, "name", name);
        const auto list = b.list(schema, "tables");
        for (const auto* e : ordered(name, tables, created))
            add_table(b, list, *e);
    }
    const auto functions = b.list(m, "functions");
    for (const auto& f : s.functions) {
        auto sql = f;
        while (!sql.empty() && std::isspace(
                   static_cast<unsigned char>(sql.back())))
            sql.pop_back();
        b.set(b.append_object(functions), "sql", sql);
    }
    return context;
}

}
