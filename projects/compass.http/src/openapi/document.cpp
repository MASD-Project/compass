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
#include "compass.http/openapi/document.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "compass.db/codec/json_document.hpp"

namespace compass::http::openapi {

namespace {

using compass::db::codec::json_document;
using compass::db::codec::json_value;

struct tag_detail final {
    std::string_view name;
    std::string_view description;
};

/**
 * @brief The groups the document lists its operations under, in the order
 * Swagger UI shows them: the published areas, then MCP's transport.
 */
constexpr std::array<tag_detail, 4> tag_details{{
    {"documents", "The corpus, its environments and the service itself."},
    {"agile", "The sprint and its stories and tasks."},
    {"qa", "What needs testing, and the test campaigns: runs, steps, screenshots and notes."},
    {"mcp", "MCP's Streamable HTTP transport, which carries the routes above as tools."},
}};

constexpr std::string_view defs_prefix = "#/$defs/";
constexpr std::string_view components_prefix = "#/components/schemas/";

std::vector<std::string> tags_of(const domain::route& route) {
    if (!route.catalogue.tags.empty())
        return route.catalogue.tags;
    return {route.catalogue.area};
}

std::string_view method_key(domain::http_method m) {
    switch (m) {
    case domain::http_method::get: return "get";
    case domain::http_method::post: return "post";
    case domain::http_method::put: return "put";
    case domain::http_method::patch: return "patch";
    case domain::http_method::delete_: return "delete";
    case domain::http_method::head: return "head";
    case domain::http_method::options: return "options";
    }
    return "get";
}

/**
 * @brief The schema an optional's anyOf holds beside {"type": "null"}, or
 * nothing when @p any is not that pair.
 */
json_value nullable_of(const json_value& any) {
    if (!any.is_array() || any.size() != 2)
        return {};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto candidate = any.element(i);
        if (candidate.size() == 1 && candidate.member("type").text() == "null")
            return any.element(1 - i);
    }
    return {};
}

/**
 * @brief Writes @p in, a JSON Schema 2020-12 the codec states, into @p out
 * as an OpenAPI 3.0 schema object.
 *
 * An optional's {"type": "null"} branch becomes nullable. OpenAPI 3.0.3's
 * nullable admits null only beside a type in the same schema, and an enum
 * still refuses it, so an optional enum lists null and an optional reference
 * keeps a branch that is null alone. Base64 content is format byte, and an
 * empty required list is left out. References point into components.schemas.
 */
void write_schema(const json_value& in, json_value out) {
    if (const auto inner = nullable_of(in.member("anyOf")); inner.exists() && in.size() == 1) {
        if (inner.has("$ref")) {
            auto any = out.add_array("anyOf");
            write_schema(inner, any.push_object());
            auto null_only = any.push_object();
            null_only.set("type", "object");
            null_only.set("nullable", true);
            null_only.add_array("enum").push_null();
            return;
        }
        write_schema(inner, out);
        out.set("nullable", true);
        if (auto names = out.member("enum"); names.is_array())
            names.push_null();
        return;
    }
    for (const auto& [key, value] : in.members()) {
        // OpenAPI 3.0 takes a required list of one name or more.
        if (key == "$schema" || key == "$defs" || (key == "required" && value.size() == 0))
            continue;
        if (key == "$ref") {
            std::string ref(value.text_or());
            if (ref.starts_with(defs_prefix))
                ref = std::string(components_prefix) + ref.substr(defs_prefix.size());
            out.set("$ref", ref);
        } else if (key == "contentEncoding") {
            if (value.text() == "base64")
                out.set("format", "byte");
        } else if (key == "properties") {
            auto properties = out.add_object("properties");
            for (const auto& [name, schema] : value.members())
                write_schema(schema, properties.add_object(name));
        } else if ((key == "items" || key == "additionalProperties" || key == "not") &&
                   value.is_object()) {
            write_schema(value, out.add_object(key));
        } else if (key == "allOf" || key == "anyOf" || key == "oneOf") {
            auto list = out.add_array(key);
            for (const auto& schema : value.elements())
                write_schema(schema, list.push_object());
        } else {
            out.add(key, value);
        }
    }
}

/**
 * @brief Writes the schema in @p json_schema into @p out, and each type it
 * defines into @p schemas once.
 */
void write_route_schema(const std::string& json_schema, json_value out, json_value schemas) {
    const auto parsed = json_document::parse(json_schema);
    if (!parsed)
        return;
    const auto root = parsed->root();
    for (const auto& [name, definition] : root.member("$defs").members())
        if (!schemas.has(name))
            write_schema(definition, schemas.add_object(name));
    write_schema(root, out);
}

void add_example(json_value media_type, const std::string& example_json) {
    if (example_json.empty())
        return;
    if (const auto example = json_document::parse(example_json))
        media_type.add("example", example->root());
}

void add_parameters(const domain::route& route, json_value operation) {
    if (route.param_names.empty() && route.query_params.empty())
        return;
    const auto input = json_document::parse(route.input_schema.empty() ? "{}"
                                                                        : route.input_schema);
    const auto fields = input ? input->root().member("properties") : json_value{};
    auto parameters = operation.add_array("parameters");
    for (const auto& name : route.param_names) {
        auto parameter = parameters.push_object();
        parameter.set("name", name);
        parameter.set("in", "path");
        parameter.set("required", true);
        if (const auto field = fields.member(name); field.is_object())
            write_schema(field, parameter.add_object("schema"));
        else
            parameter.add_object("schema").set("type", "string");
    }
    for (const auto& q : route.query_params) {
        auto parameter = parameters.push_object();
        parameter.set("name", q.name);
        parameter.set("in", "query");
        parameter.set("required", q.required);
        if (!q.description.empty())
            parameter.set("description", q.description);
        auto schema = parameter.add_object("schema");
        schema.set("type", q.type);
        if (!q.format.empty())
            schema.set("format", q.format);
        if (!q.items.empty())
            schema.add_object("items").set("type", q.items);
    }
}

json_document operation_of(const domain::route& route, json_value schemas) {
    auto document = json_document::make_object();
    auto operation = document.root();
    const auto& c = route.catalogue;
    operation.set("operationId", c.tool);
    auto tags = operation.add_array("tags");
    for (const auto& tag : tags_of(route))
        tags.push(tag);
    if (!c.summary.empty())
        operation.set("summary", c.summary);
    if (!c.description.empty())
        operation.set("description", c.description);
    operation.set("x-compass-area", c.area);
    operation.set("x-compass-entity", c.entity);
    operation.set("x-compass-writes", c.writes);
    operation.set("x-compass-caller",
                  route.caller == domain::caller_need::subject ? "subject" : "view");
    add_parameters(route, operation);

    if (route.body_schema) {
        const auto& body = *route.body_schema;
        auto request_body = operation.add_object("requestBody");
        request_body.set("required", body.required);
        auto media_type = request_body.add_object("content").add_object(body.content_type);
        write_route_schema(body.json_schema, media_type.add_object("schema"), schemas);
        add_example(media_type, body.example_json);
    }

    auto responses = operation.add_object("responses");
    auto ok = responses.add_object("200");
    if (route.success_response_schema) {
        const auto& response = *route.success_response_schema;
        ok.set("description", response.description);
        auto media_type = ok.add_object("content").add_object(response.content_type);
        write_route_schema(response.json_schema, media_type.add_object("schema"), schemas);
        add_example(media_type, response.example_json);
    } else {
        ok.set("description", "Successful response");
    }
    responses.add_object("401").set("description", "The request names no view this service "
                                                   "serves.");
    responses.add_object("403").set("description", "The request lacks the gateway's secret, "
                                                   "or, with no gateway, comes from another "
                                                   "host or site.");
    responses.add_object("500").set("description", "Internal server error");
    return document;
}

}

