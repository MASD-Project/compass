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
#include "compass.http/query/writes.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/ops/extract.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.db/query/testing.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/messages/testing_queries_protocol.hpp"
#include "compass.http/net/binding.hpp"
#include "compass.http/ops/views.hpp"
#include "compass.store/ops/blob_hash.hpp"
#include "compass.testing/database/scoped_cluster.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
using compass::db::codec::json_document;
using domain::http_method;
using domain::http_status;
namespace db = compass::db;

std::string page(std::string_view id, std::string_view type, std::string_view audience,
                 std::string_view body) {
    std::string out = ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n#+title: " +
        std::string(id) + "\n#+type: " + std::string(type) + "\n";
    if (!audience.empty())
        out += "#+audience: " + std::string(audience) + "\n";
    return out + "\n" + std::string(body) + "\n";
}

std::string scenario(std::string_view id, std::string_view story, std::string_view audience = "",
                     std::string_view step_three = "Close the widget.") {
    return page(id, "test_scenario", audience,
                "This page documents a test scenario.\n\n* Scenario Info\n\n"
                "| Field         | Value |\n|---------------+-------|\n"
                "| Parent story  | [[id:" + std::string(story) + "][Story]] |\n\n"
                "* Steps\n\n** Log in\n\n- Sign in.\n\n** Open\n\n- Open it.\n\n"
                "** Close\n\n- " + std::string(step_three));
}

/*
 * Sprint SPRINT-1 holds STORY-1, with scenarios SC-1 and SC-2, and STORY-2,
 * with SC-3. STORY-PUB and its scenario SC-PUB are the public view's, which
 * sees nothing else but SC-UNDER-TEAM, a scenario of STORY-2. SC-LOOSE names
 * no story.
 */
void place(db::io::connection& c, const std::string& environment,
           std::string_view step_three = "Close the widget.") {
    std::deque<std::string> sources;
    std::deque<compass::org::types::tables> tables;
    std::vector<db::types::corpus_document> documents;
    const auto add = [&](std::string text) {
        auto& s = sources.emplace_back(std::move(text));
        auto& t = tables.emplace_back();
        compass::ingest::org::parse(s, t);
        documents.push_back(db::ops::extract(compass::store::ops::blob_id_of(s), s,
                                             compass::org::types::view(t)));
    };
    add(page("SPRINT-1", "sprint", "",
             "* Status\n\n| Field | Value |\n|-------+-------|\n| State | STARTED |"));
    for (const auto* story : {"STORY-1", "STORY-2"})
        add(page(story, "story", "", "This page documents a story in [[id:SPRINT-1][Sprint 1]]."));
    add(page("STORY-PUB", "story", "user", "A story users see."));
    add(scenario("SC-1", "STORY-1", "", step_three));
    add(scenario("SC-2", "STORY-1"));
    add(scenario("SC-3", "STORY-2"));
    add(scenario("SC-PUB", "STORY-PUB", "user"));
    add(page("SC-LOOSE", "test_scenario", "", "* Steps\n\n** One\n\n- Do it."));
    add(scenario("SC-UNDER-TEAM", "STORY-2", "user"));
    std::vector<db::types::placement> placed;
    for (std::size_t i = 0; i < documents.size(); ++i)
        placed.push_back({"p" + std::to_string(10 + i) + ".org", documents[i].hash});
    db::types::environment e;
    e.name = environment;
    e.root = "/work/" + environment;
    db::io::write_environment(c, e, documents, placed);
}

/// A new database of the corpus. Skips the test when the machine has no
/// PostgreSQL server programs.
std::string fresh() {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto conninfo = cluster->create_database();
    db::io::connection c(conninfo);
    db::io::init(c, "english");
    place(c, "main");
    return conninfo;
}

/// Who calls: the view, subject and actor headers a gateway sends.
struct who final {
    std::string view = "team";
    std::string subject = "ana";
    std::optional<std::string> actor;
};

const who ana;

/// A file no document's metadata places in the public view.
const std::string hidden_file = "doc/agile/private/salaries.org";

const std::string png("\x89PNG\r\n\x1a\n\0\x01\xff", 11);

/// A screenshot's body; exactly one of run and note is meant to be set.
struct shot final {
    std::optional<std::int64_t> run;
    std::optional<std::int64_t> note;
    std::optional<std::int32_t> step_ord;
    std::string media_type = "image/png";
    std::string bytes = png;
    std::optional<std::string> caption;
};

/// A note's body.
struct note_body final {
    std::optional<std::string> scenario_id;
    std::optional<std::int32_t> step_ord;
    std::string kind = "defect";
    std::string text = "The widget squeaks.";
};

/**
 * @brief A router answering every route from a fresh database, as a service
 * that serves from the checkout of main, unless @p checkout is false.
 */
struct campaign final {
    explicit campaign(bool checkout = true)
        : conninfo(fresh())
        , c(conninfo)
        , pool(conninfo)
        , s(settings(), pool, checkout ? std::optional(sync_of_main()) : std::nullopt) {
        s.add_read_routes(router);
        s.add_write_routes(router);
    }

    /**
     * @brief The sync of main the checkout would run: it places main again,
     * with SC-1's last step reworded, on a connection of its own, fails to
     * read hidden_file, and counts itself in syncs.
     */
    app::environment_sync sync_of_main() {
        return {"main", [this] {
                    ++syncs;
                    db::io::connection own(conninfo);
                    place(own, "main", "Shut the widget.");
                    messages::sync_response out;
                    out.environment = "main";
                    out.placed = 10;
                    out.errors = {hidden_file + ": not valid UTF-8"};
                    out.synced_at = db::query::find_environment(own, "main").synced_at;
                    return out;
                }};
    }

