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
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/mcp/route_tools.hpp"
#include "compass.http/net/binding.hpp"
#include "compass.http/openapi/document.hpp"
#include "compass.http/ops/views.hpp"
#include "compass.http/web/bundle.hpp"
#include "compass.testing/filesystem/scoped_directory.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace fs = std::filesystem;

constexpr std::string_view index_html = "<!doctype html><title>compass</title>";
constexpr std::string_view script = "console.log('compass.web');";

void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

/// A build of compass.web as Vite lays it out, with a file beside it it must not serve.
struct built final {
    compass::testing::filesystem::scoped_directory root{"compass.http.tests"};
    fs::path dist = root.path() / "web";
    built() {
        write(dist / "index.html", index_html);
        write(dist / "assets" / "index-AB12cd34.js", script);
        write(dist / "assets" / "compass_rose-9f8e7d6c.svg", "<svg/>");
        write(root.path() / "secret.txt", "not compass.web's");
    }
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

/// Every route compass serve serves, compass.web's last, over no database.
struct served final {
    app::service service{local_settings(), unreachable_pool()};
    net::router router;
    web::pages pages;
    explicit served(web::bundle b) {
        service.add_read_routes(router);
        service.add_write_routes(router);
        service.add_mcp_routes(router);
        service.add_openapi_routes(router);
        pages = web::add_routes(router, std::move(b));
    }
};

/// The headers of a browser following a link on another site.
std::map<std::string, std::string> navigation_from(std::string_view site,
                                                   std::string_view host = "127.0.0.1:8433") {
    return {{"host", std::string(host)},
            {"sec-fetch-site", std::string(site)},
            {"sec-fetch-mode", "navigate"},
            {"sec-fetch-dest", "document"}};
}

domain::http_response get(const served& s, const std::string& target,
                          std::map<std::string, std::string> headers = {
                              {"host", "127.0.0.1:8433"}}) {
    domain::http_request req;
    req.method = domain::http_method::get;
    req.target = target;
    for (auto& [name, value] : headers)
        req.headers[name] = value;
    if (auto refused = s.service.admit(req, s.pages.opened_by(req)))
        return *refused;
    const auto path = req.target.substr(0, req.target.find('?'));
    const auto route = s.router.match(req.method, path, req.path_params);
    if (!route)
        return domain::http_response::not_found();
    boost::asio::io_context io;
    auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
    io.run();
    return done.get();
}

}

TEST_CASE("compass.web ships in share/compass/web beside the binary's directory",
          "[serve][web]") {
    CHECK(web::bundle_directory("/opt/compass/bin/compass").generic_string() ==
          "/opt/compass/share/compass/web");
    CHECK(web::bundle_directory("/home/u/.local/opt/compass/bin/compass").generic_string() ==
          "/home/u/.local/opt/compass/share/compass/web");
}

TEST_CASE("a bundle holds every file of the build by its path, and no other",
          "[serve][web]") {
    const built b;
    const auto read = web::read_bundle(b.dist);
    CHECK(read.holds_application());
    CHECK(read.files.size() == 3);
    REQUIRE(read.files.contains("assets/index-AB12cd34.js"));
    CHECK(read.files.at("assets/index-AB12cd34.js").bytes == script);
    CHECK(read.files.at("assets/index-AB12cd34.js").content_type ==
          "text/javascript; charset=utf-8");
    CHECK(read.files.at("assets/compass_rose-9f8e7d6c.svg").content_type == "image/svg+xml");
    CHECK(read.files.at("index.html").content_type == "text/html; charset=utf-8");
}

TEST_CASE("a bundle leaves out and names what it cannot read, and reads the rest",
          "[serve][web]") {
    const built b;
    const auto locked = b.dist / "locked";
    write(locked / "hidden.js", script);
    fs::permissions(locked, fs::perms::none);
    struct unlock final {
        fs::path path;
        ~unlock() { fs::permissions(path, fs::perms::owner_all); }
    } const restore{locked};
    if (std::ifstream(locked / "hidden.js"))
        SKIP("this account reads a directory whose permissions are none, as root does");

    const auto read = web::read_bundle(b.dist);
    CHECK(read.holds_application());
    CHECK(read.files.size() == 3);
    REQUIRE(read.unread.size() == 1);
    CHECK_THAT(read.unread.front(), ContainsSubstring("locked"));
}

TEST_CASE("a build with no compass.web is an empty bundle", "[serve][web]") {
    const built b;
    const auto read = web::read_bundle(b.root.path() / "missing");
    CHECK(read.files.empty());
    CHECK_FALSE(read.holds_application());
}

