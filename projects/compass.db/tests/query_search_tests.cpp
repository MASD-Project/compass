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
#include "compass.db/query/search.hpp"

#include <algorithm>
#include <deque>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/ops/extract.hpp"
#include "compass.db/query/testing.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.store/ops/blob_hash.hpp"
#include "database.hpp"

namespace {

using namespace compass::db;

/**
 * @brief Documents parsed and extracted as the sync does, kept alive with
 * the sources and tables their rows point into.
 */
class documents final {
public:
    types::corpus_document add(std::string source) {
        auto& text = sources_.emplace_back(std::move(source));
        auto& t = tables_.emplace_back();
        compass::ingest::org::parse(text, t);
        return ops::extract(compass::store::ops::blob_id_of(text), text,
            compass::org::types::view(t));
    }

private:
    std::deque<std::string> sources_;
    std::deque<compass::org::types::tables> tables_;
};

types::environment worktree(std::string name) {
    types::environment e;
    e.name = std::move(name);
    e.root = "/work/" + e.name;
    return e;
}

io::connection fresh() {
    io::connection c(tests::fresh_database());
    io::init(c, "english");
    return c;
}

void place(io::connection& c, const std::string& environment,
    const std::vector<types::corpus_document>& batch) {
    std::vector<types::placement> placed;
    for (std::size_t i = 0; i < batch.size(); ++i)
        placed.push_back({"doc" + std::to_string(i) + ".org", batch[i].hash});
    io::write_environment(c, worktree(environment), batch, placed);
}

/**
 * @brief Places each document at the path paired with it.
 */
void place_at(io::connection& c, const std::string& environment,
    const std::vector<std::pair<std::string, types::corpus_document>>& batch) {
    std::vector<types::corpus_document> documents;
    std::vector<types::placement> placed;
    for (const auto& [path, d] : batch) {
        documents.push_back(d);
        placed.push_back({path, d.hash});
    }
    io::write_environment(c, worktree(environment), documents, placed);
}

/**
 * @brief Twenty words with no term any test searches for, so a section that
 * holds them has the substance the ranking asks of a section.
 */
constexpr std::string_view filler = "one two three four five six seven "
    "eight nine ten eleven twelve thirteen fourteen fifteen sixteen "
    "seventeen eighteen nineteen twenty";

const types::view_filter everything{"true"};

types::search_request request(std::string q, std::string environment = "main") {
    types::search_request r;
    r.environment = std::move(environment);
    r.q = std::move(q);
    return r;
}

std::vector<std::string> ids_of(const types::search_response& r) {
    std::vector<std::string> out;
    for (const auto& h : r.hits)
        out.push_back(h.org_id);
    return out;
}

/*
 * A sprint, a story in it, a task of the story, and two reference pages,
 * every one of which mentions a widget.
 */
std::vector<types::corpus_document> work_corpus(documents& docs) {
    return {
        docs.add(R"(:PROPERTIES:
:ID: SPRINT-1
:END:
#+title: Sprint 1
#+type: sprint
#+todo: STARTED | DONE

This page documents a sprint.

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |

* Mission

Ship the widget.
)"),
        docs.add(R"(:PROPERTIES:
:ID: STORY-1
:END:
#+title: Story: Build the widget
#+type: story
#+filetags: :widget:sprint_01:
#+todo: BACKLOG STARTED | DONE

This page documents a story in [[id:SPRINT-1][Sprint 1]].

* Status

| Field | Value   |
|-------+---------|
| State | STARTED |

* Goal

A widget people use.
)"),
        docs.add(R"(:PROPERTIES:
:ID: TASK-1
:END:
#+title: Task: Paint the widget
#+type: task
#+level: s1
#+owner: marco
#+filetags: :widget:paint:
#+todo: BACKLOG STARTED | DONE

This page documents a task in the [[id:STORY-1][Build the widget]] story.

* Status

| Field | Value |
|-------+-------|
| State | DONE  |

* Goal

The widget is painted.
)"),
        docs.add(R"(:PROPERTIES:
:ID: KNOW-1
:AREA: tools
:END:
#+title: How widgets work
#+type: knowledge
#+audience: user
#+owner: ana

* Overview
:PROPERTIES:
:ID: OVERVIEW-ID
:END:

A widget turns a crank.
)"),
        docs.add(R"(:PROPERTIES:
:ID: MAN-1
:AREA: screens
:END:
#+title: Using the widget screen
#+type: manual
#+audience: user

* Open the screen

The widget screen lists every widget.
)"),
    };
}

io::connection work_database() {
    auto c = fresh();
    documents docs;
    place(c, "main", work_corpus(docs));
    return c;
}

std::vector<std::string> sorted(std::vector<std::string> v) {
    std::ranges::sort(v);
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

std::vector<std::string> found(io::connection& c,
    const types::document_filter& f,
    const types::view_filter& v = everything) {
    auto r = request("widget");
    r.filter = f;
    r.limit = 100;
    return sorted(ids_of(query::search(c, v, r)));
}

}

TEST_CASE("a title match outranks a heading match, which outranks text",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add("#+title: Harbour notes\n\n"
                 "* Boats\n\nA lighthouse stands on the hill.\n"),
        docs.add("#+title: Lighthouse keeping\n\n* Duties\n\n"
                 "Keep the lamp lit.\n"),
        docs.add("#+title: Coastal guide\n\n* Lighthouse\n\n"
                 "Visit at dawn.\n"),
    });
    const auto r = query::search(c, everything, request("lighthouse"));
    REQUIRE(r.hits.size() == 3);
    CHECK(r.hits[0].title == "Lighthouse keeping");
    CHECK(r.hits[1].title == "Coastal guide");
    CHECK(r.hits[2].title == "Harbour notes");
    CHECK(r.hits[0].rank > r.hits[1].rank);
    CHECK(r.hits[1].rank > r.hits[2].rank);
}

