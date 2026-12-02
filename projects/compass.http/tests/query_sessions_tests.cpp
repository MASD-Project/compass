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
#include "compass.http/query/sessions.hpp"

#include <optional>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.db/query/search.hpp"
#include "compass.http/query/writes.hpp"
#include "compass.testing/database/scoped_cluster.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace db = compass::db;

const domain::caller ana{"team", "ana", "mcp:test"};
const domain::caller bob{"team", "bob", std::nullopt};
const domain::caller reader{"public", "ana", std::nullopt};

std::string fresh() {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto conninfo = cluster->create_database();
    db::io::connection c(conninfo);
    db::io::init(c, "english");
    for (const auto* name : {"main", "other"}) {
        db::types::environment e;
        e.name = name;
        e.root = "/work/" + std::string(name);
        db::io::write_environment(c, e, {}, {});
    }
    return conninfo;
}

messages::agent_passages_event passages(std::uint32_t retrieval_ms = 5) {
    messages::agent_passages_event e;
    e.queries = {"lighthouse keeper"};
    messages::agent_passage p;
    p.number = 1;
    p.org_id = "HELLO";
    p.title = "Hello";
    p.type = "knowledge";
    p.path = "doc/hello.org";
    p.heading_path = {"The log"};
    p.anchor = "the-log";
    p.kind = messages::hit_kind::knowledge;
    e.passages.push_back(std::move(p));
    e.retrieval_ms = retrieval_ms;
    return e;
}

template <typename T>
std::string json_of(const T& value) {
    return db::codec::wire_traits<T>::write_json(value);
}

std::int64_t new_session(db::io::connection& c, const domain::caller& who,
                         std::optional<std::string> title = std::nullopt,
                         const std::string& environment = "main") {
    messages::create_agent_session_request r;
    r.environment = environment;
    r.title = std::move(title);
    return query::create_agent_session(c, who, r).session;
}

query::agent_begin_turn ask(db::io::connection& c, const domain::caller& who,
                            std::int64_t session, const std::string& question,
                            const std::string& environment = "main") {
    return query::begin_agent_turn(c, who, environment, session, question,
                                   json_of(passages()), "qwen.gguf");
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
    d.total_ms = 42;
    d.finish_reason = "stop";
    d.context_tokens = 65536;
    d.history_budget = 24000;
    d.history_turns = 1;
    d.history_bytes = 42;
    d.dropped_turns = 2;
    r.done = d;
    return r;
}

}

TEST_CASE("a session is created, listed, read and deleted within its triple",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);

    const auto first = new_session(c, ana);
    const auto titled = new_session(c, ana, "  Given title  ");
    static_cast<void>(query::begin_agent_turn(c, ana, "main", first, "How do I build?",
                                              json_of(passages()), "qwen.gguf"));
    query::finish_agent_turn(c, done_record(1, "With cmake [1].", "Build it first."));

    messages::list_agent_sessions_request list;
    list.environment = "main";
    list.limit = 10;
    const auto listed = query::list_agent_sessions(c, ana, list);
    REQUIRE(listed.sessions.size() == 2);
    CHECK(listed.sessions[0].session == first);
    CHECK(listed.sessions[0].title == "How do I build?");
    CHECK(listed.sessions[0].turns == 1);
    CHECK(listed.sessions[1].session == titled);
    CHECK(listed.sessions[1].title == "Given title");
    CHECK(listed.sessions[1].turns == 0);

    messages::get_agent_session_request get;
    get.environment = "main";
    get.session = first;
    const auto read = query::get_agent_session(c, ana, get);
    REQUIRE(read);
    CHECK(read->session == first);
    CHECK(read->environment == "main");
    CHECK(read->title == "How do I build?");
    REQUIRE(read->turns.size() == 1);
    CHECK(read->turns[0].ord == 1);
    CHECK(read->turns[0].question == "How do I build?");
    CHECK(read->turns[0].answer == "With cmake [1].");
    CHECK(read->turns[0].thought == "Build it first.");
    CHECK(read->turns[0].status == messages::agent_turn_status::done);
    CHECK(read->turns[0].retrieval == passages());
    REQUIRE(read->turns[0].done);
    CHECK(read->turns[0].done->cited == std::vector<std::uint32_t>{1});
    CHECK(read->turns[0].done->context_tokens == 65536);
    CHECK(read->turns[0].done->history_budget == 24000);
    CHECK(read->turns[0].done->history_turns == 1);
    CHECK(read->turns[0].done->history_bytes == 42);
    CHECK(read->turns[0].done->dropped_turns == 2);
    CHECK_FALSE(read->turns[0].failure);

    messages::delete_agent_session_request del;
    del.environment = "main";
    del.session = first;
    query::delete_agent_session(c, ana, del);
    CHECK_FALSE(query::get_agent_session(c, ana, get));
    CHECK(c.exec("SELECT count(*) FROM agent.agent_turn").value(0, 0) == "0");
    query::delete_agent_session(c, ana, del);
}

