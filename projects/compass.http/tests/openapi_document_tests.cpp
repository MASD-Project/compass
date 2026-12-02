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

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <algorithm>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/mcp/route_tools.hpp"
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"
#include "compass.http/ops/views.hpp"

namespace {

using namespace compass::http;
using compass::db::codec::json_document;
using compass::db::codec::json_value;
using Catch::Matchers::ContainsSubstring;

app::connection_pool& unreachable_pool() {
    static app::connection_pool pool("host=/nonexistent dbname=none");
    return pool;
}

types::settings local_settings() {
    types::settings s;
    s.views = ops::default_views();
    s.local_view = "team";
    s.local_subject = "dev";
    s.version = "0.0.0-test";
    return s;
}

/// Every route compass serve serves, over no database.
struct served {
    app::service service{local_settings(), unreachable_pool()};
    net::router router;
    served() {
        service.add_read_routes(router);
        service.add_agent_routes(router);
        service.add_write_routes(router);
        service.add_mcp_routes(router);
        service.add_openapi_routes(router);
    }
};

/// Admits @p req as the server does, then answers it with the route it matches.
domain::http_response get(const served& s, const std::string& target,
                          std::map<std::string, std::string> headers = {
                              {"host", "127.0.0.1:8433"}}) {
    domain::http_request req;
    req.method = domain::http_method::get;
    req.target = target;
    for (auto& [name, value] : headers)
        req.headers[name] = value;
    if (auto refused = s.service.admit(req))
        return *refused;
    const auto path = req.target.substr(0, req.target.find('?'));
    const auto route = s.router.match(req.method, path, req.path_params);
    if (!route)
        return domain::http_response::not_found();
    for (auto& [name, value] : net::query_parameters(req.target))
        req.query_params.try_emplace(name, value);
    boost::asio::io_context io;
    auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
    io.run();
    return done.get();
}

json_document parsed(const std::string& text) {
    auto doc = json_document::parse(text);
    REQUIRE(doc);
    return std::move(*doc);
}

json_document openapi_schema() {
    std::ifstream in(COMPASS_HTTP_OPENAPI_SCHEMA);
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    return parsed(text.str());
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
    return "";
}

/**
 * @brief A JSON Schema draft-04 validator, as much of it as the OpenAPI 3.0
 * schema uses: every keyword it states but format, which draft-04 lets a
 * validator leave unchecked.
 */
class draft04 final {
public:
    explicit draft04(json_value root) : root_(root) {}

    std::vector<std::string> errors_of(const json_value& instance) const {
        std::vector<std::string> errors;
        check(root_, instance, "#", errors);
        return errors;
    }

private:
    json_value root_;
    mutable std::map<std::string, std::regex> regexes_;

    bool search(const std::string& pattern, std::string_view text) const {
        auto it = regexes_.find(pattern);
        if (it == regexes_.end())
            it = regexes_.emplace(pattern, std::regex(pattern, std::regex::ECMAScript)).first;
        return std::regex_search(text.begin(), text.end(), it->second);
    }

    json_value resolve(std::string_view ref) const {
        REQUIRE(ref.starts_with("#/"));
        auto at = root_;
        ref.remove_prefix(2);
        while (!ref.empty()) {
            const auto slash = ref.find('/');
            at = at.member(ref.substr(0, slash));
            ref = slash == std::string_view::npos ? std::string_view{} : ref.substr(slash + 1);
        }
        REQUIRE(at.exists());
        return at;
    }

    static bool is_type(const json_value& v, std::string_view type) {
        if (type == "object") return v.is_object();
        if (type == "array") return v.is_array();
        if (type == "string") return v.is_string();
        if (type == "boolean") return v.is_bool();
        if (type == "integer") return v.is_integer();
        if (type == "number") return v.is_number();
        if (type == "null")
            return !v.is_object() && !v.is_array() && !v.is_string() && !v.is_bool() &&
                   !v.is_number();
        return false;
    }

    static std::string joined_errors(const std::vector<std::string>& errors) {
        std::string out;
        for (const auto& e : errors)
            out += (out.empty() ? "" : "\n  ") + e;
        return out;
    }