    static types::settings settings() {
        types::settings out;
        out.views = ops::default_views();
        out.note_kinds = {"defect", "question"};
        return out;
    }

    static domain::http_request request(http_method method, const std::string& target,
                                        const std::string& body, const who& by) {
        domain::http_request req;
        req.method = method;
        req.target = target;
        req.body = body;
        req.body_bytes = body.size();
        req.headers["host"] = "localhost";
        if (!body.empty())
            req.headers["content-type"] = "application/json";
        if (!by.view.empty())
            req.headers["compass-view"] = by.view;
        if (!by.subject.empty())
            req.headers["compass-subject"] = by.subject;
        if (by.actor)
            req.headers["compass-actor"] = *by.actor;
        return req;
    }

    /// Answers @p req as the server does once admitted; safe on any thread.
    domain::http_response answer(domain::http_request req) const {
        const auto route = router.match(req.method, req.target, req.path_params);
        if (!route)
            return domain::http_response::api_error(http_status::not_found, "not_found", "");
        boost::asio::io_context io;
        auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
        io.run();
        return done.get();
    }

    domain::http_response call(http_method method, const std::string& target,
                               const std::string& body = "", const who& by = ana) {
        auto req = request(method, target, body, by);
        REQUIRE(router.match(req.method, req.target, req.path_params));
        REQUIRE_FALSE(s.admit(req));
        return answer(std::move(req));
    }

    /**
     * @brief The statuses of @p n calls of @p target made at once, each on
     * its own thread, while @p blocker holds the row they lock.
     */
    std::vector<int> at_once(std::size_t n, http_method method, const std::string& target,
                             const std::string& body, db::io::connection& blocker) {
        std::vector<int> statuses(n);
        std::vector<std::thread> threads;
        for (std::size_t i = 0; i < n; ++i)
            threads.emplace_back([&, i] {
                auto req = request(method, target, body, ana);
                static_cast<void>(s.admit(req));
                statuses[i] = static_cast<int>(answer(std::move(req)).status);
            });
        for (int tries = 0; tries < 600; ++tries) {
            if (std::stoul(scalar("SELECT count(*) FROM pg_stat_activity WHERE "
                                  "wait_event_type = 'Lock' AND datname = current_database()")) >= n)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        blocker.exec("COMMIT");
        for (auto& t : threads)
            t.join();
        std::ranges::sort(statuses);
        return statuses;
    }

    template <typename Response>
    Response ok(const domain::http_response& r) {
        INFO(r.body);
        REQUIRE(r.status == http_status::ok);
        return compass::db::codec::wire_traits<Response>::read_json(r.body);
    }

    messages::start_run_response start(const std::string& id, const who& by = ana,
                                       const std::string& environment = "main") {
        return ok<messages::start_run_response>(start_call(id, by, environment));
    }

    domain::http_response start_call(const std::string& id, const who& by = ana,
                                     const std::string& environment = "main") {
        auto b = json_document::make_object();
        b.root().set("scenario_id", id);
        return call(http_method::post, "/v1/" + environment + "/runs", b.write(), by);
    }

    domain::http_response step(std::int64_t run, std::int32_t ord, std::string_view outcome,
                               const who& by = ana, std::optional<std::string> notes = {}) {
        auto b = json_document::make_object();
        b.root().set("outcome", outcome);
        if (notes)
            b.root().set("notes", *notes);
        return call(http_method::put,
                    "/v1/main/runs/" + std::to_string(run) + "/steps/" + std::to_string(ord),
                    b.write(), by);
    }

    domain::http_response finish(std::int64_t run, const who& by = ana) {
        return call(http_method::post, "/v1/main/runs/" + std::to_string(run) + "/finish", "",
                    by);
    }

    domain::http_response attach(const shot& a, const who& by = ana,
                                 const std::string& environment = "main") {
        auto b = json_document::make_object();
        auto root = b.root();
        if (a.run)
            root.set("run", *a.run);
        if (a.note)
            root.set("note", *a.note);
        if (a.step_ord)
            root.set("step_ord", std::int64_t{*a.step_ord});
        root.set("media_type", a.media_type);
        root.set("bytes", compass::db::codec::text_form<compass::db::codec::base64_bytes>::to_text(
                              {a.bytes}));
        if (a.caption)
            root.set("caption", *a.caption);
        return call(http_method::post, "/v1/" + environment + "/attachments", b.write(), by);
    }

    domain::http_response note(std::int64_t campaign_id, const note_body& n = {},
                               const who& by = ana, const std::string& environment = "main") {
        auto b = json_document::make_object();
        auto root = b.root();
        if (n.scenario_id)
            root.set("scenario_id", *n.scenario_id);
        if (n.step_ord)
            root.set("step_ord", std::int64_t{*n.step_ord});
        root.set("kind", n.kind);
        root.set("text", n.text);
        return call(http_method::post,
                    "/v1/" + environment + "/campaigns/" + std::to_string(campaign_id) + "/notes",
                    b.write(), by);
    }

    domain::http_response address(std::int64_t note_id, std::optional<std::string> reply = {},
                                  const who& by = ana, const std::string& environment = "main") {
        auto b = json_document::make_object();
        if (reply)
            b.root().set("reply", *reply);
        return call(http_method::patch,
                    "/v1/" + environment + "/notes/" + std::to_string(note_id), b.write(), by);
    }

    std::string scalar(const std::string& sql) {
        return std::string(c.exec(sql).value(0, 0));
    }

    db::types::scenario_state state(std::string_view id) {
        db::types::sprint_request r;
        r.environment = "main";
        for (const auto& story :
             db::query::what_needs_testing(c, db::types::view_filter{"true"}, r).stories)
            for (const auto& sc : story.scenarios)
                if (sc.org_id == id)
                    return sc.state;
        FAIL("no scenario " << id);
        return db::types::scenario_state::untested;
    }

    std::string conninfo;
    db::io::connection c;
    app::connection_pool pool;
    app::service s;
    net::router router;
    int syncs = 0;
};

/// The status and code of a refused write.
std::string refusal_of(const domain::http_response& r) {
    const auto parsed = json_document::parse(r.body);
    REQUIRE(parsed);
    return std::to_string(static_cast<int>(r.status)) + " " +
        parsed->root().member("code").text_or("(no code)");
}

const std::string actions = "SELECT string_agg(concat_ws(' ', operation, subject, "
                            "coalesce(actor, '-'), run, note, step_ord, "
                            "left(encode(attachment, 'hex'), 8), environment), ' | ' "
                            "ORDER BY id) "
                            "FROM activity.action";

}