TEST_CASE("a session of another subject, view or environment is absent",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);

    messages::get_agent_session_request get;
    get.environment = "main";
    get.session = session;
    CHECK_FALSE(query::get_agent_session(c, bob, get));
    CHECK_FALSE(query::get_agent_session(c, reader, get));
    get.environment = "other";
    CHECK_FALSE(query::get_agent_session(c, ana, get));

    messages::list_agent_sessions_request list;
    list.environment = "main";
    CHECK(query::list_agent_sessions(c, bob, list).sessions.empty());
    CHECK(query::list_agent_sessions(c, reader, list).sessions.empty());

    CHECK_THROWS_AS(ask(c, bob, session, "why?"), query::rejected_write);
    messages::delete_agent_session_request del;
    del.environment = "main";
    del.session = session;
    CHECK_THROWS_AS(query::delete_agent_session(c, bob, del), query::rejected_write);
    CHECK_THROWS_AS(query::delete_agent_session(c, reader, del), query::rejected_write);
    get.environment = "main";
    CHECK(query::get_agent_session(c, ana, get).has_value());

    messages::create_agent_session_request unknown;
    unknown.environment = "nowhere";
    CHECK_THROWS_AS(query::create_agent_session(c, ana, unknown), db::query::unknown_environment);
    CHECK_THROWS_AS(query::create_agent_session(c, domain::caller{"team", " ", {}}, unknown),
                    query::rejected_write);
}

TEST_CASE("an ask takes the next ord under the session's lock and stores its event",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);

    const auto first = ask(c, ana, session, "First?");
    const auto second = ask(c, ana, session, "Second?");
    CHECK(first.ord == 1);
    CHECK(second.ord == 2);
    CHECK(first.turn != second.turn);

    const auto stored = c.exec(
        "SELECT question, status, retrieval::text, model, actor, ord\n"
        "FROM agent.agent_turn WHERE id = $1::bigint",
        {std::to_string(first.turn)});
    REQUIRE(stored.rows() == 1);
    CHECK(stored.value(0, 0) == "First?");
    CHECK(stored.value(0, 1) == "streaming");
    CHECK(db::codec::wire_traits<messages::agent_passages_event>::read_json(
              stored.value(0, 2)) == passages());
    CHECK(stored.value(0, 3) == "qwen.gguf");
    CHECK(stored.value(0, 4) == "mcp:test");
    CHECK(stored.value(0, 5) == "1");

    const auto titled = query::load_agent_session(c, ana, "main", session, 8);
    REQUIRE(titled);
    CHECK(titled->title == "First?");
    CHECK(titled->last_question == "Second?");
    CHECK(titled->history.empty());
}

TEST_CASE("a partial answer is visible while streaming, and the terminal record wins",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);
    const auto began = ask(c, ana, session, "Q?");

    query::save_agent_partial(c, began.turn, "Half", "Thinking");
    messages::get_agent_session_request get;
    get.environment = "main";
    get.session = session;
    auto read = query::get_agent_session(c, ana, get);
    REQUIRE(read);
    REQUIRE(read->turns.size() == 1);
    CHECK(read->turns[0].status == messages::agent_turn_status::streaming);
    CHECK(read->turns[0].answer == "Half");
    CHECK(read->turns[0].thought == "Thinking");

    query::finish_agent_turn(c, done_record(began.turn, "Whole [1]."));
    query::save_agent_partial(c, began.turn, "late", "");
    query::finish_agent_turn(c, done_record(began.turn, "later"));
    read = query::get_agent_session(c, ana, get);
    REQUIRE(read);
    CHECK(read->turns[0].status == messages::agent_turn_status::done);
    CHECK(read->turns[0].answer == "Whole [1].");
    CHECK(read->turns[0].done->total_ms == 42);
}