TEST_CASE("a tie of rank is broken by the order of document types",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add("#+title: One\n#+type: knowledge\n\n* Notes\n\nThe gizmo.\n"),
        docs.add("#+title: Two\n#+type: manual\n\n* Notes\n\nThe gizmo.\n"),
    });
    types::ranking how;
    how.type_order = {"manual", "knowledge"};
    auto r = query::search(c, everything, request("gizmo"), how);
    REQUIRE(r.hits.size() == 2);
    CHECK(r.hits[0].rank == r.hits[1].rank);
    CHECK(r.hits[0].type == "manual");
    how.type_order = {"knowledge", "manual"};
    r = query::search(c, everything, request("gizmo"), how);
    REQUIRE(r.hits.size() == 2);
    CHECK(r.hits[0].type == "knowledge");
}

TEST_CASE("a hit carries its document, heading, anchor and snippet",
    "[query][search]") {
    auto c = work_database();
    auto r = request("crank");
    const auto s = query::search(c, everything, r);
    REQUIRE(s.hits.size() == 1);
    const auto& h = s.hits[0];
    CHECK(h.org_id == "KNOW-1");
    CHECK(h.title == "How widgets work");
    CHECK(h.type == "knowledge");
    CHECK(h.path == "doc3.org");
    CHECK(h.heading_path == std::vector<std::string>{"Overview"});
    CHECK(h.anchor == "OVERVIEW-ID");
    CHECK(h.snippet == "widget turns a <b>crank</b>");
    CHECK(s.total == 1);
    CHECK_FALSE(s.synced_at.empty());

    const auto pre = query::search(c, everything, request("documents story"));
    REQUIRE_FALSE(pre.hits.empty());
    CHECK(pre.hits[0].org_id == "STORY-1");
    CHECK(pre.hits[0].heading_path.empty());
    CHECK(pre.hits[0].anchor.empty());
    CHECK(pre.hits[0].snippet.find("<b>story</b>") != std::string::npos);
}

TEST_CASE("a document's sections come in order with their headings, inside "
    "the view", "[query][search]") {
    auto c = work_database();
    const auto story = query::sections(c, everything, "main", "doc1.org");
    REQUIRE(story.size() == 3);
    CHECK(story[0].heading_path.empty());
    CHECK(story[0].anchor.empty());
    CHECK(story[0].text.find("This page documents a story") != std::string::npos);
    CHECK(story[1].heading_path == std::vector<std::string>{"Status"});
    CHECK(story[2].heading_path == std::vector<std::string>{"Goal"});
    CHECK(story[2].text.find("A widget people use.") != std::string::npos);

    const auto all = query::sections(c, everything, "main", "doc3.org");
    REQUIRE(all.size() == 1);
    CHECK(all[0].heading_path == std::vector<std::string>{"Overview"});
    CHECK(all[0].anchor == "OVERVIEW-ID");
    CHECK(all[0].text.find("A widget turns a crank.") != std::string::npos);

    const types::view_filter manuals{"d.type = 'manual'"};
    CHECK(query::sections(c, manuals, "main", "doc3.org").empty());
    CHECK(query::sections(c, everything, "main", "nowhere.org").empty());
    CHECK_THROWS_AS(query::sections(c, everything, "other", "doc3.org"),
        query::unknown_environment);
}

