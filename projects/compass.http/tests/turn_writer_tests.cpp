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
#include "compass.http/agent/turn_writer.hpp"

#include <memory>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/query/sessions.hpp"
#include "compass.testing/database/scoped_cluster.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace db = compass::db;

const domain::caller ana{"team", "ana", std::nullopt};

std::string fresh() {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto conninfo = cluster->create_database();
    db::io::connection c(conninfo);
    db::io::init(c, "english");
    db::types::environment e;
    e.name = "main";
    e.root = "/work/main";
    db::io::write_environment(c, e, {}, {});
    return conninfo;
}

messages::agent_passages_event passages() {
    messages::agent_passages_event e;
    e.queries = {"lighthouse"};
    e.retrieval_ms = 3;
    return e;
}

std::int64_t new_turn(db::io::connection& c, const std::string& question) {
    messages::create_agent_session_request create;
    create.environment = "main";
    const auto session = query::create_agent_session(c, ana, create).session;
    return query::begin_agent_turn(c, ana, "main", session, question,
                                   db::codec::wire_traits<messages::agent_passages_event>::write_json(
                                       passages()),
                                   "qwen.gguf")
        .turn;
}

agent::turn_record done_record(std::int64_t turn, std::string answer,
                               std::string thought = {}) {
    agent::turn_record r;
    r.turn = turn;
    r.answer = std::move(answer);
    r.thought = std::move(thought);
    r.end = agent::turn_end::done;
    messages::agent_done_event d;
    d.cited = {1};
    d.finish_reason = "stop";
    r.done = d;
    return r;
}

}

TEST_CASE("the writer settles a turn through the pool and waits when asked to flush",
          "[http][writer]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto turn = new_turn(c, "Q?");

    app::connection_pool pool(conninfo);
    agent::turn_writer writer(pool);
    writer.record(done_record(turn, "Answer [1].", "I thought [first]."));
    writer.flush();
    CHECK(writer.dropped() == 0);

    const auto settled = c.exec(
        "SELECT status, answer, thought FROM agent.agent_turn WHERE id = $1::bigint",
        {std::to_string(turn)});
    CHECK(settled.value(0, 0) == "done");
    CHECK(settled.value(0, 1) == "Answer [1].");
    CHECK(settled.value(0, 2) == "I thought [first].");
}

TEST_CASE("a partial settles while streaming, and the terminal record replaces it",
          "[http][writer]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto turn = new_turn(c, "Q?");

    app::connection_pool pool(conninfo);
    agent::turn_writer writer(pool);
    writer.record_partial(turn, "Half", "Thinking");
    writer.flush();
    const auto streaming = c.exec(
        "SELECT status, answer, thought FROM agent.agent_turn WHERE id = $1::bigint",
        {std::to_string(turn)});
    CHECK(streaming.value(0, 0) == "streaming");
    CHECK(streaming.value(0, 1) == "Half");
    CHECK(streaming.value(0, 2) == "Thinking");

    writer.record(done_record(turn, "Whole [1].", "Thought it through."));
    writer.flush();
    const auto done = c.exec(
        "SELECT status, answer, thought FROM agent.agent_turn WHERE id = $1::bigint",
        {std::to_string(turn)});
    CHECK(done.value(0, 0) == "done");
    CHECK(done.value(0, 1) == "Whole [1].");
    CHECK(done.value(0, 2) == "Thought it through.");
}

TEST_CASE("the writer drains what it holds when it stops", "[http][writer]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto turn = new_turn(c, "Q?");
    {
        app::connection_pool pool(conninfo);
        agent::turn_writer writer(pool);
        writer.record(done_record(turn, "Answer."));
    }
    CHECK(c.exec("SELECT status FROM agent.agent_turn WHERE id = $1::bigint",
                 {std::to_string(turn)})
              .value(0, 0) == "done");
}

TEST_CASE("a failed write leaves the turn streaming and logs no content",
          "[http][writer]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto turn = new_turn(c, "Question no log should repeat?");

    std::vector<std::string> logged;
    {
        app::connection_pool unreachable("host=/nonexistent dbname=none");
        agent::turn_writer writer(unreachable, [&](std::string_view line) {
            logged.emplace_back(line);
        });
        writer.record(done_record(turn, "Answer no log should repeat [1]."));
        writer.flush();
    }
    CHECK(c.exec("SELECT status FROM agent.agent_turn WHERE id = $1::bigint",
                 {std::to_string(turn)})
              .value(0, 0) == "streaming");
    REQUIRE_FALSE(logged.empty());
    for (const auto& line : logged) {
        CHECK_THAT(line, ContainsSubstring("was not settled"));
        CHECK_THAT(line, !ContainsSubstring("Question no log"));
        CHECK_THAT(line, !ContainsSubstring("Answer no log"));
    }
}