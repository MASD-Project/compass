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
#include "compass.cli/config/serve_settings.hpp"

#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace {

using namespace compass::cli;
using Catch::Matchers::ContainsSubstring;

constexpr std::string_view page =
    "#+title: Compass configuration\n"
    "\n"
    "* Serve\n"
    "\n"
    "| setting | value        |\n"
    "|---------+--------------|\n"
    "| listen  | 0.0.0.0:9000 |\n"
    "\n"
    "* Views\n"
    "\n"
    "| view   | documents      |\n"
    "|--------+----------------|\n"
    "| team   | all            |\n"
    "| guides | type: knowledge |\n"
    "\n"
    "* Note kinds\n"
    "\n"
    "| kind     | meaning                   |\n"
    "|----------+---------------------------|\n"
    "| defect   | The product is wrong.     |\n"
    "| question | The tester needs an answer. |\n";

}

TEST_CASE("serve reads its address and views from the page, and "
          "its database and secret from the local settings", "[config][serve]") {
    config::local_settings local;
    local.database = "dbname=compass";
    local.serve_secret = "s3cret";
    const auto s = config::read_serve_settings(page, local, "", "ana");
    REQUIRE(s);
    CHECK(s->server.address == "0.0.0.0");
    CHECK(s->server.port == 9000);
    REQUIRE(s->service.views.size() == 2);
    CHECK(s->service.views[1].name == "guides");
    CHECK(s->service.views[1].documents == "type: knowledge");
    CHECK(s->service.note_kinds == std::vector<std::string>{"defect", "question"});
    CHECK(s->database == "dbname=compass");
    CHECK(s->service.gateway_secret == "s3cret");
    CHECK_FALSE(s->service.local_view);
}

TEST_CASE("serve's listen address is the flag, else the local settings', else the "
          "page's, else 127.0.0.1:8080", "[config][serve]") {
    config::local_settings local;
    CHECK(config::read_serve_settings(page, local, "[::1]:7000", "ana")->server.address ==
          "::1");
    local.serve_listen = "127.0.0.1:7001";
    CHECK(config::read_serve_settings(page, local, "", "ana")->server.port == 7001);
    CHECK(config::read_serve_settings(page, local, "127.0.0.1:7002", "ana")->server.port ==
          7002);
    const auto bare = config::read_serve_settings("#+title: x\n", {}, "", "ana");
    REQUIRE(bare);
    CHECK(bare->server.address == "127.0.0.1");
    CHECK(bare->server.port == 8080);
    CHECK(bare->service.views.size() == 3);
    CHECK(bare->service.note_kinds.empty());
}

TEST_CASE("serve with no gateway secret reads a request that names no view as the "
          "local caller through team", "[config][serve]") {
    const auto s = config::read_serve_settings(page, {}, "127.0.0.1:9000", "ana");
    REQUIRE(s);
    CHECK(s->service.local_view == "team");
    CHECK(s->service.local_subject == "ana");
    CHECK(config::read_serve_settings(page, {}, "[::1]:9000", "ana"));
}

TEST_CASE("serve with no gateway secret refuses to listen beyond loopback",
          "[config][serve]") {
    for (const auto listen : {"", "0.0.0.0:9000", "[::]:9000", "192.168.1.4:9000"})
        CHECK_THAT(config::read_serve_settings(page, {}, listen, "ana").error(),
                   ContainsSubstring("#+serve_secret:"));
    config::local_settings local;
    local.serve_secret = "s3cret";
    CHECK(config::read_serve_settings(page, local, "0.0.0.0:9000", "ana"));
}

TEST_CASE("serve with no gateway secret refuses views that declare no team",
          "[config][serve]") {
    CHECK_THAT(config::read_serve_settings("* Views\n\n| view | documents |\n|-+-|\n"
                                           "| guides | type: knowledge |\n",
                                           {}, "", "ana")
                   .error(),
               ContainsSubstring("the view team"));
}

TEST_CASE("serve refuses a listen address, a setting or a view it cannot use",
          "[config][serve]") {
    CHECK_THAT(config::read_serve_settings(page, {}, "localhost", "ana").error(),
               ContainsSubstring("is not host:port"));
    CHECK_THAT(config::read_serve_settings(page, {}, "127.0.0.1:99999", "ana").error(),
               ContainsSubstring("no port"));
    CHECK_THAT(config::read_serve_settings("* Serve\n\n| setting | value |\n|-+-|\n"
                                           "| colour | red |\n",
                                           {}, "", "ana")
                   .error(),
               ContainsSubstring("'colour'"));
    for (const auto* retired : {"link_template", "image_template"}) {
        const auto error = config::read_serve_settings(
                               std::string("* Serve\n\n| setting | value |\n|-+-|\n| ")
                                   + retired + " | /docs/{id} |\n",
                               {}, "", "ana")
                               .error();
        CHECK_THAT(error, ContainsSubstring(std::string("'") + retired + "'"));
        CHECK_THAT(error, ContainsSubstring("no longer reads"));
        CHECK_THAT(error, ContainsSubstring("delete the row"));
    }
    CHECK_THAT(config::read_serve_settings("* Views\n\n| view | documents |\n|-+-|\n"
                                           "| odd | colour: red |\n",
                                           {}, "", "ana")
                   .error(),
               ContainsSubstring("the view odd"));
    CHECK_THAT(config::read_serve_settings("* Note kinds\n\n| kind | meaning |\n|-+-|\n"
                                           "| defect | a |\n| defect | b |\n",
                                           {}, "", "ana")
                   .error(),
               ContainsSubstring("'defect' twice"));
}

TEST_CASE("serve's agent asks llama-server where * Serve says, else on 127.0.0.1:8081",
          "[config][serve]") {
    const auto bare = config::read_serve_settings("#+title: x\n", {}, "", "ana");
    REQUIRE(bare);
    CHECK(bare->service.agent.host == "127.0.0.1");
    CHECK(bare->service.agent.port == 8081);
    CHECK_THAT(bare->service.agent.model, ContainsSubstring("Qwen2.5-7B-Instruct-Q4_K_M.gguf"));

    const std::string with_agent = "* Serve\n\n| setting | value |\n|-+-|\n"
                                   "| agent_server | [::1]:8425 |\n"
                                   "| agent_model | /models/m.gguf |\n";
    const auto s = config::read_serve_settings(with_agent, {}, "", "ana");
    REQUIRE(s);
    CHECK(s->service.agent.host == "::1");
    CHECK(s->service.agent.port == 8425);
    CHECK(s->service.agent.model == "/models/m.gguf");

    CHECK_THAT(config::read_serve_settings(
                   "* Serve\n\n| setting | value |\n|-+-|\n| agent_server | nowhere |\n", {},
                   "", "ana")
                   .error(),
               ContainsSubstring("the agent's server 'nowhere' is not host:port"));
    compass::http::types::agent_settings flag;
    REQUIRE(config::parse_agent_server("127.0.0.1:8426", flag));
    CHECK(flag.port == 8426);
    CHECK_FALSE(config::parse_agent_server("127.0.0.1:0", flag));
}