    bool passes(const json_value& schema, const json_value& v, const std::string& at) const {
        std::vector<std::string> ignored;
        return check(schema, v, at, ignored);
    }

    bool check(const json_value& schema, const json_value& v, const std::string& at,
               std::vector<std::string>& errors) const {
        const auto before = errors.size();
        const auto fail = [&](const std::string& why) { errors.push_back(at + ": " + why); };
        if (const auto ref = schema.member("$ref"); ref.exists())
            return check(resolve(ref.text_or()), v, at, errors);

        if (const auto type = schema.member("type"); type.exists()) {
            bool ok = false;
            if (type.is_array()) {
                for (const auto& t : type.elements())
                    ok = ok || is_type(v, t.text_or());
            } else {
                ok = is_type(v, type.text_or());
            }
            if (!ok)
                fail("is not of type " + type.write());
        }
        if (const auto e = schema.member("enum"); e.exists()) {
            const auto text = v.write();
            if (std::ranges::none_of(e.elements(),
                                     [&](const json_value& x) { return x.write() == text; }))
                fail("is not one of " + e.write());
        }
        if (v.is_object()) {
            for (const auto& name : schema.member("required").elements())
                if (!v.has(name.text_or()))
                    fail("lacks the required member " + std::string(name.text_or()));
            const auto properties = schema.member("properties");
            const auto patterns = schema.member("patternProperties");
            const auto additional = schema.member("additionalProperties");
            for (const auto& [name, value] : v.members()) {
                const auto here = at + "/" + name;
                bool matched = false;
                if (const auto p = properties.member(name); p.exists()) {
                    matched = true;
                    check(p, value, here, errors);
                }
                for (const auto& [pattern, p] : patterns.members()) {
                    if (search(pattern, name)) {
                        matched = true;
                        check(p, value, here, errors);
                    }
                }
                if (!matched && additional.is_bool() && additional.flag() == false)
                    fail("holds " + name + ", which the schema does not allow");
                else if (!matched && additional.is_object())
                    check(additional, value, here, errors);
            }
            if (const auto n = schema.member("minProperties").integer();
                n && static_cast<std::int64_t>(v.size()) < *n)
                fail("has fewer members than " + std::to_string(*n));
            if (const auto n = schema.member("maxProperties").integer();
                n && static_cast<std::int64_t>(v.size()) > *n)
                fail("has more members than " + std::to_string(*n));
        }
        if (v.is_array()) {
            const auto elements = v.elements();
            if (const auto items = schema.member("items"); items.is_object())
                for (std::size_t i = 0; i < elements.size(); ++i)
                    check(items, elements[i], at + "/" + std::to_string(i), errors);
            if (const auto n = schema.member("minItems").integer();
                n && static_cast<std::int64_t>(elements.size()) < *n)
                fail("has fewer elements than " + std::to_string(*n));
            if (schema.member("uniqueItems").flag() == true) {
                std::set<std::string> seen;
                for (const auto& e : elements)
                    if (!seen.insert(e.write()).second)
                        fail("repeats " + e.write());
            }
        }
        if (v.is_number()) {
            if (const auto min = schema.member("minimum").real()) {
                const bool exclusive = schema.member("exclusiveMinimum").flag() == true;
                if (*v.real() < *min || (exclusive && *v.real() == *min))
                    fail("is below its minimum");
            }
        }
        if (v.is_string()) {
            if (const auto p = schema.member("pattern"); p.exists())
                if (!search(std::string(p.text_or()), v.text_or()))
                    fail("does not match " + std::string(p.text_or()));
        }
        for (const auto& s : schema.member("allOf").elements())
            check(s, v, at, errors);
        if (const auto any = schema.member("anyOf"); any.exists())
            if (std::ranges::none_of(any.elements(),
                                     [&](const json_value& s) { return passes(s, v, at); }))
                fail("matches none of anyOf");
        if (const auto one = schema.member("oneOf"); one.exists()) {
            // Each branch's own errors are kept, so a document that matches no
            // branch says why each one refused it.
            std::vector<std::string> why;
            const auto n = std::ranges::count_if(one.elements(), [&](const json_value& s) {
                return check(s, v, at, why);
            });
            if (n != 1)
                fail("matches " + std::to_string(n) + " of oneOf, not one" +
                     (n == 0 ? ":\n  " + joined_errors(why) : std::string()));
        }
        if (const auto no = schema.member("not"); no.exists() && passes(no, v, at))
            fail("matches what not forbids");
        return errors.size() == before;
    }
};

std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines)
        out += l + "\n";
    return out;
}

