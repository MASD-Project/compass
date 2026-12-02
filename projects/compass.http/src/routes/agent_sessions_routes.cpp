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
#include "compass.http/routes/agent_sessions_routes.hpp"

#include <string_view>
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"

namespace compass::http::routes {

namespace {

compass::http::messages::create_agent_session_request bind_create_agent_session(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::create_agent_session_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.finish();
    return r;
}

}

void add_create_agent_session(net::router& r, create_agent_session_handler h) {
    r.add_route(r.post("/v1/{environment}/agent/sessions")
        .summary("Create a conversation with the compass agent")
        .description("Makes a conversation in the caller's environment, subject and view. Its title is the given one, trimmed and at most 200 code points, else it is untitled until the first question names it.")
        .catalogue("create_agent_session", "documents", "agent_session", true)
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::create_agent_session_request>()
        .input<compass::http::messages::create_agent_session_request>()
        .response<compass::http::messages::create_agent_session_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::create_agent_session_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_create_agent_session(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::list_agent_sessions_request bind_list_agent_sessions(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::list_agent_sessions_request r;
    b.path("environment", r.environment);
    b.query("limit", r.limit, false);
    b.query("offset", r.offset, false);
    b.finish();
    return r;
}

}

void add_list_agent_sessions(net::router& r, list_agent_sessions_handler h) {
    r.add_route(r.get("/v1/{environment}/agent/sessions")
        .summary("List the caller's conversations with the compass agent")
        .description("The caller's conversations in an environment and view, most recently changed first.")
        .catalogue("list_agent_sessions", "documents", "agent_session", false)
        .caller(domain::caller_need::subject)
        .query_param("limit", "integer", "", false, "At most 100.")
        .query_param("offset", "integer", "", false, "")
        .input<compass::http::messages::list_agent_sessions_request>()
        .response<compass::http::messages::list_agent_sessions_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::list_agent_sessions_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_list_agent_sessions(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_agent_session_request bind_get_agent_session(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_agent_session_request r;
    b.path("environment", r.environment);
    b.path("session", r.session);
    b.finish();
    return r;
}

}

void add_get_agent_session(net::router& r, get_agent_session_handler h) {
    r.add_route(r.get("/v1/{environment}/agent/sessions/{session}")
        .summary("Read a conversation with the compass agent")
        .description("A conversation and its turns, oldest first, as they were stored: the retrieval event, the answer, and the done or failure event the stream sent. A conversation of another subject or view answers as absent.")
        .catalogue("get_agent_session", "documents", "agent_session", false)
        .caller(domain::caller_need::subject)
        .input<compass::http::messages::get_agent_session_request>()
        .response<compass::http::messages::get_agent_session_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_agent_session_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_get_agent_session(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::delete_agent_session_request bind_delete_agent_session(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::delete_agent_session_request r;
    b.path("environment", r.environment);
    b.path("session", r.session);
    b.finish();
    return r;
}

}

void add_delete_agent_session(net::router& r, delete_agent_session_handler h) {
    r.add_route(r.delete_("/v1/{environment}/agent/sessions/{session}")
        .summary("Delete a conversation with the compass agent")
        .description("Deletes a conversation and its turns. A conversation of another subject or view is not deleted, and answers as absent.")
        .catalogue("delete_agent_session", "documents", "agent_session", true)
        .destructive()
        .idempotent()
        .caller(domain::caller_need::subject)
        .no_body()
        .input<compass::http::messages::delete_agent_session_request>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::delete_agent_session_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_delete_agent_session(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::agent_session_ask_request bind_ask_agent_session(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::agent_session_ask_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.path("session", r.session);
    b.finish();
    return r;
}

}

void add_ask_agent_session(net::router& r, ask_agent_session_handler h) {
    r.add_route(r.post("/v1/{environment}/agent/sessions/{session}/ask")
        .summary("Ask the compass agent in a conversation")
        .description("Asks a question in a conversation and answers it as the stateless route does, as server-sent events. The question is written as a streaming turn before the stream opens; the answer is written by the stream's terminal sink, off the connection's thread. A conversation of another subject or view answers as absent, and no stream opens.")
        .catalogue("ask_agent_session", "documents", "agent_session", true)
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::agent_session_ask_request>()
        .input<compass::http::messages::agent_session_ask_request>()
        .no_tool()
        .stream()
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_ask_agent_session(req)); }));
        })
        .build());
}

}