TEST_CASE("each filter keeps only the documents it names",
    "[query][search]") {
    auto c = work_database();
    CHECK(found(c, {}) == std::vector<std::string>{"KNOW-1", "MAN-1",
        "SPRINT-1", "STORY-1", "TASK-1"});

    types::document_filter f;
    f.type = "manual";
    CHECK(found(c, f) == std::vector<std::string>{"MAN-1"});

    f = {};
    f.tags = {"widget"};
    CHECK(found(c, f) == std::vector<std::string>{"STORY-1", "TASK-1"});
    f.tags = {"widget", "paint"};
    CHECK(found(c, f) == std::vector<std::string>{"TASK-1"});

    f = {};
    f.state = "STARTED";
    CHECK(found(c, f) == std::vector<std::string>{"SPRINT-1", "STORY-1"});
    f.state = "DONE";
    CHECK(found(c, f) == std::vector<std::string>{"TASK-1"});

    f = {};
    f.sprint = "SPRINT-1";
    CHECK(found(c, f) == std::vector<std::string>{"SPRINT-1", "STORY-1",
        "TASK-1"});
    f.sprint = "Sprint 1";
    CHECK(found(c, f) == std::vector<std::string>{"SPRINT-1", "STORY-1",
        "TASK-1"});
    f.sprint = "Sprint 9";
    CHECK(found(c, f).empty());

    f = {};
    f.level = "s1";
    CHECK(found(c, f) == std::vector<std::string>{"TASK-1"});

    f = {};
    f.audience = "user";
    CHECK(found(c, f) == std::vector<std::string>{"KNOW-1", "MAN-1"});

    f = {};
    f.keywords = {{"OWNER", "ana"}};
    CHECK(found(c, f) == std::vector<std::string>{"KNOW-1"});

    f = {};
    f.properties = {{"AREA", "screens"}};
    CHECK(found(c, f) == std::vector<std::string>{"MAN-1"});
    f.properties = {{"AREA", "nowhere"}};
    CHECK(found(c, f).empty());
}

TEST_CASE("the view hides documents before any filter",
    "[query][search]") {
    auto c = work_database();
    const types::view_filter knowledge{"d.type IN ('knowledge', 'manual')"};
    CHECK(found(c, {}, knowledge) == std::vector<std::string>{"KNOW-1",
        "MAN-1"});
    types::document_filter f;
    f.sprint = "SPRINT-1";
    CHECK(found(c, f, knowledge).empty());

    types::facets_request fr;
    fr.environment = "main";
    const auto counts = query::facets(c, knowledge, fr);
    CHECK(counts.documents == 2);
}

namespace {

/**
 * @brief The org_id of the sprint sprint_state picks for @p name, and the
 * documents the search's sprint filter keeps for it, which must agree.
 */
struct sprint_pick {
    std::string state;
    std::vector<std::string> search;
};

sprint_pick pick_sprint(io::connection& c, const std::string& name) {
    types::sprint_request r;
    r.environment = "main";
    r.sprint = name;
    types::document_filter f;
    f.sprint = name;
    return {query::sprint_state(c, everything, r).sprint.org_id,
        found(c, f)};
}

}

TEST_CASE("the sprint filter skips a sprint page with no ID, as "
    "sprint_state does", "[query][search]") {
    auto c = fresh();
    documents docs;
    auto corpus = work_corpus(docs);
    corpus.insert(corpus.begin(), docs.add("#+title: Sprint 1\n"
        "#+type: sprint\n\nAn old widget sprint page with no ID.\n"));
    place(c, "main", corpus);
    const auto p = pick_sprint(c, "Sprint 1");
    CHECK(p.state == "SPRINT-1");
    CHECK(p.search == std::vector<std::string>{"SPRINT-1", "STORY-1",
        "TASK-1"});
}

