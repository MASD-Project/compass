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
#include "compass.http/app/service.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <boost/asio/ip/address.hpp>
#include "compass.db/codec/json_document.hpp"
#include "compass.db/codec/wire_traits_fwd.hpp"
#include "compass.db/query/graph.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.db/query/search.hpp"
#include "compass.db/query/testing.hpp"
#include "compass.http/agent/llama.hpp"
#include "compass.http/domain/refusal.hpp"
#include "compass.http/mcp/endpoint.hpp"
#include "compass.http/mcp/route_tools.hpp"
#include "compass.http/net/answer.hpp"
#include "compass.http/openapi/document.hpp"
#include "compass.http/ops/agent.hpp"
#include "compass.http/ops/views.hpp"
#include "compass.http/query/convert.hpp"
#include "compass.http/query/reads.hpp"
#include "compass.http/query/sessions.hpp"
#include "compass.http/query/writes.hpp"
#include "compass.http/routes/agent_routes.hpp"
#include "compass.http/routes/agent_sessions_routes.hpp"
#include "compass.http/routes/campaign_writes_routes.hpp"
#include "compass.http/routes/document_queries_routes.hpp"
#include "compass.http/routes/testing_queries_routes.hpp"

namespace compass::http::app {

namespace {

using compass::db::codec::json_document;
using domain::refusal;
using domain::http_status;

/**
 * @brief The refusal that answers @p e, by its reason.
 */
refusal refusal_of(const query::rejected_write& e) {
    using enum query::rejected_write::reason;
    switch (e.why()) {
    case not_found: return refusal::not_found(e.what());
    case conflict: return {http_status::conflict, "conflict", e.what()};
    case no_subject: return {http_status::unauthorized, "no_subject", e.what()};
    case invalid: break;
    }
    return refusal::invalid(e.what());
}

/**
 * @brief Runs @p query, answering the queries' failures as the service's
 * refusals.
 */
template <typename Query>
auto refusing(Query&& query) {
    try {
        return query();
    } catch (const query::rejected_write& e) {
        throw refusal_of(e);
    } catch (const db::query::unknown_environment& e) {
        throw refusal(http_status::not_found, "unknown_environment",
                      std::string("The database holds ") + e.what() + ".");
    } catch (const db::query::unknown_sprint& e) {
        throw refusal(http_status::not_found, "unknown_sprint", e.what());
    }
}

constexpr std::uint32_t max_limit = 100;

constexpr std::int32_t max_hops = 4;

constexpr std::uint32_t max_graph_limit = 20000;

constexpr std::size_t max_question = 500;

constexpr unsigned max_agent_streams = 4;

/// @throws db::query::unknown_environment when the database holds no @p name.
void require_environment(db::io::connection& c, const std::string& name) {
    static_cast<void>(db::query::find_environment(c, name));
}

std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(
        text, [](unsigned char c) { return (c & 0xC0) != 0x80; }));
}

/// @throws refusal busy when max_agent_streams are open.
agent::stream_slot take_stream_slot(const std::shared_ptr<std::atomic<unsigned>>& open) {
    if (open->fetch_add(1) >= max_agent_streams) {
        --*open;
        throw refusal(http_status::service_unavailable, "busy",
                      "The agent is answering " + std::to_string(max_agent_streams) +
                          " questions, as many as it takes at once; ask again in a moment.");
    }
    return {nullptr, [open](void*) { --*open; }};
}

/// @throws refusal invalid when @p limit is above max_limit.
std::uint32_t within_ceiling(std::uint32_t limit) {
    if (limit > max_limit)
        throw refusal::invalid("The parameter limit is at most " + std::to_string(max_limit) +
                               ", not " + std::to_string(limit) + ".");
    return limit;
}

/// Whether @p given is @p secret, in a time that does not depend on where they differ.
bool same_secret(std::string_view given, std::string_view secret) {
    const auto n = std::max(given.size(), secret.size());
    std::size_t diff = given.size() ^ secret.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto a = i < given.size() ? static_cast<unsigned char>(given[i]) : 0U;
        const auto b = i < secret.size() ? static_cast<unsigned char>(secret[i]) : 0U;
        diff |= a ^ b;
    }
    return diff == 0;
}

