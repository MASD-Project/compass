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

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <regex>
#include <utility>
#include "compass.db/codec/json_document.hpp"

namespace compass::http::ops {

namespace {

using db::types::document_section;
using db::types::search_hit;

constexpr std::size_t max_passages = 5;
constexpr std::size_t passage_bytes = 900;
constexpr std::size_t weak_section_bytes = 80;
constexpr std::size_t enough_hits = 3;
constexpr std::size_t max_queries = 12;
constexpr std::size_t max_clauses = 3;

constexpr std::array<std::string_view, 7> weak_headings{
    "see also", "prs", "review", "test scenarios", "measurements", "result", "status"};

constexpr std::array<std::string_view, 58> stop_words{
    "a", "about", "an", "and", "are", "as", "at", "be", "by", "can", "could", "do", "does",
    "for", "from", "has", "have", "how", "i", "in", "is", "it", "its", "me", "my", "of",
    "on", "or", "our", "should", "so", "that", "the", "their", "them", "then", "there",
    "these", "they", "this", "to", "use", "used", "uses", "using", "was", "we", "what",
    "when", "where", "which", "who", "why", "will", "with", "would", "you", "your"};

constexpr std::string_view knowledge_rules =
    "You answer questions about the compass repository's documents. Answer only from the "
    "numbered passages. After each sentence that uses a passage, cite it with its number in "
    "square brackets, like [2].\n\n"
    "Each passage is labelled knowledge or work history. Knowledge is the documentation of how "
    "things are: recipes, references, designs and the knowledge base. Work history is the "
    "record of the work under doc/agile/: what was planned, done or decided, what is in "
    "progress, and why. Answer a question about how something is or works from knowledge "
    "first. Use work history for what was done, decided or is in progress and why. When your "
    "answer rests only on work history, say first that it comes from the work history, which "
    "records what was done and decided rather than how things are now.\n\n"
    "If the passages do not answer the question, say so. Answer in at most five sentences.";

constexpr std::string_view no_match_rules =
    "You answer questions about the compass repository's documents. compass searched its "
    "documents for the user's question and no document matched. Tell the user, in one or two "
    "sentences, that no compass document matched their question, and suggest asking with "
    "other words. Do not answer the question from your own knowledge and cite nothing.";

constexpr std::string_view no_match_history_rules =
    "You answer questions about the compass repository's documents. compass searched its "
    "documents for the user's question and no document matched. If the conversation above "
    "already answers the question, answer it from the conversation and cite nothing; "
    "otherwise tell the user, in one or two sentences, that no compass document matched "
    "and suggest asking with other words. Do not answer from your own knowledge.";

std::string lower(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return std::tolower(c); });
    return out;
}

bool weak_heading(const std::vector<std::string>& path) {
    return !path.empty() && std::ranges::contains(weak_headings, lower(path.back()));
}

std::string cut(std::string_view text, std::size_t bytes) {
    if (text.size() <= bytes)
        return std::string(text);
    auto end = text.substr(0, bytes).rfind(' ');
    if (end == std::string_view::npos || end == 0) {
        end = bytes;
        // A UTF-8 continuation byte starts no character, so the cut moves back off it.
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
            --end;
    }
    return std::string(text.substr(0, end)) + " …";
}

struct found_hits {
    std::vector<search_hit> hits;

    void add(search_hit h) {
        const auto same = std::ranges::find_if(hits, [&](const search_hit& seen) {
            return seen.org_id == h.org_id && seen.anchor == h.anchor;
        });
        if (same == hits.end())
            hits.push_back(std::move(h));
        else if (same->rank < h.rank)
            *same = std::move(h);
    }
};

std::string joined(std::span<const std::string> words) {
    std::string out;
    for (const auto& w : words)
        out += (out.empty() ? "" : " ") + w;
    return out;
}

std::vector<search_hit> search_relaxed(std::string_view clause, const agent_search& search,
                                       std::size_t budget, std::vector<std::string>& queries) {
    const auto terms = agent_keywords(clause);
    found_hits found;
    const auto run = [&](std::string q) {
        if (q.empty() || budget == 0)
            return;
        --budget;
        queries.push_back(q);
        for (auto& h : search(q))
            found.add(std::move(h));
    };
    run(joined(terms));
    for (std::size_t drop = 1;
         found.hits.size() < enough_hits && budget > 0 && drop + 1 < terms.size(); ++drop)
        for (std::size_t i = 0; budget > 0 && i + drop <= terms.size(); ++i) {
            std::vector<std::string> kept(terms.begin(), terms.begin() + static_cast<long>(i));
            kept.insert(kept.end(), terms.begin() + static_cast<long>(i + drop), terms.end());
            run(joined(kept));
        }
    std::ranges::stable_sort(found.hits, std::ranges::greater{}, &search_hit::rank);
    return found.hits;
}