TEST_CASE("the sprint filter breaks a tie of titles as sprint_state does",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    auto corpus = work_corpus(docs);
    corpus.push_back(docs.add(":PROPERTIES:\n:ID: SPRINT-NEW\n:END:\n"
        "#+title: Sprint 1\n#+type: sprint\n#+created: 2026-06-01\n\n"
        "A newer widget sprint.\n"));
    corpus.push_back(docs.add(":PROPERTIES:\n:ID: STORY-NEW\n:END:\n"
        "#+title: Story: Sell the widget\n#+type: story\n\n"
        "This page documents a story in [[id:SPRINT-NEW][Sprint 1]].\n"));
    place(c, "main", corpus);
    const auto p = pick_sprint(c, "Sprint 1");
    CHECK(p.state == "SPRINT-NEW");
    CHECK(p.search == std::vector<std::string>{"SPRINT-NEW", "STORY-NEW"});
}

TEST_CASE("each environment sees its own placements", "[query][search]") {
    auto c = fresh();
    documents docs;
    const auto first = docs.add(":PROPERTIES:\n:ID: PLAN\n:END:\n"
                                "#+title: Plan\n\nThe old route.\n");
    const auto second = docs.add(":PROPERTIES:\n:ID: PLAN\n:END:\n"
                                 "#+title: Plan\n\nThe new route.\n");
    place(c, "main", {first});
    place(c, "branch", {second});

    CHECK(query::search(c, everything, request("old")).hits.size() == 1);
    CHECK(query::search(c, everything, request("new")).hits.empty());
    CHECK(query::search(c, everything, request("old", "branch")).hits.empty());
    CHECK(query::search(c, everything, request("new", "branch")).hits.size() ==
        1);
    CHECK_THROWS_AS(query::search(c, everything, request("old", "nowhere")),
        query::unknown_environment);
}

TEST_CASE("facets count each filter's values over the result",
    "[query][search]") {
    auto c = work_database();
    types::facets_request r;
    r.environment = "main";
    r.q = "widget";
    r.keywords = {"owner"};
    r.properties = {"AREA"};
    const auto f = query::facets(c, everything, r);
    CHECK(f.documents == 5);
    const auto counts = [](const std::vector<types::facet_count>& v) {
        std::vector<std::string> out;
        for (const auto& x : v)
            out.push_back(x.value + "=" + std::to_string(x.count) +
                (x.label.empty() ? "" : " " + x.label));
        return out;
    };
    CHECK(counts(f.types) == std::vector<std::string>{"knowledge=1",
        "manual=1", "sprint=1", "story=1", "task=1"});
    CHECK(counts(f.tags) == std::vector<std::string>{"widget=2", "paint=1",
        "sprint_01=1"});
    CHECK(counts(f.states) == std::vector<std::string>{"STARTED=2",
        "DONE=1"});
    CHECK(counts(f.sprints) == std::vector<std::string>{
        "SPRINT-1=3 Sprint 1"});
    CHECK(counts(f.levels) == std::vector<std::string>{"s1=1"});
    CHECK(counts(f.audiences) == std::vector<std::string>{"user=2"});
    REQUIRE(f.keywords.size() == 1);
    CHECK(counts(f.keywords[0].counts) == std::vector<std::string>{"ana=1",
        "marco=1"});
    REQUIRE(f.properties.size() == 1);
    CHECK(counts(f.properties[0].counts) == std::vector<std::string>{
        "screens=1", "tools=1"});

    r.q = "crank";
    r.filter.type = "knowledge";
    const auto narrow = query::facets(c, everything, r);
    CHECK(narrow.documents == 1);
    CHECK(counts(narrow.types) == std::vector<std::string>{"knowledge=1"});

    r.q.clear();
    r.filter = {};
    CHECK(query::facets(c, everything, r).documents == 5);
}