/**
 * @brief Whether @p schema admits null as OpenAPI 3.0.3 reads it: nullable
 * adds null to a type stated beside it, and every other keyword keeps
 * refusing what it refuses.
 */
bool admits_null(const json_value& schema, const json_value& schemas) {
    if (const auto ref = schema.member("$ref"); ref.exists())
        return admits_null(
            schemas.member(ref.text_or().substr(std::string_view("#/components/schemas/").size())),
            schemas);
    if (schema.has("type") && schema.member("nullable").flag() != true)
        return false;
    if (const auto e = schema.member("enum");
        e.exists() && std::ranges::none_of(e.elements(), [](const json_value& x) {
            return x.write() == "null";
        }))
        return false;
    const auto admits = [&](const json_value& s) { return admits_null(s, schemas); };
    if (!std::ranges::all_of(schema.member("allOf").elements(), admits))
        return false;
    if (const auto any = schema.member("anyOf"); any.exists())
        return std::ranges::any_of(any.elements(), admits);
    if (const auto one = schema.member("oneOf"); one.exists())
        return std::ranges::count_if(one.elements(), admits) == 1;
    return true;
}

/// Every $ref in @p v, with where it was found.
void references(const json_value& v, const std::string& at,
                std::vector<std::pair<std::string, std::string>>& out) {
    if (v.is_object()) {
        for (const auto& [name, value] : v.members()) {
            if (name == "$ref" && value.is_string())
                out.emplace_back(at, std::string(value.text_or()));
            else
                references(value, at + "/" + name, out);
        }
    } else if (v.is_array()) {
        const auto elements = v.elements();
        for (std::size_t i = 0; i < elements.size(); ++i)
            references(elements[i], at + "/" + std::to_string(i), out);
    }
}

}

TEST_CASE("the OpenAPI document validates against the OpenAPI 3.0 schema",
          "[serve][openapi]") {
    served s;
    const auto schema = openapi_schema();
    const auto doc = parsed(openapi::document_json(s.router, {"compass", "test", "0"}));
    CHECK(doc.root().member("openapi").text_or() == "3.0.3");
    const auto errors = draft04(schema.root()).errors_of(doc.root());
    INFO(joined(errors));
    CHECK(errors.empty());

    std::vector<std::pair<std::string, std::string>> refs;
    references(doc.root(), "#", refs);
    CHECK_FALSE(refs.empty());
    const auto schemas = doc.root().member("components").member("schemas");
    for (const auto& [at, ref] : refs) {
        INFO(at << " refers to " << ref);
        REQUIRE(ref.starts_with("#/components/schemas/"));
        CHECK(schemas.has(ref.substr(std::string_view("#/components/schemas/").size())));
    }
}

TEST_CASE("the OpenAPI document says the agent answers server-sent events and names each "
          "event's message",
          "[serve][openapi]") {
    served s;
    const auto doc = parsed(openapi::document_json(s.router, {"compass", "test", "0"}));
    const std::string described(doc.root()
                                    .member("paths")
                                    .member("/v1/{environment}/agent")
                                    .member("get")
                                    .member("description")
                                    .text_or());
    for (const auto* named : {"text/event-stream", "agent_passages_event", "agent_thought_event",
                              "agent_token_event", "agent_done_event", "agent_failure_event",
                              "503"})
        CHECK_THAT(described, Catch::Matchers::ContainsSubstring(named));
}