std::string label(const messages::agent_passage& p) {
    std::string where = p.title;
    for (const auto& h : p.heading_path)
        where += " › " + h;
    return std::string(p.kind == messages::hit_kind::work_history ? "(work history) "
                                                                    : "(knowledge) ") +
           where;
}

}

std::vector<std::string> agent_keywords(std::string_view question) {
    static const std::regex word(R"([A-Za-z0-9][A-Za-z0-9.+_'-]*[A-Za-z0-9+]|[A-Za-z0-9])");
    std::vector<std::string> out;
    const std::string text(question);
    for (auto it = std::sregex_iterator(text.begin(), text.end(), word);
         it != std::sregex_iterator(); ++it) {
        auto w = lower(it->str());
        if (w.ends_with("'s"))
            w.resize(w.size() - 2);
        if (!w.empty() && !std::ranges::contains(stop_words, w) && !std::ranges::contains(out, w))
            out.push_back(std::move(w));
    }
    return out;
}

std::vector<std::string> agent_clauses(std::string_view question) {
    static const std::regex join(
        R"(,?\s+and\s+(?=(?:what|which|how|where|why|who|when|does|do|is|are)\b))",
        std::regex::icase);
    std::vector<std::string> out;
    const std::string text(question);
    for (auto it = std::sregex_token_iterator(text.begin(), text.end(), join, -1);
         it != std::sregex_token_iterator(); ++it) {
        if (it->str().find_first_not_of(" \t\n") == std::string::npos)
            continue;
        if (out.size() + 1 == max_clauses) {
            out.emplace_back(it->first, text.end());
            break;
        }
        out.push_back(it->str());
    }
    return out;
}

std::optional<document_section> agent_section(std::span<const document_section> sections,
                                              const search_hit& hit) {
    const auto own = std::ranges::find(sections, hit.anchor, &document_section::anchor);
    const bool weak = own == sections.end() || own->text.size() < weak_section_bytes ||
                      weak_heading(hit.heading_path);
    auto chosen = own;
    if (weak)
        chosen = std::ranges::find_if(sections, [](const document_section& s) {
            return !s.heading_path.empty() && s.text.size() >= weak_section_bytes &&
                   !weak_heading(s.heading_path);
        });
    if (chosen == sections.end())
        return std::nullopt;
    auto out = *chosen;
    out.text = cut(out.text, passage_bytes);
    return out;
}

agent_retrieval agent_retrieve(std::string_view question, const agent_search& search,
                               const agent_sections& sections,
                               std::string_view previous_question) {
    agent_retrieval out;
    std::vector<std::vector<search_hit>> ranked;
    auto searched = std::string(question);
    if (agent_keywords(searched).empty() &&
        !agent_keywords(previous_question).empty())
        searched = std::string(previous_question);
    const auto clauses = agent_clauses(searched);
    for (const auto& clause : clauses)
        ranked.push_back(
            search_relaxed(clause, search, max_queries / clauses.size(), out.queries));
    std::vector<search_hit> hits;
    for (std::size_t i = 0;; ++i) {
        bool any = false;
        for (const auto& group : ranked)
            if (i < group.size()) {
                hits.push_back(group[i]);
                any = true;
            }
        if (!any)
            break;
    }
    for (const auto& h : hits) {
        if (out.passages.size() == max_passages)
            break;
        const auto all = sections(h);
        const auto section = agent_section(all, h);
        if (!section)
            continue;
        const bool seen = std::ranges::any_of(out.passages, [&](const agent_passage_text& p) {
            return p.given.org_id == h.org_id && p.given.anchor == section->anchor;
        });
        if (seen)
            continue;
        agent_passage_text p;
        p.given.number = static_cast<std::uint32_t>(out.passages.size() + 1);
        p.given.org_id = h.org_id;
        p.given.title = h.title;
        p.given.type = h.type;
        p.given.path = h.path;
        p.given.heading_path = section->heading_path;
        p.given.anchor = section->anchor;
        p.given.kind =
            messages::hit_kind_of(h.kind).value_or(messages::hit_kind::knowledge);
        p.text = section->text;
        out.passages.push_back(std::move(p));
    }
    return out;
}

messages::agent_passages_event agent_passages_event_of(const agent_retrieval& found,
                                                         std::uint32_t retrieval_ms) {
    messages::agent_passages_event out;
    out.queries = found.queries;
    out.retrieval_ms = retrieval_ms;
    for (const auto& p : found.passages)
        out.passages.push_back(p.given);
    return out;
}

std::string neutralise_citations(std::string_view answer) {
    static const std::regex group(R"(\[(\d+(?:\s*,\s*\d+)*)\])");
    return std::regex_replace(std::string(answer), group, "[cited earlier]");
}