TEST_CASE("facets name no sprint the view does not see, though a page it "
    "sees is the sprint's", "[query][search]") {
    auto c = fresh();
    documents docs;
    auto corpus = work_corpus(docs);
    corpus.push_back(docs.add(R"(:PROPERTIES:
:ID: KNOW-2
:END:
#+title: Widgets in the sprint
#+type: knowledge

What [[id:SPRINT-1][Sprint 1]] learnt about the widget.
)"));
    place(c, "main", corpus);
    types::facets_request r;
    r.environment = "main";
    r.q = "widget";
    const types::view_filter knowledge{"d.type IN ('knowledge', 'manual')"};
    const auto seen = query::facets(c, knowledge, r);
    CHECK(seen.documents == 3);
    CHECK(seen.sprints.empty());
    const auto all = query::facets(c, everything, r);
    REQUIRE(all.sprints.size() == 1);
    CHECK(all.sprints[0].value == "SPRINT-1");
    CHECK(all.sprints[0].count == 4);
}

TEST_CASE("pages of hits follow one another without overlap",
    "[query][search]") {
    auto c = work_database();
    auto r = request("widget");
    r.limit = 100;
    const auto all = query::search(c, everything, r);
    REQUIRE(all.total >= 5);
    CHECK(all.hits.size() == all.total);

    std::vector<std::string> paged;
    r.limit = 2;
    for (r.offset = 0; r.offset < all.total + 2; r.offset += 2) {
        const auto page = query::search(c, everything, r);
        CHECK(page.total == all.total);
        CHECK(page.hits.size() <= 2);
        for (const auto& h : page.hits)
            paged.push_back(h.org_id + "#" + h.anchor);
    }
    std::vector<std::string> whole;
    for (const auto& h : all.hits)
        whole.push_back(h.org_id + "#" + h.anchor);
    CHECK(paged == whole);
}

TEST_CASE("a heading with no text of its own ranks below a section with text",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add("#+title: Release notes\n\n* Key improvements\n\n"
                 "** Faster search\n\nQueries return sooner.\n"),
    });
    const auto r = query::search(c, everything, request("release notes"));
    REQUIRE(r.hits.size() == 2);
    CHECK(r.total == 2);
    CHECK(r.hits[0].heading_path ==
        std::vector<std::string>{"Key improvements", "Faster search"});
    CHECK(r.hits[0].snippet == "Queries return sooner.");
    CHECK(r.hits[1].heading_path ==
        std::vector<std::string>{"Key improvements"});
    CHECK(r.hits[1].snippet.empty());
    CHECK(r.hits[1].rank == 0);
}

TEST_CASE("knowledge outranks the history of the work that matches alike",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    const auto body = "#+title: Lantern\n\n* Detail\n\nThe lantern is lit. " +
        std::string(filler) + "\n";
    place_at(c, "main", {
        {"doc/agile/v0/task_lantern.org", docs.add(":PROPERTIES:\n:ID: WORK\n"
            ":END:\n" + body)},
        {"doc/knowledge/lantern.org", docs.add(":PROPERTIES:\n:ID: KNOW\n"
            ":END:\n" + body)},
    });
    const auto r = query::search(c, everything, request("lantern"));
    REQUIRE(r.hits.size() == 2);
    CHECK(r.hits[0].org_id == "KNOW");
    CHECK(r.hits[0].kind == "knowledge");
    CHECK(r.hits[1].org_id == "WORK");
    CHECK(r.hits[1].kind == "work_history");
    CHECK(r.hits[1].rank == Catch::Approx(r.hits[0].rank * 0.5));

    types::ranking alike;
    alike.work_history_weight = 1;
    const auto even = query::search(c, everything, request("lantern"), alike);
    REQUIRE(even.hits.size() == 2);
    CHECK(even.hits[0].rank == Catch::Approx(even.hits[1].rank));
}

TEST_CASE("a finished or abandoned work item ranks below current work",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    const auto task = [&](std::string id, std::string state) {
        return docs.add(":PROPERTIES:\n:ID: " + id + "\n:END:\n"
            "#+title: Task: Polish the lantern\n#+type: task\n\n"
            "* Status\n\n| Field | Value |\n|-------+-------|\n| State | " +
            state + " |\n\n* Goal\n\nThe lantern shines. " +
            std::string(filler) + "\n");
    };
    place_at(c, "main", {
        {"doc/agile/a.org", task("DONE-1", "DONE")},
        {"doc/agile/b.org", task("ABANDONED-1", "ABANDONED")},
        {"doc/agile/c.org", task("STARTED-1", "STARTED")},
    });
    auto r = request("lantern shines");
    const auto s = query::search(c, everything, r);
    REQUIRE(s.hits.size() == 3);
    CHECK(ids_of(s) ==
        std::vector<std::string>{"STARTED-1", "DONE-1", "ABANDONED-1"});
}