/**
 * @brief Whether @p host, a Host header, names this machine: localhost or a
 * loopback address, with or without a port. A page that reaches a local
 * service by DNS rebinding sends its own name.
 */
bool names_loopback(std::string_view host) {
    if (host.starts_with('[')) {
        const auto close = host.find(']');
        if (close == std::string_view::npos)
            return false;
        host = host.substr(1, close - 1);
    } else if (const auto colon = host.find(':');
               colon != std::string_view::npos && host.find(':', colon + 1) == std::string_view::npos) {
        host = host.substr(0, colon);
    }
    std::string name(host);
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return std::tolower(c); });
    if (name == "localhost")
        return true;
    boost::system::error_code ec;
    const auto address = boost::asio::ip::make_address(name, ec);
    return !ec && address.is_loopback();
}

std::string method_name(domain::http_method m) {
    switch (m) {
    case domain::http_method::get: return "GET";
    case domain::http_method::post: return "POST";
    case domain::http_method::put: return "PUT";
    case domain::http_method::patch: return "PATCH";
    case domain::http_method::delete_: return "DELETE";
    case domain::http_method::head: return "HEAD";
    case domain::http_method::options: return "OPTIONS";
    }
    return "UNKNOWN";
}

void add_schema(compass::db::codec::json_value into, std::string_view name,
                const std::string& schema) {
    if (schema.empty())
        return;
    if (auto parsed = json_document::parse(schema))
        into.add(name, parsed->root());
}

}

connection_pool::connection_pool(std::string conninfo)
    : conninfo_(std::move(conninfo)) {}

connection_pool::lease::lease(connection_pool& pool, std::unique_ptr<db::io::connection> c)
    : pool_(pool)
    , c_(std::move(c)) {}

connection_pool::lease::~lease() {
    if (c_->broken())
        return;
    const std::lock_guard lock(pool_.mutex_);
    pool_.idle_.push_back(std::move(c_));
}

connection_pool::lease connection_pool::acquire() {
    {
        const std::lock_guard lock(mutex_);
        if (!idle_.empty()) {
            auto c = std::move(idle_.back());
            idle_.pop_back();
            return {*this, std::move(c)};
        }
    }
    auto c = std::make_unique<db::io::connection>(conninfo_);
    c->exec("SET statement_timeout = " + std::to_string(statement_timeout_ms));
    return {*this, std::move(c)};
}

void connection_pool::discard_idle() {
    const std::lock_guard lock(mutex_);
    idle_.clear();
}

service::service(types::settings s, connection_pool& pool,
                 std::optional<environment_sync> sync)
    : settings_(std::move(s))
    , pool_(pool)
    , sync_(std::move(sync))
    , writer_(std::make_shared<agent::turn_writer>(pool_)) {
    auto views = ops::compile_views(settings_.views);
    if (!views)
        throw std::runtime_error(views.error());
    views_ = std::move(*views);
}

const db::types::view_filter& service::view_of(const domain::caller& c) const {
    const auto it = views_.find(c.view);
    if (it == views_.end())
        throw refusal(http_status::unauthorized, "no_view",
                      "The view " + c.view + " is not one this service serves.");
    return it->second;
}