TEST_CASE("the validator refuses a document the OpenAPI 3.0 schema refuses",
          "[serve][openapi]") {
    const auto schema = openapi_schema();
    const draft04 validator(schema.root());
    const auto valid = R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{
        "/a/{id}":{"get":{"parameters":[{"name":"id","in":"path","required":true,
        "schema":{"type":"string","nullable":true}}],
        "responses":{"200":{"description":"ok"}}}}}})";
    const auto accepted = parsed(valid);
    CHECK(validator.errors_of(accepted.root()).empty());
    for (const auto* invalid : {
             R"({"openapi":"3.1.0","info":{"title":"t","version":"1"},"paths":{}})",
             R"({"openapi":"3.0.3","info":{"title":"t"},"paths":{}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"a":{}}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"/a":{"get":{
                 "responses":{"200":{}}}}}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"/a":{"get":{
                 "parameters":[{"name":"x","in":"body","schema":{}}],
                 "responses":{"200":{"description":"ok"}}}}}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"/a/{id}":{
                 "get":{"parameters":[{"name":"id","in":"path","schema":{}}],
                 "responses":{"200":{"description":"ok"}}}}}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"/a":{"get":{
                 "responses":{"200":{"description":"ok","content":{"application/json":{
                 "schema":{"type":"null"}}}}}}}}})",
             R"({"openapi":"3.0.3","info":{"title":"t","version":"1"},"paths":{"/a":{"get":{
                 "responses":{"200":{"description":"ok","content":{"application/json":{
                 "schema":{"$schema":"https://json-schema.org/draft/2020-12/schema"}}}}}}}}})",
         }) {
        INFO(invalid);
        const auto refused = parsed(invalid);
        CHECK_FALSE(validator.errors_of(refused.root()).empty());
    }
}

TEST_CASE("every route the router registers is in the OpenAPI document with its "
          "parameters, body, response, summary and tags", "[serve][openapi]") {
    served s;
    const auto doc = parsed(openapi::document_json(s.router, {"compass", "test", "0"}));
    const auto paths = doc.root().member("paths");
    std::size_t operations = 0;
    for (const auto& [pattern, item] : paths.members())
        operations += item.size();
    CHECK(operations == s.router.routes().size());

    for (const auto& route : s.router.routes()) {
        const auto& c = route.catalogue;
        INFO(method_key(route.method) << " " << route.pattern);
        const auto op = paths.member(route.pattern).member(method_key(route.method));
        REQUIRE(op.is_object());
        CHECK(op.member("operationId").text_or() == c.tool);
        CHECK_FALSE(c.summary.empty());
        CHECK(op.member("summary").text_or() == c.summary);
        CHECK(op.member("description").text_or() == c.description);
        CHECK(op.member("tags").size() > 0);

        std::set<std::pair<std::string, std::string>> stated;
        for (const auto& p : op.member("parameters").elements())
            stated.emplace(p.member("in").text_or(), p.member("name").text_or());
        std::set<std::pair<std::string, std::string>> expected;
        for (const auto& name : route.param_names)
            expected.emplace("path", name);
        for (const auto& q : route.query_params)
            expected.emplace("query", q.name);
        CHECK(stated == expected);

        CHECK(op.member("requestBody").exists() == route.body_schema.has_value());
        if (route.body_schema)
            CHECK(op.member("requestBody").member("content")
                      .member(route.body_schema->content_type).member("schema").is_object());
        const auto ok = op.member("responses").member("200");
        REQUIRE(ok.is_object());
        CHECK(ok.member("content").exists() == route.success_response_schema.has_value());
        if (route.success_response_schema)
            CHECK(ok.member("content").member(route.success_response_schema->content_type)
                      .member("schema").size() > 0);
    }
}

TEST_CASE("the OpenAPI routes pass the start-up gates and are no MCP tool",
          "[serve][openapi]") {
    served s;
    CHECK(s.router.uncatalogued().empty());

    net::router bare;
    app::service service(local_settings(), unreachable_pool());
    service.add_read_routes(bare);
    service.add_agent_routes(bare);
    service.add_write_routes(bare);
    service.add_mcp_routes(bare);

    const domain::http_request req;
    const auto listed = mcp::route_tools(s.router).list(req);
    const auto before = mcp::route_tools(bare).list(req);
    CHECK(listed.size() == before.size());
    for (const auto& t : listed) {
        INFO(t.name);
        CHECK_FALSE(t.name.starts_with("get_openapi"));
        CHECK_FALSE(t.name.starts_with("get_swagger"));
    }
}

