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
#ifndef COMPASS_HTTP_OPS_AGENT_HPP
#define COMPASS_HTTP_OPS_AGENT_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "compass.db/types/search.hpp"
#include "compass.http/messages/agent_protocol.hpp"

namespace compass::http::ops {

/**
 * @brief A section handed to the model: how the stream names it, and its
 * text as the prompt gives it.
 */
struct agent_passage_text {
    messages::agent_passage given;
    std::string text;
};

/**
 * @brief What the agent found for a question: the searches it ran, in
 * order, and the passages it hands the model, numbered from 1.
 */
struct agent_retrieval {
    std::vector<std::string> queries;
    std::vector<agent_passage_text> passages;
};

/// Runs one search of the environment, a query in websearch syntax.
using agent_search = std::function<std::vector<db::types::search_hit>(const std::string& query)>;

/// Reads the sections of the document a hit is in.
using agent_sections =
    std::function<std::vector<db::types::document_section>(const db::types::search_hit& hit)>;

/**
 * @brief The words of @p question worth searching for, lower case, in
 * order and once each: the question less its function words, a trailing
 * 's, and "compass", which every document matches.
 */
[[nodiscard]] std::vector<std::string> agent_keywords(std::string_view question);

/**
 * @brief The parts of a compound question, "How do I X, and what is Y?",
 * each searched on its own; the question itself when it has one part. At
 * most three: the third holds whatever follows the second.
 */
[[nodiscard]] std::vector<std::string> agent_clauses(std::string_view question);

/**
 * @brief The section a hit's passage gives: the hit's own, found by its
 * anchor, which is unique in a document where a heading path is not, or,
 * when that has almost no text or is a list such as See also or PRs, the
 * document's first section under a heading with text. Its text is cut at a
 * word near 900 bytes. Nothing when the document has no such section.
 */
[[nodiscard]] std::optional<db::types::document_section>
agent_section(std::span<const db::types::document_section> sections,
              const db::types::search_hit& hit);

/**
 * @brief The passages for @p question: each clause's keywords searched
 * together, and while fewer than three sections match, again with each run
 * of one keyword left out, then of two; the clauses' hits interleaved best
 * first; one passage per section, at most five. A question costs at most
 * twelve searches however long it is, shared evenly between its clauses.
 */
[[nodiscard]] agent_retrieval agent_retrieve(std::string_view question, const agent_search& search,
                                             const agent_sections& sections);

/**
 * @brief The metadata-only =passages= event the stream sends and the session
 * stores, so a restore cannot drift from the live answer.
 */
[[nodiscard]] messages::agent_passages_event agent_passages_event_of(
    const agent_retrieval& found, std::uint32_t retrieval_ms);

/**
 * @brief One exchange of a session, as the model's history gives it: the
 * question as it was asked and the answer as it settled.
 */
struct agent_exchange {
    std::string question;
    std::string answer;

    friend bool operator==(const agent_exchange&, const agent_exchange&) = default;
};

/**
 * @brief The chat the model answers: the system prompt, which tells the
 * model what knowledge and work history are, or, when there are no
 * passages, to tell the user no document matched; and the user's message,
 * the numbered passages, each labelled, then the question. When every
 * passage is work history, the message asks the answer to begin by saying
 * so.
 */
struct agent_prompt {
    std::string system;
    std::string user;
};

[[nodiscard]] agent_prompt agent_prompt_for(std::string_view question,
                                            std::span<const agent_passage_text> passages);

/**
 * @brief The body of llama-server's /v1/chat/completions request for
 * @p prompt: streamed, with the prototype's sampling and at most 400
 * tokens.
 */
[[nodiscard]] std::string agent_chat_body(const agent_prompt& prompt);

/**
 * @brief The passage numbers @p answer names as [n] or [n, m], once each in
 * the order first named: cited when 1 to @p passages, dropped otherwise.
 */
struct agent_citations {
    std::vector<std::uint32_t> cited;
    std::vector<std::uint32_t> dropped;
};

[[nodiscard]] agent_citations agent_cite(std::string_view answer, std::size_t passages);

/// One server-sent event: its name and its data, one line of JSON.
[[nodiscard]] std::string agent_event(std::string_view name, std::string_view data);

}

#endif