TEST_CASE("a campaign written through the routes records each write's subject, actor "
          "and what it touched in activity.action", "[serve][writes]") {
    campaign w;
    const who agent{"team", "ana", "mcp:claude-code"};
    const auto run = w.start("SC-1", agent);
    REQUIRE(run.steps.size() == 3);
    CHECK(run.steps[0].title == "Log in");
    CHECK(run.steps[2].body == "- Close the widget.");
    CHECK(w.step(run.run, 0, "pass", agent).status == http_status::no_content);
    CHECK(w.step(run.run, 1, "fail", ana, "The lid sticks.").status == http_status::no_content);
    CHECK(w.step(run.run, 2, "pass").status == http_status::no_content);
    const auto shot = w.ok<messages::attach_response>(w.attach({.run = run.run, .step_ord = 1}));
    CHECK(shot.attachment ==
          compass::store::ops::to_hex(compass::store::ops::blob_id_of(png)));
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign, {}, agent));
    CHECK(w.address(note.note, "Oiled.", {"team", "ben", std::nullopt}).status ==
          http_status::no_content);
    const auto done = w.ok<messages::finish_run_response>(w.finish(run.run));
    CHECK(done.outcome == messages::run_outcome::failed);
    CHECK_FALSE(done.finished_at.empty());

    const auto r = std::to_string(run.run);
    const auto n = std::to_string(note.note);
    CHECK(w.scalar(actions) ==
          "start_run ana mcp:claude-code " + r +
              " | record_step_result ana mcp:claude-code " + r + " 0"
              " | record_step_result ana - " + r + " 1"
              " | record_step_result ana - " + r + " 2"
              " | attach_screenshot ana - " + r + " 1 " + shot.attachment.substr(0, 8) +
              " | add_note ana mcp:claude-code " + n +
              " | address_note ben - " + n +
              " | finish_run ana - " + r);
    CHECK(w.scalar("SELECT tester FROM activity.run") == "ana");
    CHECK(w.scalar("SELECT author || ' ' || addressed_by || ' ' || reply FROM activity.note") ==
          "ana ben Oiled.");
    CHECK(w.scalar("SELECT outcome || ': ' || notes FROM activity.step_result "
                   "WHERE step_ord = 1") == "fail: The lid sticks.");
}

TEST_CASE("a write without a subject is refused before it writes anything",
          "[serve][writes]") {
    campaign w;
    const who nobody{"team", "", std::nullopt};
    CHECK(refusal_of(w.start_call("SC-1", nobody)) == "401 no_subject");
    CHECK(refusal_of(w.start_call("SC-1", {"team", " \t", std::nullopt})) == "401 no_subject");
    const auto run = w.start("SC-1");
    CHECK(refusal_of(w.step(run.run, 0, "pass", nobody)) == "401 no_subject");
    CHECK(refusal_of(w.attach({.run = run.run}, nobody)) == "401 no_subject");
    CHECK(refusal_of(w.note(run.campaign, {}, nobody)) == "401 no_subject");
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign));
    CHECK(refusal_of(w.address(note.note, {}, nobody)) == "401 no_subject");
    CHECK(refusal_of(w.finish(run.run, nobody)) == "401 no_subject");
    CHECK(w.scalar("SELECT count(*) FROM activity.run") == "1");
    CHECK(w.scalar("SELECT count(*) FROM activity.step_result") == "0");
    CHECK(w.scalar("SELECT count(*) FROM activity.attachment") == "0");
    CHECK(w.scalar("SELECT state FROM activity.note") == "open");
    CHECK(w.scalar("SELECT count(*) FROM activity.action") == "2");
}

TEST_CASE("start_run opens the story's campaign once and starts only a placed scenario "
          "with a story", "[serve][writes]") {
    campaign w;
    const auto first = w.start("SC-1");
    CHECK(first.definition == w.scalar("SELECT encode(definition, 'hex') FROM test.scenario "
                                       "WHERE org_id = 'SC-1'"));
    CHECK(w.scalar("SELECT sprint_id || ' ' || story_id FROM activity.campaign") ==
          "SPRINT-1 STORY-1");
    CHECK(w.start("SC-2").campaign == first.campaign);
    CHECK(w.start("SC-1", {"team", "ben", std::nullopt}).campaign == first.campaign);
    CHECK(w.start("SC-3").campaign != first.campaign);
    CHECK(refusal_of(w.start_call("SC-9")) == "404 not_found");
    CHECK(refusal_of(w.start_call("SC-LOOSE")) == "400 invalid");
    CHECK(refusal_of(w.start_call("SC-1", ana, "nowhere")) == "404 unknown_environment");
    CHECK(w.scalar("SELECT count(*) FROM activity.campaign") == "2");
    CHECK(w.scalar("SELECT count(*) FROM activity.action") == "4");
}