TEST_CASE("the gates refuse a route that answers no tool and writes or answers a tool call",
          "[serve][openapi]") {
    net::router r;
    const auto handler = [](const domain::http_request&) {
        return net::ready(domain::http_response::json("{}"));
    };
    r.add_route(r.post("/x")
                    .catalogue("make_x", "documents", "service", true)
                    .no_body()
                    .no_tool()
                    .caller(domain::caller_need::subject)
                    .handler(handler)
                    .build());
    r.add_route(r.get("/y")
                    .catalogue("get_y", "documents", "service", false)
                    .no_tool()
                    .tool_call([](const domain::caller&, std::string_view) { return "{}"; })
                    .caller(domain::caller_need::view)
                    .handler(handler)
                    .build());
    r.add_route(r.get("/z")
                    .catalogue("get_z", "documents", "service", true)
                    .no_tool()
                    .caller(domain::caller_need::subject)
                    .handler(handler)
                    .build());
    const auto refused = joined(r.uncatalogued());
    CHECK_THAT(refused, ContainsSubstring("POST /x states that it answers no tool, and it "
                                          "writes or its method changes something"));
    CHECK_THAT(refused, ContainsSubstring("GET /y states that it answers no tool, and also a "
                                          "tool call"));
    CHECK_THAT(refused, ContainsSubstring("GET /z states that it answers no tool, and it "
                                          "writes or its method changes something"));
}

TEST_CASE("the gates admit a streamed POST that writes, and refuse a stream that is "
          "a tool or writes otherwise",
          "[serve][openapi]") {
    const auto handler = [](const domain::http_request&) {
        return net::ready(domain::http_response::json("{}"));
    };
    net::router ok;
    ok.add_route(ok.post("/ask")
                     .catalogue("ask_agent", "documents", "agent", true)
                     .json_body()
                     .no_tool()
                     .stream()
                     .caller(domain::caller_need::subject)
                     .handler(handler)
                     .build());
    CHECK(ok.uncatalogued().empty());
    const domain::http_request req;
    CHECK(mcp::route_tools(ok).list(req).empty());

    net::router tool_stream;
    tool_stream.add_route(tool_stream.get("/stream")
                              .catalogue("get_stream", "documents", "agent", false)
                              .stream()
                              .tool_call([](const domain::caller&, std::string_view) { return "{}"; })
                              .caller(domain::caller_need::view)
                              .handler(handler)
                              .build());
    net::router wrong_method;
    wrong_method.add_route(wrong_method.put("/ask")
                               .catalogue("replace_agent", "documents", "agent", true)
                               .json_body()
                               .no_tool()
                               .stream()
                               .caller(domain::caller_need::subject)
                               .handler(handler)
                               .build());
    CHECK_THAT(joined(tool_stream.uncatalogued()),
               ContainsSubstring("states that it streams, and answers a tool call"));
    CHECK_THAT(joined(wrong_method.uncatalogued()),
               ContainsSubstring("streams and writes, and only a POST stream may write"));
}