TEST_CASE("a turn settles as failed or stopped, and a server's failure is stored",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);
    const auto failing = ask(c, ana, session, "Q?");
    agent::turn_record failure;
    failure.turn = failing.turn;
    failure.answer = "";
    failure.end = agent::turn_end::failed;
    messages::agent_failure_event e;
    e.code = messages::agent_health::not_running;
    e.message = "not running";
    failure.failure = e;
    query::finish_agent_turn(c, failure);

    const auto stopped = ask(c, ana, session, "Q2?");
    agent::turn_record cut;
    cut.turn = stopped.turn;
    cut.answer = "Partial";
    cut.end = agent::turn_end::stopped;
    query::finish_agent_turn(c, cut);

    messages::get_agent_session_request get;
    get.environment = "main";
    get.session = session;
    const auto read = query::get_agent_session(c, ana, get);
    REQUIRE(read);
    REQUIRE(read->turns.size() == 2);
    CHECK(read->turns[0].status == messages::agent_turn_status::failed);
    REQUIRE(read->turns[0].failure);
    CHECK(read->turns[0].failure->code == messages::agent_health::not_running);
    CHECK_FALSE(read->turns[0].done);
    CHECK(read->turns[1].status == messages::agent_turn_status::stopped);
    CHECK(read->turns[1].answer == "Partial");
    CHECK_FALSE(read->turns[1].done);
    CHECK_FALSE(read->turns[1].failure);
}

TEST_CASE("startup recovery cuts every turn left streaming", "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);
    ask(c, ana, session, "One?");
    ask(c, ana, session, "Two?");
    CHECK(query::recover_agent_turns(c) == 2);
    CHECK(query::recover_agent_turns(c) == 0);
    CHECK(c.exec("SELECT count(*) FROM agent.agent_turn WHERE status = 'cut'").value(0, 0) ==
          "2");
}

TEST_CASE("history holds only done exchanges, oldest first, and the last question",
          "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);
    const auto one = ask(c, ana, session, "One?");
    query::finish_agent_turn(c, done_record(one.turn, "Answer one [1]."));
    const auto two = ask(c, ana, session, "Two?");
    agent::turn_record stopped;
    stopped.turn = two.turn;
    stopped.answer = "half";
    stopped.end = agent::turn_end::stopped;
    query::finish_agent_turn(c, stopped);
    const auto three = ask(c, ana, session, "Three?");
    query::finish_agent_turn(c, done_record(three.turn, "Answer three [2]."));

    const auto state = query::load_agent_session(c, ana, "main", session, 8);
    REQUIRE(state);
    REQUIRE(state->history.size() == 2);
    CHECK(state->history[0].question == "One?");
    CHECK(state->history[0].answer == "Answer one [1].");
    CHECK(state->history[1].question == "Three?");
    CHECK(state->history[1].answer == "Answer three [2].");
    CHECK(state->last_question == "Three?");
    CHECK(state->done_turns == 2);

    const auto newest = query::load_agent_session(c, ana, "main", session, 1);
    REQUIRE(newest);
    REQUIRE(newest->history.size() == 1);
    CHECK(newest->history[0].question == "Three?");
    CHECK(newest->done_turns == 2);
}

TEST_CASE("a stored event that is not the one compass wrote is an error", "[http][sessions]") {
    const auto conninfo = fresh();
    db::io::connection c(conninfo);
    const auto session = new_session(c, ana);
    const auto began = ask(c, ana, session, "Q?");
    c.exec("UPDATE agent.agent_turn SET retrieval = '{\"wrong\":true}'::jsonb "
           "WHERE id = $1::bigint",
           {std::to_string(began.turn)});
    messages::get_agent_session_request get;
    get.environment = "main";
    get.session = session;
    CHECK_THROWS_AS(query::get_agent_session(c, ana, get), db::io::error);
}