TEST_CASE("a step result names a step of the run's definition, on an unfinished run",
          "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    CHECK(refusal_of(w.step(run.run, 3, "pass")) == "400 invalid");
    CHECK(refusal_of(w.step(run.run, -1, "pass")) == "400 invalid");
    CHECK(refusal_of(w.step(run.run, 0, "maybe")) == "400 invalid");
    CHECK(refusal_of(w.step(run.run + 100, 0, "pass")) == "404 not_found");
    w.step(run.run, 0, "fail");
    CHECK(w.step(run.run, 0, "pass").status == http_status::no_content);
    CHECK(w.scalar("SELECT outcome FROM activity.step_result") == "pass");
    w.step(run.run, 1, "pass");
    w.step(run.run, 2, "pass");
    w.ok<messages::finish_run_response>(w.finish(run.run));
    CHECK(refusal_of(w.step(run.run, 0, "pass")) == "409 conflict");
}

TEST_CASE("a run finishes once, and only when its outcome is known", "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    w.step(run.run, 0, "pass");
    w.step(run.run, 2, "skipped");
    CHECK(refusal_of(w.finish(run.run)) == "400 invalid");
    CHECK(w.scalar("SELECT count(*) FROM activity.run WHERE outcome IS NOT NULL") == "0");
    w.step(run.run, 1, "pass");
    CHECK(w.ok<messages::finish_run_response>(w.finish(run.run)).outcome ==
          messages::run_outcome::passed);
    CHECK(refusal_of(w.finish(run.run)) == "409 conflict");
    CHECK(refusal_of(w.attach({.run = run.run, .step_ord = 0})) == "409 conflict");
    CHECK(w.scalar("SELECT count(*) FROM activity.attached") == "0");
    CHECK(refusal_of(w.finish(run.run + 100)) == "404 not_found");
    CHECK(w.scalar("SELECT count(*) FROM activity.action WHERE operation = 'finish_run'") ==
          "1");
}

TEST_CASE("each recorded run moves its scenario's state, and a run follows the "
          "definition it started with", "[serve][writes]") {
    using db::types::scenario_state;
    campaign w;
    CHECK(w.state("SC-1") == scenario_state::untested);
    const auto a = w.start("SC-1");
    for (std::int32_t i = 0; i < 3; ++i)
        w.step(a.run, i, "pass");
    w.ok<messages::finish_run_response>(w.finish(a.run));
    CHECK(w.state("SC-1") == scenario_state::passed);

    const auto b = w.start("SC-1");
    w.step(b.run, 0, "blocked");
    CHECK(w.ok<messages::finish_run_response>(w.finish(b.run)).outcome ==
          messages::run_outcome::blocked);
    CHECK(w.state("SC-1") == scenario_state::failed);

    const auto old = w.start("SC-1");
    place(w.c, "main", "Close the widget and lock it.");
    const auto next = w.start("SC-1");
    CHECK(next.definition != old.definition);
    CHECK(next.steps[2].body == "- Close the widget and lock it.");
    for (std::int32_t i = 0; i < 3; ++i)
        w.step(old.run, i, "pass");
    w.ok<messages::finish_run_response>(w.finish(old.run));
    CHECK(w.state("SC-1") == scenario_state::changed);
}

TEST_CASE("a screenshot arrives as base64, is stored once by its content hash and "
          "is an image on one run or note", "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    const auto first = w.ok<messages::attach_response>(
        w.attach({.run = run.run, .step_ord = 1, .caption = "The lid"}));
    CHECK(w.scalar("SELECT encode(bytes, 'hex') FROM activity.attachment") ==
          "89504e470d0a1a0a0001ff");
    const auto again = w.ok<messages::attach_response>(
        w.attach({.run = run.run, .step_ord = 1, .caption = "The lid, again"}));
    CHECK(again.attached == first.attached);
    CHECK(w.scalar("SELECT caption FROM activity.attached") == "The lid, again");
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign));
    const auto noted = w.ok<messages::attach_response>(w.attach({.note = note.note}));
    CHECK(noted.attachment == first.attachment);
    CHECK(w.scalar("SELECT count(*) FROM activity.attachment") == "1");
    CHECK(w.scalar("SELECT count(*) FROM activity.attached") == "2");

    CHECK(refusal_of(w.attach({.run = run.run, .note = note.note})) == "400 invalid");
    CHECK(refusal_of(w.attach({})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run, .media_type = "text/html"})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run, .bytes = ""})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run, .step_ord = 7})) == "400 invalid");
    CHECK(refusal_of(w.attach({.note = note.note, .step_ord = 0})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run + 100})) == "404 not_found");
    CHECK(refusal_of(w.attach({.note = note.note + 100})) == "404 not_found");
    auto garbled = json_document::make_object();
    garbled.root().set("run", run.run);
    garbled.root().set("media_type", "image/png");
    garbled.root().set("bytes", "not base64!");
    CHECK(refusal_of(w.call(http_method::post, "/v1/main/attachments", garbled.write())) ==
          "400 invalid");
    CHECK(w.scalar("SELECT count(*) FROM activity.attached") == "2");

    const auto path = std::string("/v1/main/attachments");
    std::unordered_map<std::string, std::string> params;
    const auto route = w.router.match(http_method::post, path, params);
    REQUIRE(route);
    CHECK(route->max_body_size == 16777216);
}