TEST_CASE("compass serves compass.web's files and opens a screen's address on its page",
          "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.dist));

    const auto page = get(s, "/");
    CHECK(page.status == domain::http_status::ok);
    CHECK(page.body == index_html);
    CHECK(page.content_type == "text/html; charset=utf-8");
    CHECK(page.headers.at("Cache-Control") == "no-cache");

    const auto asset = get(s, "/assets/index-AB12cd34.js");
    CHECK(asset.status == domain::http_status::ok);
    CHECK(asset.body == script);
    CHECK(asset.headers.at("Cache-Control") == "public, max-age=31536000, immutable");

    for (const auto* screen : {"/compass/search", "/compass/graph", "/compass", "/x/y/z"}) {
        INFO(screen);
        const auto opened = get(s, screen);
        CHECK(opened.status == domain::http_status::ok);
        CHECK(opened.body == index_html);
    }
}

TEST_CASE("compass.web's routes never answer an API address, a missing asset or a file "
          "outside the build with the page",
          "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.dist));

    for (const auto* missing : {"/v1/nowhere", "/v1", "/mcp/x", "/swagger/index.html",
                                "/assets/index-00000000.js", "/../secret.txt",
                                "/assets/../../secret.txt"}) {
        INFO(missing);
        const auto answered = get(s, missing);
        CHECK(answered.body.find("not compass.web's") == std::string::npos);
        if (std::string_view(missing) != "/../secret.txt")
            CHECK(answered.status == domain::http_status::not_found);
    }
    const auto api = get(s, "/v1/nowhere");
    CHECK(api.content_type == "application/json");
    CHECK_THAT(api.body, ContainsSubstring("No route answers GET /v1/nowhere."));

    const auto swagger = get(s, "/swagger");
    CHECK_THAT(swagger.body, ContainsSubstring("SwaggerUIBundle"));
}

TEST_CASE("compass with no compass.web beside it says so at its address", "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.root.path() / "missing"));
    const auto page = get(s, "/compass/search");
    CHECK(page.status == domain::http_status::not_found);
    CHECK_THAT(page.body, ContainsSubstring("compass.web is not installed beside this compass"));
}

TEST_CASE("a link on another site opens compass.web's pages, which no frame may hold",
          "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.dist));

    for (const auto* target : {"/", "/compass/search", "/compass/search?q=x"}) {
        for (const auto* site : {"cross-site", "same-site"}) {
            INFO(target << " from " << site);
            const auto opened = get(s, target, navigation_from(site));
            CHECK(opened.status == domain::http_status::ok);
            CHECK(opened.body == index_html);
            CHECK(opened.headers.at("Content-Security-Policy") == "frame-ancestors 'none'");
            CHECK(opened.headers.at("X-Frame-Options") == "DENY");
        }
    }
    CHECK(get(s, "/compass/search", navigation_from("cross-site", "localhost:8433")).status ==
          domain::http_status::ok);
    CHECK(get(s, "/assets/index-AB12cd34.js").headers.at("Content-Security-Policy") ==
          "frame-ancestors 'none'");
}

TEST_CASE("another site can neither fetch, frame nor rebind compass.web's pages, nor "
          "navigate to the API",
          "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.dist));

    for (const auto* target : {"/", "/compass/search", "/assets/index-AB12cd34.js"}) {
        INFO(target);
        CHECK(get(s, target, {{"host", "evil.example"}}).status ==
              domain::http_status::forbidden);
        CHECK(get(s, target, {{"host", "127.0.0.1:8433"}, {"sec-fetch-site", "cross-site"}})
                  .status == domain::http_status::forbidden);
        auto fetched = navigation_from("cross-site");
        fetched["sec-fetch-mode"] = "cors";
        fetched["sec-fetch-dest"] = "empty";
        CHECK(get(s, target, fetched).status == domain::http_status::forbidden);
        auto framed = navigation_from("cross-site");
        framed["sec-fetch-dest"] = "iframe";
        CHECK(get(s, target, framed).status == domain::http_status::forbidden);
        CHECK(get(s, target, navigation_from("cross-site", "evil.example")).status ==
              domain::http_status::forbidden);
    }
    for (const auto* target : {"/v1/environments", "/v1/catalogue", "/mcp", "/swagger",
                               "/openapi.json", "/assets/index-AB12cd34.js"}) {
        INFO(target);
        CHECK(get(s, target, navigation_from("cross-site")).status ==
              domain::http_status::forbidden);
    }
}

TEST_CASE("compass.web's routes pass the start-up gates, are in the OpenAPI document and "
          "are no MCP tool",
          "[serve][web]") {
    const built b;
    const served s(web::read_bundle(b.dist));

    CHECK(s.router.uncatalogued().empty());
    const domain::http_request req;
    for (const auto& t : mcp::route_tools(s.router).list(req)) {
        INFO(t.name);
        CHECK_FALSE(t.name.starts_with("get_web"));
    }

    const auto document = compass::db::codec::json_document::parse(
        openapi::document_json(s.router, {"compass", "test", "0"}));
    REQUIRE(document);
    const auto paths = document->root().member("paths");
    CHECK(paths.member("/").member("get").member("operationId").text_or() == "get_web_index");
    CHECK(paths.member("/{path}").member("get").member("operationId").text_or() ==
          "get_web_file");
}
