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
#include "compass.http/routes/testing_queries_routes.hpp"

#include <string_view>
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"

namespace compass::http::routes {

namespace {

compass::http::messages::sprint_state_request bind_get_sprint_state(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::sprint_state_request r;
    b.path("environment", r.environment);
    b.query("sprint", r.sprint, false);
    b.finish();
    return r;
}

}

void add_get_sprint_state(net::router& r, get_sprint_state_handler h) {
    r.add_route(r.get("/v1/{environment}/sprint")
        .summary("Show a sprint's state")
        .description("A sprint's stories and the tasks of each, with their states, as an environment holds them.")
        .catalogue("get_sprint_state", "agile", "sprint", false)
        .caller(domain::caller_need::view)
        .query_param("sprint", "string", "", false, "The sprint's :ID: or title; the present sprint when absent.")
        .input<compass::http::messages::sprint_state_request>()
        .response<compass::http::messages::sprint_state_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::sprint_state_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_sprint_state(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::what_needs_testing_request bind_list_scenarios_to_test(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::what_needs_testing_request r;
    b.path("environment", r.environment);
    b.query("sprint", r.sprint, false);
    b.finish();
    return r;
}

}

void add_list_scenarios_to_test(net::router& r, list_scenarios_to_test_handler h) {
    r.add_route(r.get("/v1/{environment}/testing")
        .summary("Show what needs testing")
        .description("A sprint's stories, each story's test scenarios and each scenario's state from its latest finished run in an environment: untested, failed, passed or changed, with the open note counts. Untested, failed and changed need testing.")
        .catalogue("list_scenarios_to_test", "qa", "scenario", false)
        .caller(domain::caller_need::view)
        .query_param("sprint", "string", "", false, "The sprint's :ID: or title; the present sprint when absent.")
        .input<compass::http::messages::what_needs_testing_request>()
        .response<compass::http::messages::testing_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::what_needs_testing_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_scenarios_to_test(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::work_item_request bind_get_work_item(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::work_item_request r;
    b.path("environment", r.environment);
    b.path("id", r.id);
    b.finish();
    return r;
}

}

void add_get_work_item(net::router& r, get_work_item_handler h) {
    r.add_route(r.get("/v1/{environment}/work_items/{id}")
        .summary("Show a story or a task")
        .description("A story or a task with the sprint its story belongs to and its story's tasks, with their states, so a page that shows one work item need not know its sprint. A task's story is the first story its opening sentence links that names a sprint, else the first story it links, as the sprint board places it. A story that names several sprints belongs to the STARTED one, else to the one created last.")
        .catalogue("get_work_item", "agile", "work_item", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::work_item_request>()
        .response<compass::http::messages::work_item_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::work_item_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_work_item(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::backlog_request bind_list_backlog(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::backlog_request r;
    b.path("environment", r.environment);
    b.finish();
    return r;
}

}

void add_list_backlog(net::router& r, list_backlog_handler h) {
    r.add_route(r.get("/v1/{environment}/backlog")
        .summary("Show the product backlog")
        .description("The product backlog of doc/agile/product_backlog/ by bucket: each page of type capture directly in a bucket's directory and each story.org of type story one directory down, the last updated first.")
        .catalogue("list_backlog", "agile", "backlog", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::backlog_request>()
        .response<compass::http::messages::backlog_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::backlog_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_backlog(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::sprint_charts_request bind_get_sprint_charts(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::sprint_charts_request r;
    b.path("environment", r.environment);
    b.query("sprint", r.sprint, false);
    b.finish();
    return r;
}

}

void add_get_sprint_charts(net::router& r, get_sprint_charts_handler h) {
    r.add_route(r.get("/v1/{environment}/sprint/charts")
        .summary("Show a sprint's charts")
        .description("The four sprint charts of a sprint, computed from what sync stored when asked: stories done in each sprint of the environment, the burn-up of tasks done against the sprint's tasks, tasks done on each day of the sprint and tasks by state, with each task the story tables and the task pages disagree on.")
        .catalogue("get_sprint_charts", "agile", "sprint", false)
        .caller(domain::caller_need::view)
        .query_param("sprint", "string", "", false, "The sprint's :ID:, title or directory; the present sprint when absent.")
        .input<compass::http::messages::sprint_charts_request>()
        .response<compass::http::messages::sprint_charts_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::sprint_charts_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_sprint_charts(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_run_request bind_get_run(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_run_request r;
    b.path("environment", r.environment);
    b.path("run", r.run);
    b.finish();
    return r;
}

}

void add_get_run(net::router& r, get_run_handler h) {
    r.add_route(r.get("/v1/{environment}/runs/{run}")
        .summary("Read a test run")
        .description("A run, finished or not, with the steps of the definition it tests and the outcome recorded for each so far.")
        .catalogue("get_run", "qa", "run", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::get_run_request>()
        .response<compass::http::messages::get_run_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_run_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_run(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::list_notes_request bind_list_notes(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::list_notes_request r;
    b.path("environment", r.environment);
    b.path("campaign", r.campaign);
    b.finish();
    return r;
}

}

void add_list_notes(net::router& r, list_notes_handler h) {
    r.add_route(r.get("/v1/{environment}/campaigns/{campaign}/notes")
        .summary("List a campaign's notes")
        .description("A campaign's notes, open and addressed, oldest first.")
        .catalogue("list_notes", "qa", "note", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::list_notes_request>()
        .response<compass::http::messages::list_notes_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::list_notes_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_notes(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_attachment_request bind_get_attachment(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_attachment_request r;
    b.path("environment", r.environment);
    b.path("attached", r.attached);
    b.finish();
    return r;
}

}

void add_get_attachment(net::router& r, get_attachment_handler h) {
    r.add_route(r.get("/v1/{environment}/attachments/{attached}")
        .summary("Read an attached screenshot")
        .description("A screenshot attached to a run or a note of the environment, inside the caller's view: the view must hold the run's scenario, or the note's scenario, or the story of the note's campaign.")
        .catalogue("get_attachment", "qa", "attachment", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::get_attachment_request>()
        .response<compass::http::messages::get_attachment_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_attachment_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_attachment(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_scenario_request bind_get_scenario(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_scenario_request r;
    b.path("environment", r.environment);
    b.path("id", r.id);
    b.finish();
    return r;
}

}

void add_get_scenario(net::router& r, get_scenario_handler h) {
    r.add_route(r.get("/v1/{environment}/scenarios/{id}")
        .summary("Show a test scenario and its runs")
        .description("A test scenario as an environment holds it, with its story, its task, its target, how many steps its current definition has, its state as list_scenarios_to_test gives it and every run of it in the environment, finished or not, newest first, so a tester finds an earlier run or one to resume.")
        .catalogue("get_scenario", "qa", "scenario", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::get_scenario_request>()
        .response<compass::http::messages::get_scenario_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_scenario_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_scenario(req)); }));
        })
        .build());
}

}