TEST_CASE("a note has one of the project's kinds and names its campaign's scenarios and "
          "their steps", "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    const auto id = w.ok<messages::add_note_response>(
        w.note(run.campaign, {.scenario_id = "SC-2", .step_ord = 2, .kind = "question"}));
    CHECK(w.scalar("SELECT concat_ws(' ', scenario_id, step_ord, kind, author, state) "
                   "FROM activity.note WHERE id = " + std::to_string(id.note)) ==
          "SC-2 2 question ana open");

    const auto rant = w.note(run.campaign, {.kind = "rant"});
    CHECK(refusal_of(rant) == "400 invalid");
    CHECK_THAT(rant.body, ContainsSubstring("defect, question"));
    CHECK(refusal_of(w.note(run.campaign, {.text = "  "})) == "400 invalid");
    CHECK(refusal_of(w.note(run.campaign, {.scenario_id = "SC-3"})) == "400 invalid");
    CHECK(refusal_of(w.note(run.campaign, {.step_ord = 0})) == "400 invalid");
    CHECK(refusal_of(w.note(run.campaign, {.scenario_id = "SC-1", .step_ord = 3})) ==
          "400 invalid");
    CHECK(refusal_of(w.note(run.campaign + 100)) == "404 not_found");
    CHECK(w.scalar("SELECT count(*) FROM activity.note") == "1");
}

TEST_CASE("a note is addressed once", "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign));
    CHECK(w.address(note.note).status == http_status::no_content);
    CHECK(w.scalar("SELECT concat_ws(' ', state, reply IS NULL, addressed_by, "
                   "addressed_at IS NOT NULL) FROM activity.note") == "addressed t ana t");
    CHECK(refusal_of(w.address(note.note)) == "409 conflict");
    CHECK(refusal_of(w.address(note.note + 100)) == "404 not_found");
    CHECK(w.scalar("SELECT count(*) FROM activity.action WHERE operation = 'address_note'") ==
          "1");
}

TEST_CASE("a write sees only its environment's rows inside the caller's view",
          "[serve][writes]") {
    campaign w;
    place(w.c, "release");
    const who reader{"public", "ana", std::nullopt};
    const auto pub = w.start("SC-PUB", reader);
    const auto team = w.start("SC-1");
    const auto elsewhere = w.start("SC-1", ana, "release");

    CHECK(refusal_of(w.start_call("SC-1", reader)) == "404 not_found");
    CHECK(refusal_of(w.step(team.run, 0, "pass", reader)) == "404 not_found");
    CHECK(w.step(pub.run, 0, "pass", reader).status == http_status::no_content);
    CHECK(refusal_of(w.step(elsewhere.run, 0, "pass")) == "404 not_found");
    CHECK(refusal_of(w.finish(elsewhere.run)) == "404 not_found");
    CHECK(refusal_of(w.attach({.run = team.run}, reader)) == "404 not_found");
    CHECK(refusal_of(w.note(team.campaign, {}, reader)) == "404 not_found");
    CHECK(refusal_of(w.note(elsewhere.campaign)) == "404 not_found");
    const auto team_note = w.ok<messages::add_note_response>(w.note(team.campaign));
    CHECK(refusal_of(w.address(team_note.note, {}, reader)) == "404 not_found");
    const auto far_note =
        w.ok<messages::add_note_response>(w.note(elsewhere.campaign, {}, ana, "release"));
    CHECK(refusal_of(w.address(far_note.note)) == "404 not_found");
    CHECK(refusal_of(w.attach({.note = far_note.note})) == "404 not_found");
    CHECK(w.address(far_note.note, {}, ana, "release").status == http_status::no_content);
    CHECK(w.scalar("SELECT count(*) FROM activity.step_result") == "1");
    CHECK(w.scalar("SELECT count(*) FROM activity.attached") == "0");
    CHECK(w.scalar("SELECT string_agg(state, ' ' ORDER BY id) FROM activity.note") ==
          "open addressed");
}

TEST_CASE("start_run refuses a scenario whose story the caller's view does not see",
          "[serve][writes]") {
    campaign w;
    const who reader{"public", "ana", std::nullopt};
    CHECK(refusal_of(w.start_call("SC-UNDER-TEAM", reader)) == "404 not_found");
    CHECK(w.scalar("SELECT count(*) FROM activity.campaign") == "0");
    CHECK(w.start("SC-UNDER-TEAM").campaign > 0);
}

TEST_CASE("concurrent writes to one run or one note land once", "[serve][writes]") {
    constexpr std::size_t n = 4;
    campaign w;
    const auto run = w.start("SC-1");
    for (std::int32_t i = 0; i < 3; ++i)
        w.step(run.run, i, "pass");
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign));

    db::io::connection blocker(w.conninfo);
    blocker.exec("BEGIN");
    blocker.exec("SELECT 1 FROM activity.run WHERE id = $1::bigint FOR UPDATE",
                 {std::to_string(run.run)});
    CHECK(w.at_once(n, http_method::post, "/v1/main/runs/" + std::to_string(run.run) + "/finish",
                    "", blocker) == std::vector<int>{200, 409, 409, 409});
    CHECK(w.scalar("SELECT count(*) FROM activity.action WHERE operation = 'finish_run'") ==
          "1");

    blocker.exec("BEGIN");
    blocker.exec("SELECT 1 FROM activity.note WHERE id = $1::bigint FOR UPDATE",
                 {std::to_string(note.note)});
    CHECK(w.at_once(n, http_method::patch, "/v1/main/notes/" + std::to_string(note.note),
                    "{\"reply\":\"done\"}", blocker) == std::vector<int>{204, 409, 409, 409});
    CHECK(w.scalar("SELECT count(*) FROM activity.action WHERE operation = 'address_note'") ==
          "1");
}

