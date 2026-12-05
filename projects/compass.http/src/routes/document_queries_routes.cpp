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
#include "compass.http/routes/document_queries_routes.hpp"

#include <string_view>
#include "compass.http/net/answer.hpp"
#include "compass.http/net/binding.hpp"

namespace compass::http::routes {

namespace {

compass::http::messages::search_request bind_search_documents(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::search_request r;
    b.path("environment", r.environment);
    b.query("q", r.q, true);
    b.query("type", r.filter.type, false);
    b.query("tag", r.filter.tags, false);
    b.query("state", r.filter.state, false);
    b.query("sprint", r.filter.sprint, false);
    b.query("level", r.filter.level, false);
    b.query("audience", r.filter.audience, false);
    b.query("keyword", r.filter.keywords, false);
    b.query("property", r.filter.properties, false);
    b.query("limit", r.limit, false);
    b.query("offset", r.offset, false);
    b.finish();
    return r;
}

}

void add_search_documents(net::router& r, search_documents_handler h) {
    r.add_route(r.get("/v1/{environment}/search")
        .summary("Search the documents")
        .description("Sections of an environment's documents matching a web-style query, best first, inside the caller's view.")
        .catalogue("search_documents", "documents", "document", false)
        .caller(domain::caller_need::view)
        .query_param("q", "string", "", true, "The query, in websearch_to_tsquery syntax: words, \"phrases\", or, -exclusions. An empty query matches nothing.")
        .query_param("type", "string", "", false, "Only documents of this #+type:.")
        .query_array("tag", "string", false, "Only documents carrying every one of these file tags.")
        .query_param("state", "string", "", false, "Only documents in this state.")
        .query_param("sprint", "string", "", false, "Only documents of this sprint, named by its :ID:, its title or its directory, as get_sprint_state names it.")
        .query_param("level", "string", "", false, "Only documents of this #+level:.")
        .query_param("audience", "string", "", false, "Only documents for this audience.")
        .query_array("keyword", "string", false, "Only documents whose keyword holds the value, each written name:value and split at the first colon.")
        .query_array("property", "string", false, "Only documents whose top-level property holds the value, each written NAME:value and split at the first colon.")
        .query_param("limit", "integer", "", false, "The most hits to answer, at most 100; a larger limit is refused as invalid.")
        .query_param("offset", "integer", "", false, "How many hits to skip, for the next page.")
        .input<compass::http::messages::search_request>()
        .response<compass::http::messages::search_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::search_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_search_documents(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::facets_request bind_list_facets(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::facets_request r;
    b.path("environment", r.environment);
    b.query("q", r.q, false);
    b.query("type", r.filter.type, false);
    b.query("tag", r.filter.tags, false);
    b.query("state", r.filter.state, false);
    b.query("sprint", r.filter.sprint, false);
    b.query("level", r.filter.level, false);
    b.query("audience", r.filter.audience, false);
    b.query("keyword", r.filter.keywords, false);
    b.query("property", r.filter.properties, false);
    b.query("facet_keyword", r.keywords, false);
    b.query("facet_property", r.properties, false);
    b.finish();
    return r;
}

}

void add_list_facets(net::router& r, list_facets_handler h) {
    r.add_route(r.get("/v1/{environment}/facets")
        .summary("Count the filter values")
        .description("The values of each filter over the documents a query matches, with how many documents hold each, for a search page's filters.")
        .catalogue("list_facets", "documents", "document", false)
        .caller(domain::caller_need::view)
        .query_param("q", "string", "", false, "The query whose documents are counted, as search takes it; every document of the environment inside the view when absent or empty.")
        .query_param("type", "string", "", false, "Only documents of this #+type:.")
        .query_array("tag", "string", false, "Only documents carrying every one of these file tags.")
        .query_param("state", "string", "", false, "Only documents in this state.")
        .query_param("sprint", "string", "", false, "Only documents of this sprint, named by its :ID:, its title or its directory, as get_sprint_state names it.")
        .query_param("level", "string", "", false, "Only documents of this #+level:.")
        .query_param("audience", "string", "", false, "Only documents for this audience.")
        .query_array("keyword", "string", false, "Only documents whose keyword holds the value, each written name:value and split at the first colon.")
        .query_array("property", "string", false, "Only documents whose top-level property holds the value, each written NAME:value and split at the first colon.")
        .query_array("facet_keyword", "string", false, "The keywords whose values to count, besides the fixed facets.")
        .query_array("facet_property", "string", false, "The top-level properties whose values to count.")
        .input<compass::http::messages::facets_request>()
        .response<compass::http::messages::facets_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::facets_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_facets(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::list_documents_request bind_list_documents(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::list_documents_request r;
    b.path("environment", r.environment);
    b.query("type", r.filter.type, false);
    b.query("tag", r.filter.tags, false);
    b.query("state", r.filter.state, false);
    b.query("sprint", r.filter.sprint, false);
    b.query("level", r.filter.level, false);
    b.query("audience", r.filter.audience, false);
    b.query("keyword", r.filter.keywords, false);
    b.query("property", r.filter.properties, false);
    b.query("limit", r.limit, false);
    b.query("offset", r.offset, false);
    b.query("owner_field", r.owner_field, false);
    b.query("found_by_field", r.found_by_field, false);
    b.query("answered_heading", r.answered_heading, false);
    b.finish();
    return r;
}

}

void add_list_documents(net::router& r, list_documents_handler h) {
    r.add_route(r.get("/v1/{environment}/documents")
        .summary("List the documents")
        .description("The documents of an environment matching a filter, by path, a page at a time, inside the caller's view.")
        .catalogue("list_documents", "documents", "document", false)
        .caller(domain::caller_need::view)
        .query_param("type", "string", "", false, "Only documents of this #+type:.")
        .query_array("tag", "string", false, "Only documents carrying every one of these file tags.")
        .query_param("state", "string", "", false, "Only documents in this state.")
        .query_param("sprint", "string", "", false, "Only documents of this sprint, named by its :ID:, its title or its directory, as get_sprint_state names it.")
        .query_param("level", "string", "", false, "Only documents of this #+level:.")
        .query_param("audience", "string", "", false, "Only documents for this audience.")
        .query_array("keyword", "string", false, "Only documents whose keyword holds the value, each written name:value and split at the first colon.")
        .query_array("property", "string", false, "Only documents whose top-level property holds the value, each written NAME:value and split at the first colon.")
        .query_param("limit", "integer", "", false, "The most documents to answer, at most 100; a larger limit is refused as invalid.")
        .query_param("offset", "integer", "", false, "How many documents to skip, for the next page.")
        .query_param("owner_field", "string", "", false, "A * Status field whose value each summary carries as owner, such as the field that names the environment a report belongs to. A name of letters, digits, spaces, _ and -; any other is refused. Reading it scans each document's source at query time; a column filled at sync would replace it.")
        .query_param("found_by_field", "string", "", false, "A * Status field whose value each summary carries as found_by, such as the field that names the environment that found the break. Validated and read as owner_field is.")
        .query_param("answered_heading", "string", "", false, "A heading whose section, when it holds text, makes answered true, such as a report's Response. Validated and read as owner_field is.")
        .input<compass::http::messages::list_documents_request>()
        .response<compass::http::messages::list_documents_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::list_documents_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_documents(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_document_request bind_get_document(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_document_request r;
    b.path("environment", r.environment);
    b.path("id", r.id);
    b.finish();
    return r;
}

}

void add_get_document(net::router& r, get_document_handler h) {
    r.add_route(r.get("/v1/{environment}/documents/{id}")
        .summary("Read a document")
        .description("One document of an environment: its metadata and its org source, with what only the server knows for a reader that renders the org: each heading's stored anchor, each id:, file: and proj: link resolved inside the caller's view, and the address of each image.")
        .catalogue("get_document", "documents", "document", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::get_document_request>()
        .response<compass::http::messages::get_document_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_document_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_document(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::get_image_request bind_get_document_image(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::get_image_request r;
    b.path("environment", r.environment);
    b.path("id", r.id);
    b.path("link", r.link);
    b.finish();
    return r;
}

}

void add_get_document_image(net::router& r, get_document_image_handler h) {
    r.add_route(r.get("/v1/{environment}/documents/{id}/images/{link}")
        .summary("Read an image of a document")
        .description("An image a document shows, inside the caller's view. It is addressed through the document, by the link that shows it, never by a path: the link must be a file: or proj: link to an image inside the environment's checkout.")
        .catalogue("get_document_image", "documents", "document", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::get_image_request>()
        .response<compass::http::messages::get_image_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::get_image_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_document_image(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::backlinks_request bind_list_backlinks(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::backlinks_request r;
    b.path("environment", r.environment);
    b.path("id", r.id);
    b.finish();
    return r;
}

}

void add_list_backlinks(net::router& r, list_backlinks_handler h) {
    r.add_route(r.get("/v1/{environment}/documents/{id}/backlinks")
        .summary("Find what links to a document")
        .description("The documents of an environment that link to a document by its :ID:, one entry for each link, each with the path of headings down to where the link sits and the paragraph that holds it, inside the caller's view.")
        .catalogue("list_backlinks", "documents", "document", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::backlinks_request>()
        .response<compass::http::messages::backlinks_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::backlinks_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_backlinks(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::graph_request bind_get_graph(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::graph_request r;
    b.path("environment", r.environment);
    b.query("around", r.around, false);
    b.query("hops", r.hops, false);
    b.query("limit", r.limit, false);
    b.finish();
    return r;
}

}

void add_get_graph(net::router& r, get_graph_handler h) {
    r.add_route(r.get("/v1/{environment}/graph")
        .summary("Read the link graph")
        .description("The link graph of an environment inside the caller's view: its documents that have an :ID:, the id: links between them, and where the layout the last sync computed put each. With around, only the documents within hops links of that document, in either direction: the local graph of one document. At most limit documents are answered, the best linked first.")
        .catalogue("get_graph", "documents", "document", false)
        .caller(domain::caller_need::view)
        .query_param("around", "string", "", false, "The :ID: of the document whose neighbourhood to answer; the whole graph when absent. A document the environment does not hold in the view is refused as not_found.")
        .query_param("hops", "integer", "", false, "How many links from around a document may be, 1 to 4; another number is refused as invalid. Read only with around.")
        .query_param("limit", "integer", "", false, "The most documents to answer, 1 to 20,000; another number is refused as invalid. When the graph, or the neighbourhood of around, holds more, the answer keeps the best linked: those with the most edges in it, then the first by path, the around document before any other; and only the edges between the documents it keeps.")
        .input<compass::http::messages::graph_request>()
        .response<compass::http::messages::graph_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::graph_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_graph(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::list_environments_request bind_list_environments(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::list_environments_request r;
    b.finish();
    return r;
}

}

void add_list_environments(net::router& r, list_environments_handler h) {
    r.add_route(r.get("/v1/environments")
        .summary("List the environments")
        .description("Every environment of the repository in which the caller's view sees at least one document, by name, with when each was last synced. A view that sees none of an environment's documents is not told the environment exists, and a view that sees no documents at all gets an empty list.")
        .catalogue("list_environments", "documents", "environment", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::list_environments_request>()
        .response<compass::http::messages::list_environments_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::list_environments_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_list_environments(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::version_request bind_get_version(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::version_request r;
    b.finish();
    return r;
}

}

void add_get_version(net::router& r, get_version_handler h) {
    r.add_route(r.get("/v1/version")
        .summary("Show the service's version")
        .description("The API version the service answers and the version of compass serving it.")
        .catalogue("get_version", "documents", "service", false)
        .caller(domain::caller_need::view)
        .input<compass::http::messages::version_request>()
        .response<compass::http::messages::version_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::version_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::view,
                [&](const domain::caller& c) { return h(c, bind_get_version(req)); }));
        })
        .build());
}

namespace {

compass::http::messages::sync_request bind_sync_environment(const domain::http_request& req) {
    net::binding b(req);
    compass::http::messages::sync_request r;
    b.path("environment", r.environment);
    b.finish();
    return r;
}

}

void add_sync_environment(net::router& r, sync_environment_handler h) {
    r.add_route(r.post("/v1/{environment}/sync")
        .summary("Sync an environment")
        .description("Brings an environment's documents in the database up to date with its files, so the next read sees an edit made since the last sync. It runs the sync compass sync runs in the checkout the service serves from, and syncs only that checkout's environment: any other is refused as a conflict, since its files are in its own worktree.")
        .catalogue("sync_environment", "documents", "environment", true)
        .idempotent()
        .caller(domain::caller_need::subject)
        .no_body()
        .input<compass::http::messages::sync_request>()
        .response<compass::http::messages::sync_response>()
        .tool_call([h](const domain::caller& c, std::string_view arguments) {
            return net::call_tool<compass::http::messages::sync_request>(c, arguments, h);
        })
        .handler([h](const domain::http_request& req) {
            return net::ready(net::answer(req, domain::caller_need::subject,
                [&](const domain::caller& c) { return h(c, bind_sync_environment(req)); }));
        })
        .build());
}

}
