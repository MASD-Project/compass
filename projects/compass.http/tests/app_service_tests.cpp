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
#include "compass.http/app/service.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include "compass.http/net/binding.hpp"
#include "compass.http/ops/views.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;

/// A pool whose database is never reached: a test that touches it fails.
app::connection_pool& unreachable_pool() {
    static app::connection_pool pool("host=/nonexistent dbname=none");
    return pool;
}

types::settings settings() {
    types::settings s;
    s.views = ops::default_views();
    return s;
}

domain::http_response call(const net::router& r, domain::http_request req) {
    const auto path = req.target.substr(0, req.target.find('?'));
    const auto route = r.match(req.method, path, req.path_params);
    REQUIRE(route);
    for (auto& [name, value] : net::query_parameters(req.target))
        req.query_params.try_emplace(name, value);
    boost::asio::io_context io;
    auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
    io.run();
    return done.get();
}

}

TEST_CASE("the router's start-up gates accept every read route", "[serve][app]") {
    net::router r;
    app::service s(settings(), unreachable_pool());
    s.add_read_routes(r);
    CHECK(r.uncatalogued().empty());
    const auto catalogue = app::catalogue_json(r);
    for (const auto* tool : {"search_documents", "list_facets", "list_documents",
                             "get_document", "get_document_image", "list_backlinks",
                             "get_graph", "list_environments",
                             "get_version", "get_sprint_state", "get_sprint_charts",
                             "list_scenarios_to_test",
                             "get_work_item", "list_backlog", "get_run", "list_notes",
                             "get_attachment", "get_scenario", "get_catalogue",
                             "list_agent_sessions", "get_agent_session"})
        CHECK_THAT(catalogue, ContainsSubstring(std::string("\"tool\":\"") + tool + "\""));
    CHECK(r.routes().size() == 21);
}

TEST_CASE("a streamed session ask is catalogued as a stream and no tool", "[serve][app]") {
    net::router r;
    app::service s(settings(), unreachable_pool());
    s.add_agent_routes(r);
    CHECK(r.uncatalogued().empty());
    const auto catalogue = app::catalogue_json(r);
    CHECK_THAT(catalogue, ContainsSubstring("\"tool\":\"ask_agent_session\""));
    CHECK_THAT(catalogue, ContainsSubstring("\"stream\":true"));
    CHECK_THAT(catalogue, ContainsSubstring("\"answers_no_tool\":true"));
    CHECK_THAT(catalogue, ContainsSubstring("\"method\":\"POST\""));
    CHECK_THAT(catalogue, ContainsSubstring("\"path\":\"/v1/{environment}/agent/sessions/"
                                            "{session}/ask\""));
}

TEST_CASE("a request is admitted only with a view the service serves and "
          "the gateway's secret", "[serve][app]") {
    auto with_secret = settings();
    with_secret.gateway_secret = "s3cret";
    const app::service guarded(with_secret, unreachable_pool());
    domain::http_request req;
    req.headers["compass-view"] = "team";
    const auto refused = guarded.admit(req);
    REQUIRE(refused);
    CHECK(refused->status == domain::http_status::forbidden);
    req.headers["compass-secret"] = "s3cret";
    CHECK_FALSE(guarded.admit(req));
    for (const auto& wrong : {std::string("s3cre"), std::string("s3cret!"),
                              std::string("S3cret"), std::string(),
                              std::string("s3cret\0", 7)}) {
        req.headers["compass-secret"] = wrong;
        CHECK(guarded.admit(req));
    }
    req.headers["compass-secret"] = "s3cret";
    req.headers["host"] = "evil.example";
    CHECK_FALSE(guarded.admit(req));

    const app::service open(settings(), unreachable_pool());
    domain::http_request none;
    none.headers["host"] = "127.0.0.1:8080";
    const auto no_view = open.admit(none);
    REQUIRE(no_view);
    CHECK(no_view->status == domain::http_status::unauthorized);
    CHECK_THAT(no_view->body, ContainsSubstring("no_view"));
    none.headers["compass-view"] = "secret-club";
    CHECK(open.admit(none));

    auto local = settings();
    local.local_view = "team";
    local.local_subject = "dev";
    const app::service at_home(local, unreachable_pool());
    domain::http_request bare;
    bare.headers["host"] = "localhost:8080";
    CHECK_FALSE(at_home.admit(bare));
    CHECK(bare.headers.at("compass-view") == "team");
    CHECK(bare.headers.at("compass-subject") == "dev");
}

