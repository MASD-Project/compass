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
#include "compass.http/ops/agent.hpp"

#include <map>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/codec/json_document.hpp"

namespace {

using namespace compass::http;
using compass::db::types::document_section;
using compass::db::types::search_hit;
using Catch::Matchers::ContainsSubstring;
using strings = std::vector<std::string>;

const std::string long_text(120, 'x');

search_hit hit(std::string org_id, std::vector<std::string> heading_path, double rank,
               std::string kind = "knowledge") {
    search_hit h;
    h.org_id = org_id;
    h.title = "Title of " + org_id;
    h.type = kind == "knowledge" ? "recipe" : "task";
    h.path = (kind == "knowledge" ? "doc/recipes/" : "doc/agile/") + org_id + ".org";
    h.anchor = heading_path.empty() ? "" : "a-" + heading_path.back();
    h.heading_path = std::move(heading_path);
    h.rank = rank;
    h.kind = std::move(kind);
    return h;
}

document_section section(std::vector<std::string> path, std::string text) {
    document_section s;
    s.anchor = path.empty() ? "" : "a-" + path.back();
    s.heading_path = std::move(path);
    s.text = std::move(text);
    return s;
}

ops::agent_passage_text passage(std::uint32_t n, std::string kind_title,
                                messages::hit_kind kind) {
    ops::agent_passage_text p;
    p.given.number = n;
    p.given.title = std::move(kind_title);
    p.given.heading_path = {"Answer"};
    p.given.kind = kind;
    p.text = "Some text.";
    return p;
}

}

TEST_CASE("the agent searches the question's words, less its function words",
          "[agent][ops]") {
    CHECK(ops::agent_keywords("How do I register compass's MCP server with Claude Code?") ==
          strings{"register", "compass", "mcp", "server", "claude", "code"});
    CHECK(ops::agent_keywords("Why are C++ builds capped at -j2?") ==
          strings{"c++", "builds", "capped", "j2"});
    CHECK(ops::agent_keywords("Does compass.http serve HTML, html?") ==
          strings{"compass.http", "serve", "html"});
    CHECK(ops::agent_keywords("how do i").empty());
}

TEST_CASE("a question about compass itself searches for compass", "[agent][ops]") {
    std::vector<std::string> asked;
    const auto search = [&](const std::string& q) {
        asked.push_back(q);
        if (q != "compass")
            return std::vector<search_hit>{};
        return std::vector{hit("C", {"Answer"}, 1.0)};
    };
    const auto sections = [](const search_hit& h) {
        return std::vector{section(h.heading_path, long_text)};
    };
    const auto found = ops::agent_retrieve("what is compass", search, sections);
    CHECK(asked == strings{"compass"});
    REQUIRE(found.passages.size() == 1);
}

TEST_CASE("a compound question is searched a clause at a time", "[agent][ops]") {
    CHECK(ops::agent_clauses("What is the viable system model and how does compass use it?") ==
          strings{"What is the viable system model", "how does compass use it?"});
    CHECK(ops::agent_clauses("Is salt and pepper good?") == strings{"Is salt and pepper good?"});
    CHECK(ops::agent_clauses("What is a and what is b and what is c and what is d?") ==
          strings{"What is a", "what is b", "what is c and what is d?"});
}

TEST_CASE("a question costs at most twelve searches, however many words and clauses it has",
          "[agent][ops]") {
    std::size_t searches = 0;
    const auto nothing = [&](const std::string&) {
        ++searches;
        return std::vector<search_hit>{};
    };
    const auto no_sections = [](const search_hit&) { return std::vector<document_section>{}; };
    std::string many_words;
    for (int i = 0; many_words.size() < 440; ++i)
        many_words += "w" + std::to_string(i) + " ";
    std::string many_clauses;
    for (int i = 0; many_clauses.size() < 440; ++i)
        many_clauses += "what is p" + std::to_string(i) + " q" + std::to_string(i) + " r" +
                        std::to_string(i) + " and ";
    for (const auto& question : {many_words, many_clauses + "what is z?"}) {
        searches = 0;
        const auto found = ops::agent_retrieve(question, nothing, no_sections);
        CHECK(searches == 12);
        CHECK(found.queries.size() == 12);
    }
}

