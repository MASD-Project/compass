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
#include "compass.http/routes/campaign_writes_routes.hpp"

#include <string_view>
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"

namespace compass::http::routes {

namespace {

compass::http::messages::start_run_request bind_start_run(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::start_run_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.finish();
    return r;
}

}

void add_start_run(net::router& r, start_run_handler h) {
    r.add_route(r.post("/v1/{environment}/runs")
        .summary("Start a test run")
        .description("Starts a run of a test scenario as an environment holds it, opening the campaign of its story there on the story's first run.")
        .catalogue("start_run", "qa", "run", true)
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::start_run_request>()
        .input<compass::http::messages::start_run_request>()
        .response<compass::http::messages::start_run_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::start_run_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_start_run(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::step_result_request bind_record_step_result(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::step_result_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.path("run", r.run);
    b.path("step_ord", r.step_ord);
    b.finish();
    return r;
}

}

void add_record_step_result(net::router& r, record_step_result_handler h) {
    r.add_route(r.put("/v1/{environment}/runs/{run}/steps/{step_ord}")
        .summary("Record a step's outcome")
        .description("Records, or replaces, the outcome of a step of an unfinished run.")
        .catalogue("record_step_result", "qa", "run", true)
        .destructive()
        .idempotent()
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::step_result_request>()
        .input<compass::http::messages::step_result_request>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::step_result_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_record_step_result(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::clear_step_result_request bind_clear_step_result(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::clear_step_result_request r;
    b.path("environment", r.environment);
    b.path("run", r.run);
    b.path("step_ord", r.step_ord);
    b.finish();
    return r;
}

}

void add_clear_step_result(net::router& r, clear_step_result_handler h) {
    r.add_route(r.delete_("/v1/{environment}/runs/{run}/steps/{step_ord}")
        .summary("Clear a step's outcome")
        .description("Clears the outcome, and the notes with it, recorded for a step of an unfinished run, so the step reads as not yet marked. Clearing a step with no outcome changes nothing. Its screenshots stay attached.")
        .catalogue("clear_step_result", "qa", "run", true)
        .destructive()
        .idempotent()
        .caller(domain::caller_need::subject)
        .no_body()
        .input<compass::http::messages::clear_step_result_request>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::clear_step_result_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_clear_step_result(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::finish_run_request bind_finish_run(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::finish_run_request r;
    b.path("environment", r.environment);
    b.path("run", r.run);
    b.finish();
    return r;
}

}

void add_finish_run(net::router& r, finish_run_handler h) {
    r.add_route(r.post("/v1/{environment}/runs/{run}/finish")
        .summary("Finish a test run")
        .description("Finishes an unfinished run with the outcome its step results give: failed when a step failed, blocked when one was blocked and none failed, passed otherwise.")
        .catalogue("finish_run", "qa", "run", true)
        .caller(domain::caller_need::subject)
        .no_body()
        .input<compass::http::messages::finish_run_request>()
        .response<compass::http::messages::finish_run_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::finish_run_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_finish_run(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::attach_request bind_attach_screenshot(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::attach_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.finish();
    return r;
}

}

void add_attach_screenshot(net::router& r, attach_screenshot_handler h) {
    r.add_route(r.post("/v1/{environment}/attachments")
        .summary("Attach a screenshot")
        .description("Attaches a screenshot to an unfinished run, at one of its steps or to the run as a whole, or to a note, storing its bytes once. Attaching the same bytes to the same place again changes only the caption.")
        .catalogue("attach_screenshot", "qa", "attachment", true)
        .destructive()
        .idempotent()
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::attach_request>()
        .max_body(16777216)
        .input<compass::http::messages::attach_request>()
        .response<compass::http::messages::attach_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::attach_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_attach_screenshot(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::add_note_request bind_add_note(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::add_note_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.path("campaign", r.campaign);
    b.finish();
    return r;
}

}

void add_add_note(net::router& r, add_note_handler h) {
    r.add_route(r.post("/v1/{environment}/campaigns/{campaign}/notes")
        .summary("Add a note to a campaign")
        .description("Adds an open note to a campaign, optionally naming a scenario and a step.")
        .catalogue("add_note", "qa", "note", true)
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::add_note_request>()
        .input<compass::http::messages::add_note_request>()
        .response<compass::http::messages::add_note_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::add_note_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_add_note(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::address_note_request bind_address_note(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::address_note_request r;
    b.body(r);
    b.path("environment", r.environment);
    b.path("note", r.note);
    b.finish();
    return r;
}

}

void add_address_note(net::router& r, address_note_handler h) {
    r.add_route(r.patch("/v1/{environment}/notes/{note}")
        .summary("Address a note")
        .description("Marks an open note addressed, with an optional reply.")
        .catalogue("address_note", "qa", "note", true)
        .caller(domain::caller_need::subject)
        .body<compass::http::messages::address_note_request>()
        .input<compass::http::messages::address_note_request>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::address_note_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_address_note(req)); }));
        })
        .build());
}

}
