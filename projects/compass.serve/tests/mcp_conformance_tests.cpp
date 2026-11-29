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
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.platform/process/executable.hpp"
#include "compass.platform/process/run_program.hpp"
#include "compass.serve/app/http_server.hpp"
#include "compass.serve/app/service.hpp"
#include "compass.serve/mcp/endpoint.hpp"
#include "compass.serve/mcp/route_tools.hpp"
#include "compass.serve/net/router.hpp"
#include "compass.serve/ops/views.hpp"

namespace {

using namespace compass::serve;
using compass::db::codec::json_document;
namespace process = compass::platform::process;

constexpr std::string_view runner = "@modelcontextprotocol/conformance@0.1.16";

/// A server scenario of the runner, and why it is not run when it is not.
struct scenario final {
    std::string_view name;
    std::string_view skipped_because;
};

constexpr std::string_view no_stream =
    "needs messages from the server during a call, on an event stream; /mcp answers JSON only";
constexpr std::string_view text_only = "a tool's result carries text content only";

constexpr auto scenarios = std::to_array<scenario>({
    {"server-initialize", {}},
    {"ping", {}},
    {"tools-list", {}},
    {"tools-call-simple-text", {}},
    {"tools-call-error", {}},
    {"json-schema-2020-12", {}},
    {"dns-rebinding-protection", {}},
    {"logging-set-level", "the logging capability is not served"},
    {"completion-complete", "the completions capability is not served"},
    {"tools-call-image", text_only},
    {"tools-call-audio", text_only},
    {"tools-call-embedded-resource", text_only},
    {"tools-call-mixed-content", text_only},
    {"tools-call-with-logging", no_stream},
    {"tools-call-with-progress", no_stream},
    {"tools-call-sampling", no_stream},
    {"tools-call-elicitation", no_stream},
    {"elicitation-sep1034-defaults", no_stream},
    {"elicitation-sep1330-enums", no_stream},
    {"server-sse-polling", "GET /mcp opens no event stream: it answers 405"},
    {"server-sse-multiple-streams", "GET /mcp opens no event stream: it answers 405"},
    {"resources-list", "the resources capability is not served"},
    {"resources-read-text", "the resources capability is not served"},
    {"resources-read-binary", "the resources capability is not served"},
    {"resources-templates-read", "the resources capability is not served"},
    {"resources-subscribe", "the resources capability is not served"},
    {"resources-unsubscribe", "the resources capability is not served"},
    {"prompts-list", "the prompts capability is not served"},
    {"prompts-get-simple", "the prompts capability is not served"},
    {"prompts-get-with-args", "the prompts capability is not served"},
    {"prompts-get-embedded-resource", "the prompts capability is not served"},
    {"prompts-get-with-image", "the prompts capability is not served"},
});

/// The input schema the json-schema-2020-12 scenario looks for, keyword by keyword.
std::string schema_2020_12() {
    auto doc = json_document::make_object();
    auto root = doc.root();
    root.set("$schema", "https://json-schema.org/draft/2020-12/schema");
    root.set("type", "object");
    auto address = root.add_object("$defs").add_object("address");
    address.set("type", "object");
    auto parts = address.add_object("properties");
    parts.add_object("street").set("type", "string");
    parts.add_object("city").set("type", "string");
    auto properties = root.add_object("properties");
    properties.add_object("name").set("type", "string");
    properties.add_object("address").set("$ref", "#/$defs/address");
    root.set("additionalProperties", false);
    return doc.write();
}

/**
 * @brief The served routes' tools, and the fixture tools the runner's
 * scenarios call by name.
 */
class conformance_tools final : public mcp::tool_provider {
public:
    explicit conformance_tools(const net::router& r) : routes_(r) {}

    std::vector<mcp::tool> list(const domain::http_request& caller) const override {
        auto out = routes_.list(caller);
        out.push_back({.name = "test_simple_text",
                       .title = "Simple text",
                       .description = "Answers a fixed text."});
        out.push_back({.name = "test_error_handling",
                       .title = "Error",
                       .description = "Always fails."});
        out.push_back({.name = "json_schema_2020_12_tool",
                       .title = "JSON Schema 2020-12",
                       .description = "Tool with JSON Schema 2020-12 features",
                       .input_schema = schema_2020_12()});
        return out;
    }

    boost::asio::awaitable<std::optional<mcp::tool_result>>
    call(const domain::http_request& caller,
         std::string name,
         compass::db::codec::json_value arguments) const override {
        if (name == "test_simple_text")
            co_return mcp::tool_result{.text = "This is a simple text response for testing."};
        if (name == "test_error_handling")
            co_return mcp::tool_result{
                .text = "This tool intentionally returns an error for testing", .is_error = true};
        if (name == "json_schema_2020_12_tool")
            co_return mcp::tool_result{.text = "Called."};
        co_return co_await routes_.call(caller, std::move(name), arguments);
    }

private:
    mcp::route_tools routes_;
};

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

/// The runner's exit status and what it wrote, standard error merged in.
process::program_result run_runner(const std::filesystem::path& npx,
                                   std::vector<std::string> arguments) {
    process::program_call call;
    call.arguments = {npx.string(), "--offline", std::string(runner)};
    call.arguments.insert(call.arguments.end(), arguments.begin(), arguments.end());
    call.errors = process::error_stream::merge;
    return process::run_program(call);
}

}

TEST_CASE("the official MCP conformance runner passes every server scenario /mcp "
          "serves", "[serve][mcp][conformance]") {
    const auto npx = process::find_program("npx");
    if (!npx)
        SKIP("no npx on PATH");
    if (run_runner(*npx, {"list"}).exit_code != 0)
        SKIP("the runner is not in npx's cache; fix: npx --yes " + std::string(runner) + " list");

    app::service service(local_settings(), unreachable_pool());
    net::router router;
    service.add_read_routes(router);
    mcp::register_routes(
        std::make_shared<const mcp::endpoint>(
            std::make_shared<const conformance_tools>(router),
            mcp::endpoint_options{.server_name = "compass serve",
                                  .server_version = "0.0.0-test",
                                  .instructions = {},
                                  .allowed_origins = {},
                                  .local = true}),
        router);
    app::server_options options;
    options.port = 0;
    app::http_server server(
        router, [&service](domain::http_request& r) { return service.admit(r); }, options);
    std::jthread running([&server] { server.run(); });
    const auto url = "http://127.0.0.1:" + std::to_string(server.port()) + "/mcp";

    for (const auto& s : scenarios) {
        if (!s.skipped_because.empty()) {
            UNSCOPED_INFO("skipped " << s.name << ": " << s.skipped_because);
            continue;
        }
        const auto ran = run_runner(*npx, {"server", "--url", url, "--scenario",
                                           std::string(s.name)});
        INFO(s.name << "\n" << ran.output);
        CHECK(ran.exit_code == 0);
    }
    server.stop();
}