TEST_CASE("a passage is the hit's section, or the document's first with text when "
          "the hit's is nearly empty or a list",
          "[agent][ops]") {
    const std::vector<document_section> doc{
        section({}, long_text), section({"Status"}, long_text),
        section({"Goal"}, "Short."), section({"Answer"}, long_text),
        section({"See also"}, long_text)};
    CHECK(ops::agent_section(doc, hit("D", {"Answer"}, 1))->anchor == "a-Answer");
    CHECK(ops::agent_section(doc, hit("D", {"Goal"}, 1))->anchor == "a-Answer");
    CHECK(ops::agent_section(doc, hit("D", {"See also"}, 1))->anchor == "a-Answer");
    CHECK(ops::agent_section(doc, hit("D", {"Missing"}, 1))->anchor == "a-Answer");
    CHECK_FALSE(ops::agent_section(std::vector{section({"Goal"}, "Short.")},
                                   hit("D", {"Goal"}, 1)));

    const std::vector<document_section> twice{
        document_section{{"Notes"}, "notes", long_text + " first"},
        document_section{{"Notes"}, "notes-2", long_text + " second"}};
    search_hit second = hit("D", {"Notes"}, 1);
    second.anchor = "notes-2";
    CHECK(ops::agent_section(twice, second)->text.ends_with("second"));

    std::string words;
    while (words.size() < 2000)
        words += "word ";
    const auto cut = ops::agent_section(std::vector{section({"Answer"}, words)},
                                        hit("D", {"Answer"}, 1));
    CHECK(cut->text.size() <= 900 + std::string(" …").size());
    CHECK(cut->text.ends_with("word …"));
}

TEST_CASE("the agent leaves keywords out while too few sections match, interleaves "
          "clauses and hands at most five passages, one per section",
          "[agent][ops]") {
    std::vector<std::string> asked;
    const auto search = [&](const std::string& q) {
        asked.push_back(q);
        std::vector<search_hit> out;
        if (q == "lighthouse keeper")
            out.push_back(hit("K1", {"Log"}, 0.9));
        if (q == "lamp")
            for (int i = 0; i < 6; ++i)
                out.push_back(hit("L" + std::to_string(i), {"Answer"}, 1.0 - i * 0.1,
                                  "work_history"));
        return out;
    };
    const auto sections = [](const search_hit& h) {
        return std::vector{section(h.heading_path, long_text)};
    };
    const auto found = ops::agent_retrieve(
        "Who is the lighthouse keeper zebra, and what is the lamp?", search, sections);
    CHECK(asked == strings{"lighthouse keeper zebra", "keeper zebra", "lighthouse zebra",
                           "lighthouse keeper", "lamp"});
    CHECK(found.queries == asked);
    REQUIRE(found.passages.size() == 5);
    CHECK(found.passages[0].given.org_id == "K1");
    CHECK(found.passages[0].given.kind == messages::hit_kind::knowledge);
    CHECK(found.passages[1].given.org_id == "L0");
    CHECK(found.passages[1].given.kind == messages::hit_kind::work_history);
    CHECK(found.passages[4].given.number == 5);
    CHECK(found.passages[4].given.org_id == "L3");

    const auto none = ops::agent_retrieve("zebra quasar", search, sections);
    CHECK(none.passages.empty());
}