TEST_CASE("a work item with no state ranks as current work",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    const auto goal = "* Goal\n\nThe lantern shines. " + std::string(filler) +
        "\n";
    place_at(c, "main", {
        {"doc/agile/a.org", docs.add(":PROPERTIES:\n:ID: STARTED-1\n:END:\n"
            "#+title: Task: Polish the lantern\n#+type: task\n\n"
            "* Status\n\n| Field | Value |\n|-------+-------|\n"
            "| State | STARTED |\n\n" + goal)},
        {"doc/agile/b.org", docs.add(":PROPERTIES:\n:ID: NONE-1\n:END:\n"
            "#+title: Task: Polish the lantern\n#+type: task\n\n" + goal)},
    });
    const auto r = query::search(c, everything, request("lantern shines"));
    REQUIRE(r.hits.size() == 2);
    for (const auto& h : r.hits)
        CHECK(h.kind == "work_history");
    CHECK(r.hits[0].rank > 0);
    CHECK(r.hits[0].rank == Catch::Approx(r.hits[1].rank));
}

TEST_CASE("a section of fewer distinct words than the substance ranks at "
    "their share of it", "[query][search]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add("#+title: Lanterns and wicks\n\n* Detail\n\n"
                 "The lantern, the lantern glows.\n"),
    });
    types::ranking whole;
    whole.substance_words = 1;
    const auto full = query::search(c, everything, request("lantern"), whole);
    const auto share = query::search(c, everything, request("lantern"));
    REQUIRE(full.hits.size() == 1);
    REQUIRE(share.hits.size() == 1);
    INFO("three distinct words, the, lantern and glows, of twenty; the title "
        "and the repeated words do not count");
    CHECK(share.hits[0].rank == Catch::Approx(full.hits[0].rank * 3 / 20));
}

TEST_CASE("a meta page and an index page rank below a recipe",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    const auto page = [&](std::string id, std::string type) {
        return docs.add(":PROPERTIES:\n:ID: " + id + "\n:END:\n"
            "#+title: Lanterns\n#+type: " + type + "\n\n* Detail\n\n"
            "Light the lantern. " + std::string(filler) + "\n");
    };
    place_at(c, "main", {
        {"doc/meta/lanterns.org", page("META", "meta")},
        {"doc/recipes/lanterns/lanterns.org", page("INDEX", "knowledge")},
        {"doc/recipes/lanterns/how_do_i_light_one.org",
            page("RECIPE", "recipe")},
        {"doc/recipes/index.org", page("INDEX-ORG", "knowledge")},
        {"doc/recipes/old_lanterns/lanterns.org", page("NOT-INDEX", "recipe")},
    });
    const auto r = query::search(c, everything, request("light lantern"));
    REQUIRE(r.hits.size() == 5);
    CHECK(sorted({r.hits[0].org_id, r.hits[1].org_id}) ==
        std::vector<std::string>{"NOT-INDEX", "RECIPE"});
    CHECK(r.hits[1].rank == Catch::Approx(r.hits[0].rank));
    for (std::size_t i = 2; i < r.hits.size(); ++i)
        CHECK(r.hits[i].rank == Catch::Approx(r.hits[0].rank * 0.5));
}

TEST_CASE("an empty table and a See also list rank below the content",
    "[query][search]") {
    auto c = fresh();
    documents docs;
    place(c, "main", {
        docs.add("#+title: Lighthouse keeping\n\n"
                 "* Duties\n\nKeep the lamp lit through the night. " +
                 std::string(filler) + "\n\n"
                 "* Review\n\n| # | Comment | File |\n|---+---+---|\n"
                 "|   |   |   |\n\n"
                 "* See also\n\n- Harbour notes, "
                 "the boats and the keepers' rota of the coast " +
                 std::string(filler) + "\n"),
    });
    const auto rank_under = [&](const types::ranking& how,
                                std::string_view heading) {
        const auto r = query::search(c, everything, request("lighthouse"),
            how);
        REQUIRE(r.hits.size() == 3);
        for (const auto& h : r.hits)
            if (h.heading_path == std::vector<std::string>{std::string(heading)})
                return h.rank;
        FAIL("no hit under " << heading);
        return 0.0;
    };
    const auto r = query::search(c, everything, request("lighthouse"));
    REQUIRE(r.hits.size() == 3);
    CHECK(r.hits[0].heading_path == std::vector<std::string>{"Duties"});

    types::ranking bare;
    bare.substance_words = 1;
    bare.heading_weights.clear();
    const auto unweighted = query::search(c, everything,
        request("lighthouse"), bare);
    REQUIRE(unweighted.hits.size() == 3);
    CHECK(unweighted.hits[0].heading_path ==
        std::vector<std::string>{"Review"});

    types::ranking no_headings;
    no_headings.heading_weights.clear();
    CHECK(rank_under({}, "See also") ==
        Catch::Approx(rank_under(no_headings, "See also") * 0.3));
}