std::vector<agent_exchange> agent_history_window(std::span<const agent_exchange> turns,
                                                 std::size_t max_turns,
                                                 std::size_t max_chars) {
    std::vector<agent_exchange> out;
    std::size_t bytes = 0;
    for (auto it = turns.rbegin(); it != turns.rend() && out.size() < max_turns; ++it) {
        const auto answer = neutralise_citations(it->answer);
        if (answer.empty())
            continue;
        const auto size = it->question.size() + answer.size();
        if (out.empty() ? size > max_chars : bytes + size > max_chars)
            break;
        out.push_back({it->question, answer});
        bytes += size;
    }
    std::ranges::reverse(out);
    return out;
}

std::uint32_t agent_history_bytes(std::span<const agent_exchange> exchanges) {
    std::uint32_t bytes = 0;
    for (const auto& e : exchanges)
        bytes += static_cast<std::uint32_t>(e.question.size() + e.answer.size());
    return bytes;
}

std::size_t agent_history_budget(std::uint32_t context_tokens, std::size_t prompt_bytes,
                                 std::uint32_t max_answer_tokens, std::size_t slack) {
    constexpr std::size_t bytes_per_token = 4;
    constexpr std::size_t ceiling = 24000;
    if (context_tokens <= max_answer_tokens)
        return 0;
    const auto room =
        static_cast<std::size_t>(context_tokens - max_answer_tokens) * bytes_per_token;
    if (room <= prompt_bytes + slack)
        return 0;
    return std::min(ceiling, room - prompt_bytes - slack);
}

agent_prompt agent_prompt_for(std::string_view question,
                              std::span<const agent_passage_text> passages,
                              std::span<const agent_exchange> history) {
    agent_prompt out;
    if (passages.empty())
        out.system = history.empty() ? std::string(no_match_rules)
                                     : std::string(no_match_history_rules);
    else
        out.system = knowledge_rules;
    for (const auto& e : history) {
        out.history.push_back({"user", e.question});
        out.history.push_back({"assistant", neutralise_citations(e.answer)});
    }
    if (passages.empty()) {
        out.user = "Question: " + std::string(question);
        return out;
    }
    std::string user = "Passages:\n\n";
    for (const auto& p : passages)
        user += "[" + std::to_string(p.given.number) + "] " + label(p.given) + "\n" + p.text +
                "\n\n";
    const bool only_history = std::ranges::all_of(passages, [](const agent_passage_text& p) {
        return p.given.kind == messages::hit_kind::work_history;
    });
    if (only_history)
        user += "Every passage is work history, so begin your answer with \"From the work "
                "history:\".\n\n";
    user += "Question: " + std::string(question);
    out.user = std::move(user);
    return out;
}

std::string agent_chat_body(const agent_prompt& prompt) {
    auto doc = db::codec::json_document::make_object();
    auto root = doc.root();
    auto messages = root.add_array("messages");
    auto system = messages.push_object();
    system.set("role", "system");
    system.set("content", prompt.system);
    for (const auto& m : prompt.history) {
        auto message = messages.push_object();
        message.set("role", m.role);
        message.set("content", m.content);
    }
    auto user = messages.push_object();
    user.set("role", "user");
    user.set("content", prompt.user);
    root.set("stream", true);
    root.add_object("stream_options").set("include_usage", true);
    root.set("temperature", 0.1);
    root.set("top_k", std::int64_t{50});
    root.set("repeat_penalty", 1.1);
    root.set("seed", std::int64_t{42});
    root.set("max_tokens", static_cast<std::int64_t>(answer_token_cap));
    root.add_object("chat_template_kwargs").set("enable_thinking", true);
    return doc.write();
}

agent_citations agent_cite(std::string_view answer, std::size_t passages) {
    static const std::regex group(R"(\[(\d+(?:\s*,\s*\d+)*)\])");
    static const std::regex number(R"(\d+)");
    agent_citations out;
    const std::string text(answer);
    for (auto g = std::sregex_iterator(text.begin(), text.end(), group);
         g != std::sregex_iterator(); ++g) {
        const auto inner = (*g)[1].str();
        for (auto n = std::sregex_iterator(inner.begin(), inner.end(), number);
             n != std::sregex_iterator(); ++n) {
            std::uint32_t value = 0;
            const auto digits = n->str();
            const auto [end, ec] =
                std::from_chars(digits.data(), digits.data() + digits.size(), value);
            if (ec != std::errc{}) {
                value = UINT32_MAX;
            }
            auto& into = value >= 1 && value <= passages ? out.cited : out.dropped;
            if (!std::ranges::contains(out.cited, value) && !std::ranges::contains(out.dropped, value))
                into.push_back(value);
        }
    }
    return out;
}

std::string agent_event(std::string_view name, std::string_view data) {
    return "event: " + std::string(name) + "\ndata: " + std::string(data) + "\n\n";
}

}