TEST_CASE("a write whose action row cannot be recorded leaves nothing behind",
          "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    for (std::int32_t i = 0; i < 3; ++i)
        w.step(run.run, i, "pass");
    w.c.run_script(R"sql(
CREATE FUNCTION pg_temp.refuse() RETURNS trigger LANGUAGE plpgsql AS
    $$BEGIN RAISE EXCEPTION 'activity.action refuses the row'; END$$;
CREATE TRIGGER refuse BEFORE INSERT ON activity.action
    FOR EACH ROW EXECUTE FUNCTION pg_temp.refuse();
)sql");
    CHECK(w.start_call("SC-2").status == http_status::internal_server_error);
    CHECK(w.note(run.campaign).status == http_status::internal_server_error);
    CHECK(w.finish(run.run).status == http_status::internal_server_error);
    CHECK(w.scalar("SELECT count(*) FROM activity.run") == "1");
    CHECK(w.scalar("SELECT count(*) FROM activity.note") == "0");
    CHECK(w.scalar("SELECT count(*) FROM activity.run WHERE finished_at IS NOT NULL") == "0");
}

TEST_CASE("a screenshot's bytes are the image format its media type names",
          "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    const std::string page = "<html><script>alert(1)</script></html>";
    CHECK(refusal_of(w.attach({.run = run.run, .bytes = page})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run, .media_type = "image/jpeg"})) == "400 invalid");
    CHECK(refusal_of(w.attach({.run = run.run, .media_type = "image/webp",
                               .bytes = std::string("RIFF\0\0\0\0WEBX", 12)})) ==
          "400 invalid");
    const std::string jpeg("\xff\xd8\xff\xe0", 4);
    const std::string gif("GIF89a\x01\x00", 8);
    const std::string webp("RIFF\x04\0\0\0WEBPVP8 ", 16);
    CHECK(w.attach({.run = run.run, .media_type = "image/jpeg", .bytes = jpeg}).status ==
          http_status::ok);
    CHECK(w.attach({.run = run.run, .media_type = "image/gif", .bytes = gif}).status ==
          http_status::ok);
    CHECK(w.attach({.run = run.run, .media_type = "image/webp", .bytes = webp}).status ==
          http_status::ok);
    CHECK(w.scalar("SELECT count(*) FROM activity.attachment") == "3");
}

TEST_CASE("the router's start-up gates accept every write route", "[serve][writes]") {
    campaign w;
    CHECK(w.router.uncatalogued().empty());
    const auto catalogue = app::catalogue_json(w.router);
    for (const auto* tool : {"start_run", "record_step_result", "clear_step_result",
                             "finish_run", "attach_screenshot", "add_note", "address_note",
                             "sync_environment", "create_agent_session",
                             "delete_agent_session"})
        CHECK_THAT(catalogue, ContainsSubstring(std::string("\"tool\":\"") + tool + "\""));
    CHECK(w.router.routes().size() == 31);
}

TEST_CASE("a sync of the served environment syncs it, so the next read sees it, and "
          "records who asked", "[serve][writes][sync]") {
    campaign w;
    const who agent{"team", "ana", "mcp:claude-code"};

    const auto synced = w.ok<messages::sync_response>(
        w.call(http_method::post, "/v1/main/sync", "", agent));

    CHECK(w.syncs == 1);
    CHECK(synced.environment == "main");
    CHECK(synced.placed == 10);
    CHECK_FALSE(synced.synced_at.empty());
    CHECK(w.scalar(actions) == "sync_environment ana mcp:claude-code main");
    CHECK(w.start("SC-1").steps[2].body == "- Shut the widget.");
}

TEST_CASE("a sync names the files it could not read only to a view that sees every "
          "document, and tells any other view how many", "[serve][writes][sync]") {
    campaign w;

    const auto narrow = w.call(http_method::post, "/v1/main/sync", "", {"public", "ana", {}});
    CHECK_THAT(narrow.body, !ContainsSubstring(hidden_file));
    const auto counted = w.ok<messages::sync_response>(narrow);
    CHECK(counted.unreadable == 1);
    CHECK(counted.errors.empty());

    const auto all = w.ok<messages::sync_response>(w.call(http_method::post, "/v1/main/sync"));
    CHECK(all.unreadable == 1);
    CHECK(all.errors == std::vector<std::string>{hidden_file + ": not valid UTF-8"});
}

TEST_CASE("a sync of another environment, of none from a service with no checkout, or "
          "with no subject is refused before it syncs", "[serve][writes][sync]") {
    campaign w;
    const auto other = w.call(http_method::post, "/v1/feature_x/sync");
    CHECK(refusal_of(other) == "409 conflict");
    CHECK_THAT(other.body, ContainsSubstring("syncs only main, the environment of the "
                                             "checkout it serves from"));
    CHECK(refusal_of(w.call(http_method::post, "/v1/main/sync", "",
                            {"team", "", std::nullopt})) == "401 no_subject");
    CHECK(w.syncs == 0);
    CHECK(w.scalar("SELECT count(*) FROM activity.action") == "0");

    campaign unserved(false);
    const auto none = unserved.call(http_method::post, "/v1/main/sync");
    CHECK(refusal_of(none) == "409 conflict");
    CHECK_THAT(none.body, ContainsSubstring("serves from no checkout"));
    CHECK(unserved.scalar("SELECT count(*) FROM activity.action") == "0");
}

