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
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_http_routes.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.http/routes/agent_routes.hpp"

#include <string_view>
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"

namespace compass::http::routes {

namespace {

compass::http::messages::agent_request bind_get_agent_answer(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::agent_request r;
    b.path("environment", r.environment);
    b.query("q", r.q, true);
    b.finish();
    return r;
}

}

void add_get_agent_answer(net::router& r, get_agent_answer_handler h) {
    r.add_route(r.get("/v1/{environment}/agent")
        .summary("Ask the compass agent")
        .description("A question answered from the environment's documents inside the caller's view, as server-sent events (text/event-stream), each event's data one line of JSON: passages once, an agent_passages_event, the sections handed to the model; thought, an agent_thought_event, for each piece of the model's reasoning as it thinks; token, an agent_token_event, for each piece of the answer as the model writes it; then done, an agent_done_event, with the citations, timings and context the answer used, or failure, an agent_failure_event, when the model's server cannot answer. A line that begins with a colon is a comment, sent every 15 seconds while the model is silent, and carries nothing. When no section matches, the model is still asked, and tells the user no document matched. A question searches at most twelve times. Four questions are answered at once; one more is refused with 503 busy.")
        .catalogue("get_agent_answer", "documents", "agent", false)
        .caller(domain::caller_need::view)
        .query_param("q", "string", "", true, "The question, at most 500 characters, counted as code points; an empty or longer one is refused as invalid.")
        .input<compass::http::messages::agent_request>()
        .no_tool()
        .stream()
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_agent_answer(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::agent_status_request bind_get_agent(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::agent_status_request r;
    b.finish();
    return r;
}

}

void add_get_agent(net::router& r, get_agent_handler h) {
    r.add_route(r.get("/v1/agent")
        .summary("Show the compass agent's model")
        .description("The model the agent answers with, whether its server answers, and how to start the server when it does not. Only a caller who runs the service, by the view a request without a gateway is given or a view of every document, is told server, detail and start; for any other they are empty.")
        .catalogue("get_agent", "documents", "agent", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::agent_status_request>()
        .response<compass::http::messages::agent_status_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::agent_status_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_agent(req)); }));
        })
        .build());
}

}
