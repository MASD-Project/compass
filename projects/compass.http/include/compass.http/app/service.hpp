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
#ifndef COMPASS_HTTP_APP_SERVICE_HPP
#define COMPASS_HTTP_APP_SERVICE_HPP

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.db/types/search.hpp"
#include "compass.http/agent/turn_writer.hpp"
#include "compass.http/domain/caller.hpp"
#include "compass.http/domain/http_request.hpp"
#include "compass.http/domain/http_response.hpp"
#include "compass.http/messages/document_queries_protocol.hpp"
#include "compass.http/net/router.hpp"
#include "compass.http/types/settings.hpp"

namespace compass::http::app {

/**
 * @brief Connections to one database, each lent to one request at a time
 * and kept for the next unless it broke. Each new connection runs its
 * statements under a statement_timeout of statement_timeout_ms.
 */
class connection_pool final {
public:
    static constexpr int statement_timeout_ms = 15000;

    explicit connection_pool(std::string conninfo);

    /// A connection lent until the lease ends.
    class lease final {
    public:
        lease(connection_pool& pool, std::unique_ptr<db::io::connection> c);
        ~lease();
        lease(const lease&) = delete;
        lease& operator=(const lease&) = delete;
        db::io::connection& operator*() const noexcept {
            return *c_;
        }

    private:
        connection_pool& pool_;
        std::unique_ptr<db::io::connection> c_;
    };

    /**
     * @brief A connection: an idle one, else a new one.
     * @throws db::io::error when a new one cannot be made.
     */
    [[nodiscard]] lease acquire();

    /**
     * @brief Runs @p r on a connection. When the connection turns out
     * broken, as after the database restarts, drops every idle connection
     * and runs @p r once more on a new one. For reads only: a write that
     * failed so may have landed.
     * @throws db::io::error when the second run fails too.
     */
    template <typename Read>
    auto read(Read&& r) {
        {
            const auto l = acquire();
            try {
                return r(*l);
            } catch (const db::io::error&) {
                if (!(*l).broken())
                    throw;
            }
        }
        discard_idle();
        const auto l = acquire();
        return r(*l);
    }

    /**
     * @brief Runs @p w, a write that opens its transaction first, on a
     * connection. When the connection turns out broken, drops every idle
     * connection, so the next call does not take another of them; when it
     * broke at the write's BEGIN, which sent nothing that could land, runs
     * @p w once more on a new one.
     * @throws db::io::error when the write fails, or the second run does.
     */
    template <typename Write>
    auto write(Write&& w) {
        {
            const auto l = acquire();
            try {
                return w(*l);
            } catch (const db::io::begin_failed&) {
                if (!(*l).broken())
                    throw;
            } catch (const db::io::error&) {
                if ((*l).broken())
                    discard_idle();
                throw;
            }
        }
        discard_idle();
        const auto l = acquire();
        return w(*l);
    }

private:
    void discard_idle();

    std::string conninfo_;
    std::mutex mutex_;
    std::vector<std::unique_ptr<db::io::connection>> idle_;
};

/**
 * @brief The one environment a service syncs on demand: the environment of
 * the checkout it serves from, by name, and what syncs it as compass sync
 * does there, from that checkout and its settings, on a connection of its
 * own.
 */
struct environment_sync {
    std::string environment;
    std::function<messages::sync_response()> run;
};

/**
 * @brief The document service: the views it serves, compiled, the database
 * it reads, and the environment it syncs, when it serves from a checkout.
 */
class service final {
public:
    /**
     * @throws std::runtime_error when a view of @p s does not compile.
     */
    service(types::settings s, connection_pool& pool,
            std::optional<environment_sync> sync = std::nullopt);

    /**
     * @brief Adds every read route of the operation models, and
     * GET /v1/catalogue, to @p r.
     */
    void add_read_routes(net::router& r);