TEST_CASE("a service with no gateway answers only a Host that names this machine",
          "[serve][app]") {
    auto local = settings();
    local.local_view = "team";
    const app::service at_home(local, unreachable_pool());
    for (const auto* host : {"localhost", "LocalHost:8080", "127.0.0.1", "127.0.0.1:9",
                             "127.1.2.3:80", "[::1]", "[::1]:8080"}) {
        domain::http_request req;
        req.headers["host"] = host;
        INFO(host);
        CHECK_FALSE(at_home.admit(req));
    }
    for (const auto* host : {"", "evil.example", "evil.example:8080", "localhost.evil.example",
                             "10.0.0.1:8080", "[::2]:8080", "[::1"}) {
        domain::http_request req;
        req.headers["host"] = host;
        INFO(host);
        const auto refused = at_home.admit(req);
        REQUIRE(refused);
        CHECK(refused->status == domain::http_status::forbidden);
    }
}

TEST_CASE("a read route refuses a parameter it does not take before it "
          "reads the database", "[serve][app]") {
    net::router r;
    app::service s(settings(), unreachable_pool());
    s.add_read_routes(r);
    domain::http_request req;
    req.target = "/v1/main/search?q=x&colour=red";
    req.headers["compass-view"] = "team";
    const auto response = call(r, req);
    CHECK(response.status == domain::http_status::bad_request);
    CHECK_THAT(response.body, ContainsSubstring("invalid"));
    CHECK_THAT(response.body, ContainsSubstring("colour"));
}

TEST_CASE("a read route refuses a limit above its ceiling and a parameter that is "
          "not UTF-8 before it reads the database", "[serve][app]") {
    net::router r;
    app::service s(settings(), unreachable_pool());
    s.add_read_routes(r);
    for (const auto* target : {"/v1/main/search?q=x&limit=101",
                               "/v1/main/documents?limit=4294967295",
                               "/v1/main/search?q=%ff%fe", "/v1/main/search?q=%c0%af",
                               "/v1/main/search?q=%ed%a0%80", "/v1/main/search?q=a%00b",
                               "/v1/main/documents?type=%e2%82"}) {
        domain::http_request req;
        req.target = target;
        req.headers["compass-view"] = "team";
        INFO(target);
        const auto response = call(r, req);
        CHECK(response.status == domain::http_status::bad_request);
        CHECK_THAT(response.body, ContainsSubstring("invalid"));
    }
}

TEST_CASE("a parameter is text when it is well-formed UTF-8 without NUL", "[serve][net]") {
    CHECK(net::is_text(""));
    CHECK(net::is_text("plain"));
    CHECK(net::is_text("caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80"));
    CHECK_FALSE(net::is_text(std::string("a\0b", 3)));
    CHECK_FALSE(net::is_text("\xff"));
    CHECK_FALSE(net::is_text("\xc3"));
    CHECK_FALSE(net::is_text("\xc0\xaf"));
    CHECK_FALSE(net::is_text("\xed\xa0\x80"));
    CHECK_FALSE(net::is_text("\xf4\x90\x80\x80"));
    CHECK_FALSE(net::is_text("\xe2\x28\xa1"));
}

TEST_CASE("a service with no gateway refuses a page of another site, or of another port "
          "of this machine", "[serve][app]") {
    auto local = settings();
    local.local_view = "team";
    const app::service at_home(local, unreachable_pool());
    const auto admitted = [&](const std::string& origin, const std::string& site) {
        domain::http_request req;
        req.headers["host"] = "127.0.0.1:18147";
        if (!origin.empty())
            req.headers["origin"] = origin;
        if (!site.empty())
            req.headers["sec-fetch-site"] = site;
        const auto refused = at_home.admit(req);
        if (refused)
            CHECK(refused->status == domain::http_status::forbidden);
        return !refused;
    };
    CHECK(admitted("", ""));
    CHECK(admitted("http://127.0.0.1:18147", "same-origin"));
    CHECK(admitted("", "none"));
    CHECK_FALSE(admitted("https://evil.example", "cross-site"));
    CHECK_FALSE(admitted("https://evil.example", ""));
    CHECK_FALSE(admitted("", "cross-site"));
    CHECK_FALSE(admitted("", "same-site"));
    CHECK_FALSE(admitted("http://127.0.0.1:3000", ""));
    CHECK_FALSE(admitted("http://localhost:18147", ""));
    CHECK_FALSE(admitted("https://127.0.0.1:18147", ""));
    CHECK_FALSE(admitted("null", ""));

    CHECK(app::from_another_site(domain::http_request{}) == std::nullopt);
    auto gateway = settings();
    gateway.gateway_secret = "s3cret";
    const app::service behind(gateway, unreachable_pool());
    domain::http_request through;
    through.headers["compass-secret"] = "s3cret";
    through.headers["compass-view"] = "team";
    through.headers["origin"] = "https://compass.example.org";
    through.headers["sec-fetch-site"] = "same-site";
    CHECK_FALSE(behind.admit(through));
}