TEST_CASE("sync_environment is the nineteenth MCP tool, and a call of it syncs and "
          "records the session's agent", "[serve][writes][sync][mcp]") {
    campaign w;
    w.s.add_mcp_routes(w.router);
    const who local{"team", "ana", std::nullopt};
    const auto post = [&](const std::string& body, const std::string& session) {
        auto req = campaign::request(http_method::post, "/mcp", body, local);
        if (!session.empty())
            req.headers["mcp-session-id"] = session;
        REQUIRE_FALSE(w.s.admit(req));
        return w.answer(std::move(req));
    };
    const auto opened = post(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{)"
                             R"("protocolVersion":"2025-11-25","capabilities":{},)"
                             R"("clientInfo":{"name":"probe","version":"1"}}})",
                             "");
    REQUIRE(opened.status == http_status::ok);
    const auto session = opened.headers.at("Mcp-Session-Id");

    const auto listed =
        json_document::parse(post(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})", session).body);
    REQUIRE(listed);
    const auto tools = listed->root().member("result").member("tools").elements();
    CHECK(tools.size() == 31);
    const auto sync = std::ranges::find_if(tools, [](const auto& t) {
        return t.member("name").text_or() == "sync_environment";
    });
    REQUIRE(sync != tools.end());
    CHECK(sync->member("annotations").member("readOnlyHint").flag() == false);
    CHECK(sync->member("annotations").member("idempotentHint").flag() == true);

    const auto call = [&](std::string_view environment) {
        auto r = json_document::parse(
            post(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{)"
                 R"("name":"sync_environment","arguments":{"environment":")" +
                     std::string(environment) + R"("}}})",
                 session).body);
        REQUIRE(r);
        return std::move(*r);
    };
    const auto refused = call("feature_x");
    CHECK(refused.root().member("result").member("isError").flag() == true);
    CHECK(refused.root().member("result").member("structuredContent").member("code").text_or() ==
          "conflict");
    CHECK(w.syncs == 0);

    const auto synced = call("main");
    const auto result = synced.root().member("result");
    CHECK(result.member("isError").flag() == false);
    CHECK(result.member("structuredContent").member("environment").text_or() == "main");
    CHECK(w.syncs == 1);
    CHECK(w.scalar(actions) == "sync_environment ana mcp:probe main");
}

TEST_CASE("a step's outcome is cleared on an unfinished run, recorded only when there was "
          "one, and refused once the run has finished", "[serve][writes]") {
    campaign w;
    const auto run = w.start("SC-1");
    const auto clear = [&](std::int32_t ord, const who& by = ana) {
        return w.call(http_method::delete_,
                      "/v1/main/runs/" + std::to_string(run.run) + "/steps/" + std::to_string(ord),
                      "", by);
    };
    const auto read = [&] {
        return w.ok<messages::get_run_response>(
            w.call(http_method::get, "/v1/main/runs/" + std::to_string(run.run)));
    };
    REQUIRE(w.step(run.run, 0, "fail", ana, "The lid sticks.").status == http_status::no_content);

    CHECK(refusal_of(clear(0, {"team", "", std::nullopt})) == "401 no_subject");
    CHECK(refusal_of(clear(0, {"public", "ana", std::nullopt})) == "404 not_found");
    CHECK(refusal_of(clear(7)) == "400 invalid");
    CHECK(read().steps[0].outcome.has_value());

    CHECK(clear(0).status == http_status::no_content);
    const auto cleared = read();
    CHECK_FALSE(cleared.steps[0].outcome.has_value());
    CHECK_FALSE(cleared.steps[0].notes.has_value());
    CHECK(clear(0).status == http_status::no_content);
    const auto r = std::to_string(run.run);
    CHECK(w.scalar(actions) == "start_run ana - " + r + " | record_step_result ana - " + r +
                                   " 0 | clear_step_result ana - " + r + " 0");

    for (std::int32_t ord = 0; ord < 3; ++ord)
        REQUIRE(w.step(run.run, ord, "pass").status == http_status::no_content);
    REQUIRE(w.finish(run.run).status == http_status::ok);
    CHECK(refusal_of(clear(0)) == "409 conflict");
    CHECK(read().steps[0].outcome == messages::step_outcome::pass);
}

TEST_CASE("a run lists its screenshots with the address that reads each back, inside the "
          "view", "[serve][writes][reads]") {
    campaign w;
    const auto run = w.start("SC-1");
    const std::string gif("GIF89a\x01\0\x01\0", 10);
    const auto at_step = w.ok<messages::attach_response>(
        w.attach({.run = run.run, .step_ord = 1, .caption = "The lid"}));
    const auto whole = w.ok<messages::attach_response>(
        w.attach({.run = run.run, .media_type = "image/gif", .bytes = gif}));
    const auto note = w.ok<messages::add_note_response>(w.note(run.campaign));
    const auto on_note = w.ok<messages::attach_response>(w.attach({.note = note.note}));

    const auto got = w.ok<messages::get_run_response>(
        w.call(http_method::get, "/v1/main/runs/" + std::to_string(run.run)));
    REQUIRE(got.attachments.size() == 2);
    const auto& first = got.attachments[0];
    CHECK(first.attached == at_step.attached);
    CHECK(first.step_ord == 1);
    CHECK(first.caption == "The lid");
    CHECK(first.media_type == "image/png");
    CHECK(first.attachment == at_step.attachment);
    CHECK(first.address == "/v1/main/attachments/" + std::to_string(at_step.attached));
    CHECK_FALSE(got.attachments[1].step_ord.has_value());
    CHECK(got.attachments[1].attached == whole.attached);

    const auto bytes = [&](std::int64_t attached, const who& by = ana) {
        return w.call(http_method::get, "/v1/main/attachments/" + std::to_string(attached), "",
                      by);
    };
    const auto png_back = w.ok<messages::get_attachment_response>(bytes(at_step.attached));
    CHECK(png_back.media_type == "image/png");
    CHECK(png_back.bytes.bytes == png);
    CHECK(png_back.caption == "The lid");
    CHECK(w.ok<messages::get_attachment_response>(bytes(whole.attached)).bytes.bytes == gif);
    CHECK(w.ok<messages::get_attachment_response>(bytes(on_note.attached)).bytes.bytes == png);

    const who reader{"public", "ana", std::nullopt};
    CHECK(refusal_of(bytes(at_step.attached, reader)) == "404 not_found");
    CHECK(refusal_of(bytes(on_note.attached, reader)) == "404 not_found");
    CHECK(refusal_of(bytes(on_note.attached + 100)) == "404 not_found");
    CHECK(refusal_of(w.call(http_method::get, "/v1/elsewhere/attachments/" +
                                                  std::to_string(at_step.attached))) ==
          "404 unknown_environment");
}