std::optional<domain::http_response> service::admit(domain::http_request& request,
                                                    bool opens_page) const {
    if (!settings_.gateway_secret.empty() &&
        !same_secret(request.get_header("Compass-Secret"), settings_.gateway_secret))
        return domain::http_response::api_error(http_status::forbidden, "forbidden",
                                                "The request does not carry the gateway's secret.");
    if (settings_.gateway_secret.empty()) {
        if (!names_loopback(request.get_header("Host")))
            return domain::http_response::api_error(
                http_status::forbidden, "forbidden",
                "A service with no gateway answers only a Host of localhost or a loopback "
                "address.");
        if (const auto why = opens_page ? std::nullopt : from_another_site(request))
            return domain::http_response::api_error(
                http_status::forbidden, "forbidden",
                "A service with no gateway answers no page of another site: " + *why + ".");
    }
    if (settings_.local_view && request.get_header("Compass-View").empty()) {
        request.headers["compass-view"] = *settings_.local_view;
        if (request.get_header("Compass-Subject").empty())
            request.headers["compass-subject"] = settings_.local_subject;
    }
    const auto view = request.get_header("Compass-View");
    if (view.empty())
        return domain::http_response::api_error(http_status::unauthorized, "no_view",
                                                "The request names no view in Compass-View.");
    if (!views_.contains(view))
        return domain::http_response::api_error(
            http_status::unauthorized, "no_view",
            "The view " + view + " is not one this service serves.");
    return std::nullopt;
}

void service::add_agent_routes(net::router& r) {
    namespace m = messages;
    using db::io::connection;
    const auto open = std::make_shared<std::atomic<unsigned>>(0);
    constexpr std::size_t history_turns = 8;
    const auto require_question = [](const std::string& text) {
        if (text.find_first_not_of(" \t\r\n") == std::string::npos)
            throw refusal::invalid("The question is empty.");
        if (code_points(text) > max_question)
            throw refusal::invalid("The question is longer than " +
                                   std::to_string(max_question) + " characters.");
    };
    const auto retrieve = [](connection& conn, const std::string& environment,
                             const db::types::view_filter& view, std::string_view question,
                             std::string_view previous) {
        return ops::agent_retrieve(
            question,
            [&](const std::string& query) {
                db::types::search_request s;
                s.environment = environment;
                s.q = query;
                s.limit = 10;
                return db::query::search(conn, view, s).hits;
            },
            [&](const db::types::search_hit& hit) {
                return db::query::sections(conn, view, environment, hit.path);
            },
            previous);
    };

    const auto status = std::make_shared<agent::shared_status>(settings_.agent);
    routes::add_get_agent_answer(r, [this, open, require_question, retrieve, status](
                                         const domain::caller& c, const m::agent_request& q) {
        require_question(q.q);
        agent::answer_options options;
        options.names_server = runs_the_service(c);
        options.slot = take_stream_slot(open);
        options.context.context_tokens = status->get().context_tokens;
        const auto asked = std::chrono::steady_clock::now();
        const auto& view = view_of(c);
        auto found = refusing([&] {
            return pool_.read([&](connection& conn) {
                require_environment(conn, q.environment);
                return retrieve(conn, q.environment, view, q.q, {});
            });
        });
        const auto retrieval_ms = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - asked)
                .count());
        auto passages = ops::agent_passages_event_of(found, retrieval_ms);
        domain::http_response out;
        out.content_type = "text/event-stream";
        out.headers["Cache-Control"] = "no-cache";
        out.headers["X-Accel-Buffering"] = "no";
        out.body_awaitable = std::make_shared<agent::answer_stream>(
            settings_.agent, std::move(found), std::move(passages), q.q, std::vector<ops::agent_exchange>{},
            asked, std::move(options));
        return out;
    });
    routes::add_ask_agent_session(r, [this, open, require_question, retrieve, status](
                                          const domain::caller& c,
                                          const m::agent_session_ask_request& q) {
        require_question(q.q);
        agent::answer_options options;
        options.names_server = runs_the_service(c);
        options.slot = take_stream_slot(open);
        const auto asked = std::chrono::steady_clock::now();
        const auto& view = view_of(c);
        std::vector<ops::agent_exchange> history;
        std::uint32_t done_turns = 0;
        auto found = refusing([&] {
            return pool_.read([&](connection& conn) {
                require_environment(conn, q.environment);
                auto state = query::load_agent_session(conn, c, q.environment, q.session,
                                                       history_turns);
                if (!state)
                    throw refusal::not_found("The caller has no conversation " +
                                              std::to_string(q.session) + " in the environment " +
                                              q.environment + ".");
                auto retrieved = retrieve(conn, q.environment, view, q.q,
                    state->last_question);
                history = std::move(state->history);
                done_turns = state->done_turns;
                return retrieved;
            });
        });
        const auto retrieval_ms = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - asked)
                .count());
        auto passages = ops::agent_passages_event_of(found, retrieval_ms);
        const auto retrieval_json =
            db::codec::wire_traits<m::agent_passages_event>::write_json(passages);
        // The turn records the model and the window of the server that will
        // answer it; the settings stand in while the server does not say.
        const auto server = status->get();
        const auto& model =
            server.health == m::agent_health::ready ? server.model : settings_.agent.model;
        const auto context_tokens = server.context_tokens;
        const auto begun = refusing([&] {
            return pool_.write([&](connection& conn) {
                return query::begin_agent_turn(conn, c, q.environment, q.session, q.q,
                                               retrieval_json, model);
            });
        });
        const auto current = ops::agent_prompt_for(q.q, found.passages);
        const auto budget = ops::agent_history_budget(
            context_tokens, current.system.size() + current.user.size());
        auto window = ops::agent_history_window(history, history_turns, budget);
        const auto kept = static_cast<std::uint32_t>(window.size());
        options.context.context_tokens = context_tokens;
        options.context.history_budget = static_cast<std::uint32_t>(budget);
        options.context.history_turns = kept;
        options.context.history_bytes = ops::agent_history_bytes(window);
        options.context.dropped_turns = done_turns > kept ? done_turns - kept : 0;
        options.turn = begun.turn;
        options.sink = writer_;
        domain::http_response out;
        out.content_type = "text/event-stream";
        out.headers["Cache-Control"] = "no-cache";
        out.headers["X-Accel-Buffering"] = "no";
        out.body_awaitable = std::make_shared<agent::answer_stream>(
            settings_.agent, std::move(found), std::move(passages), q.q, std::move(window), asked,
            std::move(options));
        return out;
    });
    routes::add_get_agent(
        r, [this, status](const domain::caller& c, const m::agent_status_request&) {
            auto out = status->get();
            if (!runs_the_service(c)) {
                out.server.clear();
                out.detail.clear();
                out.start.clear();
            }
            return out;
        });
}