TEST_CASE("each passage reaches the model labelled knowledge or work history, and the "
          "prompt says what each means",
          "[agent][ops]") {
    const std::vector passages{passage(1, "How do I build compass?", messages::hit_kind::knowledge),
                               passage(2, "Task: Build it", messages::hit_kind::work_history)};
    const auto p = ops::agent_prompt_for("How is compass built?", passages);
    CHECK_THAT(p.user, ContainsSubstring("[1] (knowledge) How do I build compass? › Answer\n"
                                         "Some text."));
    CHECK_THAT(p.user, ContainsSubstring("[2] (work history) Task: Build it › Answer"));
    CHECK(p.user.ends_with("Question: How is compass built?"));
    CHECK_THAT(p.system, ContainsSubstring("Knowledge is the documentation of how things are"));
    CHECK_THAT(p.system, ContainsSubstring("Work history is the record of the work under "
                                           "doc/agile/"));
    CHECK_THAT(p.system, ContainsSubstring("from knowledge first"));
    CHECK_THAT(p.system, ContainsSubstring("say first that it comes from the work history"));
    CHECK(p.user.find("Every passage is work history") == std::string::npos);

    const std::vector history{passage(1, "Task: Build it", messages::hit_kind::work_history)};
    CHECK_THAT(ops::agent_prompt_for("Why was it built?", history).user,
               ContainsSubstring("Every passage is work history, so begin your answer with "
                                 "\"From the work history:\".\n\nQuestion: Why was it built?"));
}

TEST_CASE("with no passages the model is still asked, told to say no document matched",
          "[agent][ops]") {
    const auto p = ops::agent_prompt_for("how do i build qwen", {});
    CHECK_THAT(p.system, ContainsSubstring("no document matched"));
    CHECK_THAT(p.system, ContainsSubstring("Do not answer the question from your own knowledge"));
    CHECK(p.user == "Question: how do i build qwen");

    const auto body = compass::db::codec::json_document::parse(ops::agent_chat_body(p));
    REQUIRE(body);
    const auto root = body->root();
    CHECK(root.member("stream").flag() == true);
    CHECK(root.member("max_tokens").integer() == ops::answer_token_cap);
    CHECK(root.member("chat_template_kwargs").member("enable_thinking").flag() == true);
    CHECK(root.member("stream_options").member("include_usage").flag() == true);
    CHECK(root.member("messages").element(0).member("role").text() == "system");
    CHECK(root.member("messages").element(1).member("content").text() ==
          "Question: how do i build qwen");
}

TEST_CASE("a citation to a passage that was not given is dropped", "[agent][ops]") {
    const auto c = ops::agent_cite("A [1]. B [2, 7]. C [1][0] and [12345678901234].", 3);
    CHECK(c.cited == std::vector<std::uint32_t>{1, 2});
    CHECK(c.dropped == std::vector<std::uint32_t>{7, 0, UINT32_MAX});
    const auto none = ops::agent_cite("Nothing matched [3].", 0);
    CHECK(none.cited.empty());
    CHECK(none.dropped == std::vector<std::uint32_t>{3});
}

TEST_CASE("an event is its name and one line of data", "[agent][ops]") {
    CHECK(ops::agent_event("token", R"({"text":"a"})") ==
          "event: token\ndata: {\"text\":\"a\"}\n\n");
}

TEST_CASE("a prior answer's citations are neutralised before the model sees them",
          "[agent][ops]") {
    CHECK(ops::neutralise_citations("The log records the weather [1], the ships [1, 3].") ==
          "The log records the weather [cited earlier], the ships [cited earlier].");
    CHECK(ops::neutralise_citations("[12] and [cited earlier]") ==
          "[cited earlier] and [cited earlier]");
    CHECK(ops::neutralise_citations("plain [not a number]") == "plain [not a number]");
}

TEST_CASE("the history keeps the newest exchanges that fit both caps, whole",
          "[agent][ops]") {
    std::vector<ops::agent_exchange> turns;
    for (int i = 1; i <= 10; ++i)
        turns.push_back({"question " + std::to_string(i), "answer " + std::to_string(i) + " [1]"});

    const auto newest_eight = ops::agent_history_window(turns);
    REQUIRE(newest_eight.size() == 8);
    CHECK(newest_eight.front().question == "question 3");
    CHECK(newest_eight.back().question == "question 10");
    CHECK(newest_eight.back().answer == "answer 10 [cited earlier]");

    const std::vector<ops::agent_exchange> ten{
        {"q1", std::string(100, 'a')}, {"q2", std::string(100, 'b')},
        {"q3", std::string(100, 'c')}, {"q4", std::string(100, 'd')}};
    const auto by_bytes = ops::agent_history_window(ten, 8, 250);
    REQUIRE(by_bytes.size() == 2);
    CHECK(by_bytes.front().question == "q3");
    CHECK(by_bytes.back().question == "q4");

    const std::vector<ops::agent_exchange> answerless{{"q1", ""}, {"q2", "a2"}};
    const auto kept = ops::agent_history_window(answerless);
    REQUIRE(kept.size() == 1);
    CHECK(kept.front().question == "q2");
}