TEST_CASE("a note's screenshot is read only by a view that sees the note's campaign story and "
          "its scenario", "[serve][writes][reads]") {
    campaign w;
    const auto run = w.start("SC-UNDER-TEAM");
    const auto note = w.ok<messages::add_note_response>(
        w.note(run.campaign, {.scenario_id = "SC-UNDER-TEAM"}));
    const auto shot = w.ok<messages::attach_response>(w.attach({.note = note.note}));
    const auto bytes = [&](const who& by) {
        return w.call(http_method::get, "/v1/main/attachments/" + std::to_string(shot.attached),
                      "", by);
    };
    CHECK(w.ok<messages::get_attachment_response>(bytes(ana)).bytes.bytes == png);
    const who reader{"public", "ana", std::nullopt};
    CHECK(refusal_of(w.address(note.note, {}, reader)) == "404 not_found");
    CHECK(refusal_of(bytes(reader)) == "404 not_found");
}

TEST_CASE("a scenario answers its story, steps and every run, the newest first, with its "
          "state from the latest finished", "[serve][writes][reads]") {
    campaign w;
    const auto read = [&](const std::string& id, const who& by = ana) {
        return w.call(http_method::get, "/v1/main/scenarios/" + id, "", by);
    };
    const auto fresh_scenario = w.ok<messages::get_scenario_response>(read("SC-1"));
    CHECK(fresh_scenario.title == "SC-1");
    CHECK(fresh_scenario.story_id == "STORY-1");
    CHECK(fresh_scenario.story_title == "STORY-1");
    CHECK(fresh_scenario.steps == 3);
    CHECK(fresh_scenario.state == messages::scenario_state::untested);
    CHECK_FALSE(fresh_scenario.campaign.has_value());
    CHECK(fresh_scenario.runs.empty());

    const auto passed = w.start("SC-1");
    for (std::int32_t ord = 0; ord < 3; ++ord)
        REQUIRE(w.step(passed.run, ord, "pass").status == http_status::no_content);
    REQUIRE(w.finish(passed.run).status == http_status::ok);
    REQUIRE(w.note(passed.campaign, {.scenario_id = "SC-1"}).status == http_status::ok);
    REQUIRE(w.note(passed.campaign, {.scenario_id = "SC-2"}).status == http_status::ok);
    const auto open = w.start("SC-1", {"team", "ben", std::nullopt});

    const auto two = w.ok<messages::get_scenario_response>(read("SC-1"));
    CHECK(two.state == messages::scenario_state::passed);
    CHECK(two.campaign == passed.campaign);
    CHECK(two.open_notes == 1);
    REQUIRE(two.runs.size() == 2);
    CHECK(two.runs[0].id == open.run);
    CHECK(two.runs[0].tester == "ben");
    CHECK_FALSE(two.runs[0].finished.has_value());
    CHECK(two.runs[1].id == passed.run);
    REQUIRE(two.runs[1].finished.has_value());
    CHECK(two.runs[1].finished->outcome == messages::run_outcome::passed);
    CHECK(two.runs[1].current_definition);

    REQUIRE(w.call(http_method::post, "/v1/main/sync").status == http_status::ok);
    const auto changed = w.ok<messages::get_scenario_response>(read("SC-1"));
    CHECK(changed.state == messages::scenario_state::changed);
    CHECK_FALSE(changed.runs[1].current_definition);

    const auto later = w.start("SC-1");
    const auto earlier = w.start("SC-1");
    for (std::int32_t ord = 0; ord < 3; ++ord) {
        REQUIRE(w.step(later.run, ord, "pass").status == http_status::no_content);
        REQUIRE(w.step(earlier.run, ord, "fail").status == http_status::no_content);
    }
    REQUIRE(w.finish(later.run).status == http_status::ok);
    REQUIRE(w.finish(earlier.run).status == http_status::ok);
    w.c.exec("UPDATE activity.run SET finished_at = date_trunc('second', now()) + "
             "interval '1 hour' + CASE WHEN id = $1::bigint THEN interval '0.7 second' "
             "ELSE interval '0.2 second' END "
             "WHERE id IN ($1::bigint, $2::bigint)",
             {std::to_string(later.run), std::to_string(earlier.run)});
    CHECK(w.ok<messages::get_scenario_response>(read("SC-1")).state ==
          messages::scenario_state::passed);
    CHECK(w.state("SC-1") == db::types::scenario_state::passed);

    const who reader{"public", "ana", std::nullopt};
    CHECK(refusal_of(read("SC-1", reader)) == "404 not_found");
    CHECK(w.ok<messages::get_scenario_response>(read("SC-PUB", reader)).story_title ==
          "STORY-PUB");
    CHECK(refusal_of(read("SC-NONE")) == "404 not_found");
}