bool service::runs_the_service(const domain::caller& c) const {
    return c.view == settings_.local_view || ops::sees_every_document(view_of(c));
}

void service::add_read_routes(net::router& r) {
    namespace m = messages;
    using db::io::connection;
    routes::add_search_documents(r, [this](const domain::caller& c, const m::search_request& q) {
        within_ceiling(q.limit);
        return refusing([&] {
            return pool_.read([&](connection& conn) {
                return query::to_message(db::query::search(conn, view_of(c), query::to_db(q)));
            });
        });
    });
    routes::add_list_facets(r, [this](const domain::caller& c, const m::facets_request& q) {
        return refusing([&] {
            return pool_.read([&](connection& conn) {
                return query::to_message(db::query::facets(conn, view_of(c), query::to_db(q)));
            });
        });
    });
    routes::add_list_documents(
        r, [this](const domain::caller& c, const m::list_documents_request& q) {
            within_ceiling(q.limit);
            return refusing([&] {
                return pool_.read(
                    [&](connection& conn) { return query::list_documents(conn, view_of(c), q); });
            });
        });
    routes::add_get_document(r, [this](const domain::caller& c,
                                       const m::get_document_request& q) {
        return refusing([&] {
            const auto& view = view_of(c);
            return pool_.read([&](connection& conn) {
                const auto d = query::read_document(conn, view, q);
                if (!d)
                    throw refusal::not_found("The environment " + q.environment +
                                             " has no document " + q.id + " in this view.");
                m::get_document_response out;
                out.document = d->summary;
                out.synced_at = d->synced_at;
                out.body = d->source;
                auto refs = query::references(conn, view, q.environment, *d);
                out.anchors = std::move(refs.anchors);
                out.links = std::move(refs.links);
                out.images = std::move(refs.images);
                return out;
            });
        });
    });
    routes::add_get_document_image(r, [this](const domain::caller& c,
                                             const m::get_image_request& q) {
        return refusing([&] {
            auto out = pool_.read(
                [&](connection& conn) { return query::read_image(conn, view_of(c), q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment + " has no image " +
                                         std::to_string(q.link) + " of the document " + q.id +
                                         " in this view.");
            return std::move(*out);
        });
    });
    routes::add_list_backlinks(r, [this](const domain::caller& c,
                                         const m::backlinks_request& q) {
        return refusing([&] {
            auto out = pool_.read(
                [&](connection& conn) { return query::backlinks(conn, view_of(c), q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment +
                                         " has no document " + q.id + " in this view.");
            return std::move(*out);
        });
    });
    routes::add_list_environments(
        r, [this](const domain::caller& c, const m::list_environments_request&) {
            const auto& view = view_of(c);
            return pool_.read([&](connection& conn) { return query::list_environments(conn, view); });
        });
    routes::add_get_version(r, [this](const domain::caller& c, const m::version_request&) {
        static_cast<void>(view_of(c));
        return m::version_response{"v1", settings_.version};
    });
    routes::add_get_sprint_state(
        r, [this](const domain::caller& c, const m::sprint_state_request& q) {
            return refusing([&] {
                return pool_.read([&](connection& conn) {
                    return query::to_message(
                        db::query::sprint_state(conn, view_of(c), query::to_db(q)));
                });
            });
        });
    routes::add_get_sprint_charts(
        r, [this](const domain::caller& c, const m::sprint_charts_request& q) {
            return refusing([&] {
                return pool_.read([&](connection& conn) {
                    return query::to_message(
                        db::query::sprint_charts(conn, view_of(c), query::to_db(q)));
                });
            });
        });
    routes::add_get_graph(r, [this](const domain::caller& c, const m::graph_request& q) {
        if (q.hops < 1 || q.hops > max_hops)
            throw refusal::invalid("hops is " + std::to_string(q.hops) + "; it is 1 to " +
                                   std::to_string(max_hops) + ".");
        if (q.limit < 1 || q.limit > max_graph_limit)
            throw refusal::invalid("limit is " + std::to_string(q.limit) + "; it is 1 to " +
                                   std::to_string(max_graph_limit) + ".");
        return refusing([&] {
            const auto& view = view_of(c);
            const auto out = pool_.read([&](connection& conn) {
                db::io::transaction snapshot(conn, db::io::transaction::snapshot);
                return db::query::graph(conn, view, query::to_db(q));
            });
            if (!out)
                throw refusal::not_found("The environment " + q.environment +
                                         " has no document " + q.around.value_or("") +
                                         " in this view.");
            auto answer = query::to_message(*out);
            if (!ops::sees_every_document(view))
                answer.layout.reset();
            return answer;
        });
    });
    routes::add_list_scenarios_to_test(
        r, [this](const domain::caller& c, const m::what_needs_testing_request& q) {
            return refusing([&] {
                return pool_.read([&](connection& conn) {
                    return query::to_message(
                        db::query::what_needs_testing(conn, view_of(c), query::to_db(q)));
                });
            });
        });
    routes::add_get_work_item(
        r, [this](const domain::caller& c, const m::work_item_request& q) {
            return refusing([&] {
                auto out = pool_.read([&](connection& conn) {
                    return db::query::work_item(conn, view_of(c), query::to_db(q));
                });
                if (!out)
                    throw refusal::not_found("The environment " + q.environment +
                                             " has no story or task " + q.id + " in this view.");
                return query::to_message(*out);
            });
        });
    routes::add_list_backlog(r, [this](const domain::caller& c, const m::backlog_request& q) {
        return refusing([&] {
            return pool_.read([&](connection& conn) {
                return query::to_message(db::query::backlog(conn, view_of(c), query::to_db(q)));
            });
        });
    });
    routes::add_get_run(r, [this](const domain::caller& c, const m::get_run_request& q) {
        return refusing([&] {
            const auto& view = view_of(c);
            auto out = pool_.read([&](connection& conn) { return query::get_run(conn, view, q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment + " has no run " +
                                         std::to_string(q.run) + " in this view.");
            return std::move(*out);
        });
    });
    routes::add_get_attachment(r, [this](const domain::caller& c,
                                         const m::get_attachment_request& q) {
        return refusing([&] {
            const auto& view = view_of(c);
            auto out = pool_.read(
                [&](connection& conn) { return query::get_attachment(conn, view, q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment +
                                         " has no attachment " + std::to_string(q.attached) +
                                         " in this view.");
            return std::move(*out);
        });
    });
    routes::add_get_scenario(r, [this](const domain::caller& c,
                                       const m::get_scenario_request& q) {
        return refusing([&] {
            const auto& view = view_of(c);
            auto out = pool_.read(
                [&](connection& conn) { return query::get_scenario(conn, view, q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment +
                                         " has no scenario " + q.id + " in this view.");
            return std::move(*out);
        });
    });
    routes::add_list_notes(r, [this](const domain::caller& c, const m::list_notes_request& q) {
        return refusing([&] {
            const auto& view = view_of(c);
            auto out = pool_.read([&](connection& conn) { return query::list_notes(conn, view, q); });
            if (!out)
                throw refusal::not_found("The environment " + q.environment +
                                         " has no campaign " + std::to_string(q.campaign) +
                                         " in this view.");
            out->kinds = settings_.note_kinds;
            return std::move(*out);
        });
    });

    routes::add_list_agent_sessions(r, [this](const domain::caller& c,
                                              const m::list_agent_sessions_request& q) {
        within_ceiling(q.limit);
        return refusing([&] {
            return pool_.read(
                [&](connection& conn) { return query::list_agent_sessions(conn, c, q); });
        });
    });
    routes::add_get_agent_session(r, [this](const domain::caller& c,
                                            const m::get_agent_session_request& q) {
        return refusing([&] {
            auto out = pool_.read(
                [&](connection& conn) { return query::get_agent_session(conn, c, q); });
            if (!out)
                throw refusal::not_found("The caller has no conversation " +
                                         std::to_string(q.session) + " in the environment " +
                                         q.environment + ".");
            return std::move(*out);
        });
    });

    auto catalogue = r.get("/v1/catalogue")
                         .summary("List the service's operations")
                         .description("Every route's declaration and input schema, in the "
                                      "shape of ORE Studio's route_catalogue.")
                         .catalogue("get_catalogue", "documents", "service", false)
                         .caller(domain::caller_need::view)
                         .input<m::catalogue_request>()
                         .tool_call([&r](const domain::caller& c, std::string_view arguments) {
                             return net::call_tool<m::catalogue_request>(
                                 c, arguments, [&](const domain::caller&,
                                                   const m::catalogue_request&) {
                                     return domain::http_response::json(catalogue_json(r));
                                 });
                         })
                         .handler([&r](const domain::http_request& req) {
                             return net::ready(net::answer(
                                 req, domain::caller_need::view,
                                 [&](const domain::caller&) {
                                     return domain::http_response::json(catalogue_json(r));
                                 }));
                         })
                         .build();
    r.add_route(catalogue);
}

void service::add_mcp_routes(net::router& r) const {
    auto tools = std::make_shared<const mcp::route_tools>(r);
    auto served = std::make_shared<const mcp::endpoint>(
        std::move(tools), mcp::endpoint_options{.server_name = "compass serve",
                                                .server_version = settings_.version,
                                                .instructions = {},
                                                .local = settings_.gateway_secret.empty()});
    mcp::register_routes(served, r);
}

void service::add_openapi_routes(net::router& r) const {
    const openapi::api_info info{
        .title = "compass",
        .description = "compass's document service: search, documents, the sprint and the test "
                       "campaigns of each environment. On its own it answers a loopback caller "
                       "with no secret; behind ORE Studio's gateway every request carries the "
                       "gateway's secret in Compass-Secret and the caller's view in "
                       "Compass-View.",
        .version = settings_.version};
    const auto page = [](const domain::http_request& req, auto&& make) {
        return net::ready(net::answer(req, domain::caller_need::view,
                                      [&](const domain::caller&) { return make(); }));
    };
    r.add_route(r.get("/openapi.json")
                    .summary("Read the OpenAPI document")
                    .description("The OpenAPI 3.0.3 document of every route this service "
                                 "serves, from the same declarations as GET /v1/catalogue.")
                    .catalogue("get_openapi", "documents", "service", false)
                    .no_tool()
                    .caller(domain::caller_need::view)
                    .handler([&r, info, page](const domain::http_request& req) {
                        return page(req, [&] {
                            return domain::http_response::json(openapi::document_json(r, info));
                        });
                    })
                    .build());
    r.add_route(r.get("/swagger")
                    .summary("Browse the OpenAPI document")
                    .description("Swagger UI over GET /openapi.json. Its files ship with "
                                 "compass, so it loads nothing from the network.")
                    .catalogue("get_swagger", "documents", "service", false)
                    .no_tool()
                    .caller(domain::caller_need::view)
                    .handler([page](const domain::http_request& req) {
                        return page(req, [] {
                            domain::http_response out;
                            out.content_type = "text/html; charset=utf-8";
                            out.body = openapi::swagger_page("compass", "openapi.json");
                            return out;
                        });
                    })
                    .build());
    r.add_route(r.get("/swagger/{file}")
                    .summary("Read a file of Swagger UI")
                    .description("The script and the style GET /swagger loads, as compass "
                                 "ships them, and Swagger UI's LICENSE, NOTICE and "
                                 "swagger-ui-bundle.js.LICENSE.txt.")
                    .catalogue("get_swagger_file", "documents", "service", false)
                    .no_tool()
                    .caller(domain::caller_need::view)
                    .handler([page](const domain::http_request& req) {
                        return page(req, [&] {
                            const auto& name = req.path_params.at("file");
                            const auto file = openapi::swagger_asset(name);
                            if (!file)
                                throw refusal::not_found("Swagger UI has no file " + name + ".");
                            domain::http_response out;
                            out.content_type = std::string(file->content_type);
                            out.body = std::string(file->bytes);
                            return out;
                        });
                    })
                    .build());
}

void service::add_write_routes(net::router& r) {
    namespace m = messages;
    routes::add_create_agent_session(r, [this](const domain::caller& c,
                                               const m::create_agent_session_request& q) {
        return refusing([&] {
            return pool_.write([&](db::io::connection& conn) {
                return query::create_agent_session(conn, c, q);
            });
        });
    });
    routes::add_delete_agent_session(r, [this](const domain::caller& c,
                                               const m::delete_agent_session_request& q) {
        refusing([&] {
            pool_.write([&](db::io::connection& conn) {
                query::delete_agent_session(conn, c, q);
            });
        });
    });
    routes::add_start_run(r, [this](const domain::caller& c, const m::start_run_request& q) {
        return refusing([&] {
            return pool_.write([&](db::io::connection& conn) {
                return query::start_run(conn, view_of(c), c, q);
            });
        });
    });
    routes::add_record_step_result(
        r, [this](const domain::caller& c, const m::step_result_request& q) {
            refusing([&] {
                pool_.write([&](db::io::connection& conn) {
                    query::record_step_result(conn, view_of(c), c, q);
                });
            });
        });
    routes::add_clear_step_result(
        r, [this](const domain::caller& c, const m::clear_step_result_request& q) {
            refusing([&] {
                pool_.write([&](db::io::connection& conn) {
                    query::clear_step_result(conn, view_of(c), c, q);
                });
            });
        });
    routes::add_finish_run(r, [this](const domain::caller& c, const m::finish_run_request& q) {
        return refusing([&] {
            return pool_.write([&](db::io::connection& conn) {
                return query::finish_run(conn, view_of(c), c, q);
            });
        });
    });
    routes::add_attach_screenshot(r, [this](const domain::caller& c,
                                            const m::attach_request& q) {
        return refusing([&] {
            return pool_.write([&](db::io::connection& conn) {
                return query::attach_screenshot(conn, view_of(c), c, q);
            });
        });
    });
    routes::add_add_note(r, [this](const domain::caller& c, const m::add_note_request& q) {
        return refusing([&] {
            return pool_.write([&](db::io::connection& conn) {
                return query::add_note(conn, view_of(c), c, settings_.note_kinds, q);
            });
        });
    });
    routes::add_address_note(r, [this](const domain::caller& c,
                                       const m::address_note_request& q) {
        refusing([&] {
            pool_.write([&](db::io::connection& conn) {
                query::address_note(conn, view_of(c), c, q);
            });
        });
    });
    routes::add_sync_environment(r, [this](const domain::caller& c, const m::sync_request& q) {
        const auto& view = view_of(c);
        if (!sync_)
            throw refusal(http_status::conflict, "conflict",
                          "This service serves from no checkout, so it syncs no environment; "
                          "run compass sync in the worktree of " + q.environment + ".");
        if (q.environment != sync_->environment)
            throw refusal(http_status::conflict, "conflict",
                          "This service syncs only " + sync_->environment +
                              ", the environment of the checkout it serves from; run "
                              "compass sync in the worktree of " + q.environment + ".");
        auto out = sync_->run();
        out.unreadable = out.errors.size();
        if (!ops::sees_every_document(view))
            out.errors.clear();
        refusing([&] {
            pool_.write([&](db::io::connection& conn) {
                query::record_sync(conn, c, out.environment);
            });
        });
        return out;
    });
}

std::optional<std::string> from_another_site(const domain::http_request& request) {
    if (const auto site = request.get_header("Sec-Fetch-Site");
        site == "cross-site" || site == "same-site")
        return "Sec-Fetch-Site is " + site;
    const auto origin = request.get_header("Origin");
    if (origin.empty())
        return std::nullopt;
    const auto lower = [](std::string s) {
        std::ranges::transform(s, s.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    if (lower(origin) != "http://" + lower(request.get_header("Host")))
        return "the Origin " + origin + " is not this service, http://" +
            request.get_header("Host");
    return std::nullopt;
}

std::string catalogue_json(const net::router& r) {
    auto doc = json_document::make_object();
    auto routes = doc.root().add_array("routes");
    for (const auto& route : r.routes()) {
        auto item = routes.push_object();
        const auto& c = route.catalogue;
        item.set("tool", c.tool);
        item.set("area", c.area);
        item.set("entity", c.entity);
        item.set("writes", c.writes);
        item.set("destructive", c.destructive);
        item.set("idempotent", c.idempotent);
        item.set("transport", c.transport);
        item.set("answers_no_tool", c.answers_no_tool);
        item.set("stream", c.stream);
        item.set("takes_no_body", c.takes_no_body);
        item.set("summary", c.summary);
        item.set("description", c.description);
        auto tags = item.add_array("tags");
        for (const auto& t : c.tags)
            tags.push(t);
        item.set("method", method_name(route.method));
        item.set("path", route.pattern);
        item.set("caller", route.caller == domain::caller_need::subject ? "subject" : "view");
        auto params = item.add_array("query_params");
        for (const auto& q : route.query_params) {
            auto p = params.push_object();
            p.set("name", q.name);
            p.set("type", q.type);
            if (!q.items.empty())
                p.set("items", q.items);
            p.set("required", q.required);
            p.set("description", q.description);
        }
        add_schema(item, "input_schema", route.input_schema);
        if (route.body_schema)
            add_schema(item, "body_schema", route.body_schema->json_schema);
        if (route.success_response_schema)
            add_schema(item, "response_schema", route.success_response_schema->json_schema);
    }
    return doc.write();
}

}