TEST_CASE("compass serves its OpenAPI document and Swagger UI with no network",
          "[serve][openapi]") {
    served s;
    const auto document = get(s, "/openapi.json");
    CHECK(document.status == domain::http_status::ok);
    CHECK(document.content_type == "application/json");
    const auto body = parsed(document.body);
    CHECK(body.root().member("info").member("version").text_or() ==
          "0.0.0-test");

    const auto page = get(s, "/swagger");
    CHECK(page.status == domain::http_status::ok);
    CHECK_THAT(page.content_type, ContainsSubstring("text/html"));
    CHECK_THAT(page.body, ContainsSubstring(R"(src="swagger/swagger-ui-bundle.js")"));
    CHECK_THAT(page.body, ContainsSubstring(R"(href="swagger/swagger-ui.css")"));
    CHECK_THAT(page.body, ContainsSubstring(R"(url: "openapi.json")"));
    CHECK_THAT(page.body, ContainsSubstring("validatorUrl: null"));
    CHECK(page.body.find("http://") == std::string::npos);
    CHECK(page.body.find("https://") == std::string::npos);

    const auto script = get(s, "/swagger/swagger-ui-bundle.js");
    CHECK(script.status == domain::http_status::ok);
    CHECK_THAT(script.content_type, ContainsSubstring("javascript"));
    CHECK_THAT(script.body, ContainsSubstring("SwaggerUIBundle"));
    const auto style = get(s, "/swagger/swagger-ui.css");
    CHECK(style.status == domain::http_status::ok);
    CHECK_THAT(style.content_type, ContainsSubstring("text/css"));
    CHECK(style.body.size() > 100000);

    CHECK_THAT(script.body,
               ContainsSubstring("For license information please see "
                                 "swagger-ui-bundle.js.LICENSE.txt"));
    for (const auto* name : {"swagger-ui-bundle.js.LICENSE.txt", "LICENSE", "NOTICE"}) {
        INFO(name);
        std::ifstream in(std::string(COMPASS_HTTP_SWAGGER_UI) + "/" + name, std::ios::binary);
        REQUIRE(in);
        std::ostringstream vendored;
        vendored << in.rdbuf();
        const auto served = get(s, std::string("/swagger/") + name);
        CHECK(served.status == domain::http_status::ok);
        CHECK(served.body == vendored.str());
    }

    for (const auto* missing : {"/swagger/index.html", "/swagger/../openapi.json"}) {
        INFO(missing);
        CHECK(get(s, missing).status == domain::http_status::not_found);
    }
}

TEST_CASE("the OpenAPI routes pass the same admission as the catalogue", "[serve][openapi]") {
    served s;
    for (const auto* target : {"/openapi.json", "/swagger", "/swagger/swagger-ui.css",
                               "/v1/catalogue"}) {
        INFO(target);
        CHECK(get(s, target, {{"host", "evil.example"}}).status ==
              domain::http_status::forbidden);
        CHECK(get(s, target, {{"host", "127.0.0.1:8433"}, {"sec-fetch-site", "cross-site"}})
                  .status == domain::http_status::forbidden);
    }

    auto gated = local_settings();
    gated.gateway_secret = "s3cret";
    gated.local_view.reset();
    const app::service service(gated, unreachable_pool());
    for (const auto* target : {"/openapi.json", "/swagger", "/v1/catalogue"}) {
        INFO(target);
        domain::http_request without;
        without.target = target;
        without.headers["compass-view"] = "team";
        const auto refused = service.admit(without);
        REQUIRE(refused);
        CHECK(refused->status == domain::http_status::forbidden);
        domain::http_request with = without;
        with.headers["compass-secret"] = "s3cret";
        CHECK_FALSE(service.admit(with));
    }
}

TEST_CASE("an optional member admits null in the OpenAPI document, and no other does",
          "[serve][openapi]") {
    served s;
    const auto doc = parsed(openapi::document_json(s.router, {"compass", "test", "0"}));
    const auto schemas = doc.root().member("components").member("schemas");
    std::size_t optionals = 0;
    for (const auto& route : s.router.routes()) {
        for (const auto* stated : {route.body_schema ? &route.body_schema->json_schema : nullptr,
                                   route.success_response_schema
                                       ? &route.success_response_schema->json_schema
                                       : nullptr}) {
            if (stated == nullptr)
                continue;
            const auto codec = parsed(*stated);
            for (const auto& [type, definition] : codec.root().member("$defs").members()) {
                for (const auto& [name, member] : definition.member("properties").members()) {
                    const bool optional =
                        std::ranges::any_of(member.member("anyOf").elements(), [](const auto& b) {
                            return b.member("type").text_or() == "null";
                        });
                    optionals += optional ? 1 : 0;
                    INFO(type << "." << name);
                    CHECK(admits_null(schemas.member(type).member("properties").member(name),
                                      schemas) == optional);
                }
            }
        }
    }
    CHECK(optionals > 0);
}
