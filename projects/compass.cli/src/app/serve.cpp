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
#include "compass.cli/app/serve.hpp"

#include <csignal>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include "compass.cli/app/application.hpp"
#include "compass.cli/app/sync.hpp"
#include "compass.cli/config/local_settings.hpp"
#include "compass.cli/config/repository_file.hpp"
#include "compass.cli/config/serve_settings.hpp"
#include "compass.db/io/connection.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/query/scope.hpp"
#include "compass.platform/process/executable.hpp"
#include "compass.platform/process/run_program.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/query/sessions.hpp"
#include "compass.http/web/bundle.hpp"

namespace compass::cli::app {

namespace {

namespace fs = std::filesystem;

std::string read_text(const fs::path& path) {
    std::ifstream is(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(is), {}};
}

/**
 * @brief The git user name of @p checkout, the subject of a local caller,
 * or "local" when git names none.
 */
std::string git_user(const fs::path& checkout) {
    platform::process::program_call call;
    call.arguments = {"git", "-C", checkout.string(), "config", "user.name"};
    call.errors = platform::process::error_stream::discard;
    const auto r = platform::process::run_program(call);
    auto name = r.exit_code == 0 ? r.output : std::string();
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r'))
        name.pop_back();
    return name.empty() ? std::string("local") : name;
}

}

http::app::environment_sync environment_sync_of(const fs::path& checkout,
    const config::local_settings& s, unsigned threads) {
    sync_request r;
    r.checkout = checkout;
    r.threads = threads;
    const auto layer = config::read_repository_file(checkout);
    r.environment = config::environment_name(checkout, s, {},
        layer ? layer->owner_prefix : std::string{});
    auto name = r.environment;
    return {std::move(name), [r = std::move(r), database = s.database] {
        db::io::connection c(database);
        db::io::require_current(c);
        const auto report = sync_environment(c, r);
        http::messages::sync_response out;
        out.environment = report.environment;
        out.placed = report.placed;
        out.loaded = report.loaded + report.parsed;
        out.parsed = report.parsed;
        out.errors = report.errors;
        out.synced_at = db::query::find_environment(c, r.environment)
            .synced_at;
        return out;
    }};
}

int run_serve(const types::invocation& i, std::ostream& out,
    std::ostream& err) {
    try {
        const auto local = config::read_local_settings(i.checkout);
        if (!local)
            throw std::runtime_error(local.error());
        auto s = config::read_serve_settings(
            read_text(i.checkout / config::repository_file_name), *local,
            i.serve.listen, git_user(i.checkout));
        if (!s)
            throw std::runtime_error(s.error());
        if (!i.serve.agent.empty())
            if (auto ok = config::parse_agent_server(i.serve.agent,
                    s->service.agent); !ok)
                throw std::runtime_error(ok.error());
        if (s->database.empty())
            throw std::runtime_error("no database is configured; fix: run "
                "compass db init --database <connection string>");
        {
            db::io::connection c(s->database);
            db::io::require_current(c);
        }
        s->service.version = COMPASS_VERSION;

        http::app::connection_pool pool(s->database);
        const auto recovered = pool.write([](db::io::connection& c) {
            return http::query::recover_agent_turns(c);
        });
        if (recovered > 0)
            err << "compass: serve: settled " << recovered
                << " agent turn(s) left streaming\n";
        http::app::service service(s->service, pool,
            environment_sync_of(i.checkout, *local, i.threads));
        http::net::router router;
        service.add_read_routes(router);
        service.add_agent_routes(router);
        service.add_write_routes(router);
        service.add_mcp_routes(router);
        service.add_openapi_routes(router);
        auto web = http::web::read_bundle(
            http::web::bundle_directory(platform::process::executable_path()));
        for (const auto& unread : web.unread)
            err << "compass: serve: compass.web: skipped " << unread << "\n";
        const bool web_installed = web.holds_application();
        const auto web_directory = web.directory;
        const auto pages = http::web::add_routes(router, std::move(web));
        if (const auto refused = router.uncatalogued(); !refused.empty())
            throw std::runtime_error("a route the catalogue cannot accept: " +
                refused.front());
        std::mutex log_mutex;
        s->server.log = [&err, &log_mutex](std::string_view line) {
            const std::lock_guard lock(log_mutex);
            err << line << "\n" << std::flush;
        };
        http::app::http_server server(router,
            [&service, &pages](http::domain::http_request& r) {
                return service.admit(r, pages.opened_by(r));
            },
            s->server);

        boost::asio::io_context signals_io;
        boost::asio::signal_set signals(signals_io, SIGINT, SIGTERM);
        signals.async_wait([&](const boost::system::error_code& ec, int) {
            if (!ec)
                server.stop();
        });
        const std::jthread watcher([&] { signals_io.run(); });
        struct stop_watching {
            boost::asio::io_context& io;
            boost::asio::signal_set& signals;
            ~stop_watching() {
                signals.cancel();
                io.stop();
            }
        } const stop_watcher{signals_io, signals};

        out << "compass: serving " << router.routes().size()
            << " routes on http://" << s->server.address << ":"
            << server.port() << (s->service.gateway_secret.empty()
                ? ", for local callers through the team view"
                : ", behind the gateway")
            << "\ncompass: MCP at http://" << s->server.address << ":"
            << server.port() << "/mcp\n";
        out << "compass: the agent asks llama-server at http://"
            << s->service.agent.host << ":" << s->service.agent.port << "\n";
        if (web_installed)
            out << "compass: compass.web at http://" << s->server.address << ":"
                << server.port() << "/\n";
        else
            out << "compass: compass.web is not installed beside this compass: "
                << web_directory.generic_string() << " holds no index.html\n";
        out << std::flush;
        server.run();
        out << "compass: stopped serving\n";
        return exit_success;
    } catch (const std::exception& e) {
        err << "compass: serve: " << e.what() << "\n";
    }
    return exit_failure;
}

}