std::string document_json(const net::router& r, const api_info& info) {
    auto spec = json_document::make_object();
    auto root = spec.root();
    root.set("openapi", "3.0.3");
    auto about = root.add_object("info");
    about.set("title", info.title);
    about.set("description", info.description);
    about.set("version", info.version);
    about.add_object("license").set("name", "GPL-3.0");
    auto server = root.add_array("servers").push_object();
    server.set("url", "/");
    server.set("description", "This service");

    auto components = root.add_object("components");
    auto schemas = components.add_object("schemas");

    std::set<std::string> observed;
    for (const auto& route : r.routes())
        for (const auto& tag : tags_of(route))
            observed.insert(tag);
    auto tags = root.add_array("tags");
    for (const auto& detail : tag_details) {
        if (!observed.contains(std::string(detail.name)))
            continue;
        auto entry = tags.push_object();
        entry.set("name", detail.name);
        entry.set("description", detail.description);
    }
    for (const auto& tag : observed)
        if (std::ranges::none_of(tag_details, [&](const auto& d) { return d.name == tag; }))
            tags.push_object().set("name", tag);

    std::map<std::string, std::map<std::string, json_document>> paths;
    for (const auto& route : r.routes())
        paths[route.pattern].insert_or_assign(std::string(method_key(route.method)),
                                              operation_of(route, schemas));
    auto path_items = root.add_object("paths");
    for (const auto& [pattern, operations] : paths) {
        auto item = path_items.add_object(pattern);
        for (const auto& [method, operation] : operations)
            item.add(method, operation.root());
    }
    return spec.write();
}

}