TEST_CASE("the history budget is the context less the answer, prompt and slack",
          "[agent][ops]") {
    CHECK(ops::agent_history_budget(65536, 2000) == 24000);
    CHECK(ops::agent_history_budget(8000, 2000) ==
          (8000 - ops::answer_token_cap) * 4 - 2000 - 1024);
    CHECK(ops::agent_history_budget(8000, 2000, 400) == 24000);
    CHECK(ops::agent_history_budget(1000, 2000) == 0);
    CHECK(ops::agent_history_budget(ops::answer_token_cap, 0) == 0);

    const std::vector<ops::agent_exchange> exchanges{{"q1", "an answer"}, {"q2", "another"}};
    CHECK(ops::agent_history_bytes(exchanges) == 2 + 9 + 2 + 7);
}

TEST_CASE("the prompt appends the session's exchanges before the current question",
          "[agent][ops]") {
    const std::vector<ops::agent_passage_text> passages{
        passage(1, "Hello", messages::hit_kind::knowledge)};
    const std::vector<ops::agent_exchange> history{{"What is the log?", "It records [1]."}};
    const auto prompt = ops::agent_prompt_for("And why?", passages, history);
    REQUIRE(prompt.history.size() == 2);
    CHECK(prompt.history[0].role == "user");
    CHECK(prompt.history[0].content == "What is the log?");
    CHECK(prompt.history[1].role == "assistant");
    CHECK(prompt.history[1].content == "It records [cited earlier].");
    CHECK(prompt.user.ends_with("Question: And why?"));

    const auto body = compass::db::codec::json_document::parse(ops::agent_chat_body(prompt));
    REQUIRE(body);
    const auto messages = body->root().member("messages");
    REQUIRE(messages.size() == 4);
    CHECK(messages.element(0).member("role").text_or() == "system");
    CHECK(messages.element(1).member("role").text_or() == "user");
    CHECK(messages.element(2).member("role").text_or() == "assistant");
    CHECK(messages.element(3).member("role").text_or() == "user");
}

TEST_CASE("a follow-up without keywords searches the previous question's",
          "[agent][ops]") {
    std::vector<std::string> asked;
    const auto search = [&](const std::string& q) {
        asked.push_back(q);
        return std::vector<search_hit>{};
    };
    const auto no_sections = [](const search_hit&) { return std::vector<document_section>{}; };
    static_cast<void>(ops::agent_retrieve("and why?", search, no_sections,
                                          "Who is the lighthouse keeper?"));
    REQUIRE_FALSE(asked.empty());
    CHECK(asked.front() == "lighthouse keeper");

    asked.clear();
    static_cast<void>(ops::agent_retrieve("and what about the GPU?", search, no_sections,
                                          "Who is the lighthouse keeper?"));
    REQUIRE_FALSE(asked.empty());
    CHECK(asked.front() == "gpu");
}

TEST_CASE("with no passages and a history, the system rule answers from the conversation",
          "[agent][ops]") {
    const std::vector<ops::agent_exchange> history{
        {"What is the log?", "It records weather [1]."}};
    const auto with = ops::agent_prompt_for("and why?", {}, history);
    CHECK_THAT(with.system, ContainsSubstring("conversation above"));
    CHECK(with.user == "Question: and why?");
    CHECK(with.history.size() == 2);

    const auto without = ops::agent_prompt_for("and why?", {}, {});
    CHECK_THAT(without.system, ContainsSubstring("no document matched"));
    CHECK_THAT(without.system, !ContainsSubstring("conversation above"));
    CHECK(without.user == "Question: and why?");
}