    /**
     * @brief Adds the compass agent's three routes to @p r: GET
     * /v1/{environment}/agent, which searches inside the caller's view,
     * hands the passages to llama-server and streams its answer as
     * server-sent events; POST
     * /v1/{environment}/agent/sessions/{session}/ask, the same answer in a
     * session, whose question is written before the stream opens and whose
     * answer the stream settles through the writer; and GET /v1/agent, the
     * model and whether its server answers. Only a caller who runs the
     * service is told llama-server's address, what it said and the command
     * that starts it; four streams are open at most, and one more is refused
     * as busy. The session ask writes, so the gateway's rule for a write
     * covers it; neither stream is an MCP tool.
     */
    void add_agent_routes(net::router& r);

    /**
     * @brief Serves MCP's Streamable HTTP transport at /mcp on @p r: one
     * direct tool per route @p r holds when a client asks, each calling its
     * route's handler. @p r must outlive the routes.
     */
    void add_mcp_routes(net::router& r) const;

    /**
     * @brief Serves the OpenAPI document of every route @p r holds at
     * GET /openapi.json, and Swagger UI browsing it at GET /swagger with its
     * files under GET /swagger/{file}. None of the three is an MCP tool. The
     * document is built when asked, from the routes @p r holds then, so
     * routes added after these are in it too. @p r must outlive the routes.
     */
    void add_openapi_routes(net::router& r) const;

    /**
     * @brief Adds the six campaign write routes, POST /v1/{environment}/sync
     * and the session create and delete routes to @p r. A refused write
     * answers invalid, not_found or conflict and writes nothing. The sync
     * syncs only the environment of the service's checkout, and answers any
     * other, or every one when the service has no checkout, conflict:
     * another environment's files are in its own worktree, where
     * compass sync syncs it. The files the sync could not read are named
     * only to a view that sees every document, since none has the metadata
     * a narrower view chooses by; any other view is told how many.
     */
    void add_write_routes(net::router& r);

    /**
     * @brief What a request must pass before any route sees it, as the
     * gateway position needs: its secret when one is set, and a view this
     * service serves. With no secret the caller is a local program, so a
     * request must name a loopback Host and must not come from a page of
     * another site, as from_another_site() tells. A request without the
     * gateway's headers takes the local caller when one is set.
     *
     * @p opens_page is true for a browser's top-level navigation to one of
     * compass.web's pages, as web::pages::opened_by() tells. A link on
     * another site may open the page, so only its Host is checked: the
     * navigation reads nothing the page of the other site can see, the page
     * refuses to be framed, and every request the page then makes is
     * same-origin and checked in full.
     * @returns the refusal to answer, or nothing when the request may go on.
     */
    [[nodiscard]] std::optional<domain::http_response>
    admit(domain::http_request& request, bool opens_page = false) const;

    /// The view @p c reads through. @throws domain::refusal no_view.
    [[nodiscard]] const db::types::view_filter& view_of(const domain::caller& c) const;

private:
    /**
     * @brief Whether @p c is whoever runs the service, by the view: the one
     * a request without a gateway is given, or one that sees every document.
     */
    [[nodiscard]] bool runs_the_service(const domain::caller& c) const;

    types::settings settings_;
    std::map<std::string, db::types::view_filter, std::less<>> views_;
    connection_pool& pool_;
    std::optional<environment_sync> sync_;
    /**
     * The one thread that settles the turns of the sessions. Declared last so
     * it is destroyed first: it drains its queue and joins before the pool
     * and the service's other state go, and it outlives every stream.
     */
    std::shared_ptr<agent::turn_writer> writer_;
};

/**
 * @brief Why @p request comes from a page of another site, or nothing when
 * it does not: a Sec-Fetch-Site of cross-site or same-site, or an Origin
 * other than http:// and the request's Host, the address and port the
 * caller dialled, null among them. A request with neither header comes from
 * a program, not a page. A service with no gateway refuses what this names,
 * so a page the developer opens, on another site or on another port of this
 * machine, cannot call it as the developer.
 */
[[nodiscard]] std::optional<std::string> from_another_site(const domain::http_request& request);

/**
 * @brief The catalogue of @p r's routes, in the shape of ORE Studio's
 * route_catalogue, with each route's method, path, query parameters, body
 * schema and input schema, as GET /v1/catalogue answers it.
 */
[[nodiscard]] std::string catalogue_json(const net::router& r);

}

#endif
