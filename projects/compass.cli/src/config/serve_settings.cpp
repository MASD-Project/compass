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
#include "compass.cli/config/serve_settings.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <boost/asio/ip/address.hpp>
#include "compass.cli/config/org_reader.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.org/types/tables.hpp"
#include "compass.http/ops/views.hpp"

namespace compass::cli::config {

namespace {

constexpr std::string_view default_listen = "127.0.0.1:8080";

/**
 * @brief Sets the address and port of @p into from @p listen, written
 * host:port.
 */
std::expected<void, std::string> parse_listen(std::string_view listen,
    http::app::server_options& into) {
    const auto colon = listen.rfind(':');
    if (colon == std::string_view::npos || colon == 0)
        return std::unexpected(std::format("the listen address '{}' is not "
            "host:port; fix: write it as 127.0.0.1:8080", listen));
    auto host = listen.substr(0, colon);
    if (host.size() > 2 && host.front() == '[' && host.back() == ']')
        host = host.substr(1, host.size() - 2);
    const auto port_text = listen.substr(colon + 1);
    std::uint16_t port = 0;
    const auto [end, ec] = std::from_chars(port_text.data(),
        port_text.data() + port_text.size(), port);
    if (ec != std::errc{} || end != port_text.data() + port_text.size())
        return std::unexpected(std::format("the listen address '{}' has no "
            "port from 0 to 65535", listen));
    into.address = std::string(host);
    into.port = port;
    return {};
}

}

std::expected<void, std::string> parse_agent_server(std::string_view server,
    http::types::agent_settings& into) {
    http::app::server_options parsed;
    if (auto ok = parse_listen(server, parsed); !ok)
        return std::unexpected(std::format("the agent's server '{}' is not "
            "host:port; fix: write it as 127.0.0.1:8081", server));
    if (parsed.port == 0)
        return std::unexpected(std::format("the agent's server '{}' names no "
            "port; fix: write it as 127.0.0.1:8081", server));
    into.host = parsed.address;
    into.port = parsed.port;
    return {};
}

std::expected<serve_settings, std::string> read_serve_settings(
    std::string_view repository_text, const local_settings& local,
    std::string_view listen, std::string_view local_subject) {
    compass::org::types::tables tables;
    ingest::org::parse(repository_text, tables);
    const org_reader r{repository_text, compass::org::types::view(tables)};

    serve_settings out;
    std::string page_listen;
    if (const auto table = r.table_under("Serve"); !table.is_none())
        for (const auto row : r.rows(table, "setting")) {
            const auto c = r.cells(row);
            if (c.size() != 2)
                return std::unexpected(std::format("a * Serve row has {} "
                    "cells; fix: write | setting | value |", c.size()));
            const auto value = std::string(verbatim(c[1]));
            if (c[0] == "listen")
                page_listen = value;
            else if (c[0] == "agent_server") {
                if (auto ok = parse_agent_server(value, out.service.agent); !ok)
                    return std::unexpected(ok.error());
            } else if (c[0] == "agent_model")
                out.service.agent.model = value;
            else if (c[0] == "link_template" || c[0] == "image_template")
                return std::unexpected(std::format("* Serve sets '{}', which "
                    "compass serve no longer reads since it stopped serving "
                    "documents as HTML; fix: delete the row", c[0]));
            else
                return std::unexpected(std::format("* Serve sets '{}', which "
                    "compass serve does not read; it reads listen, agent_server "
                "and agent_model", c[0]));
        }
    if (const auto table = r.table_under("Views"); !table.is_none())
        for (const auto row : r.rows(table, "view")) {
            const auto c = r.cells(row);
            if (c.size() != 2 || c[0].empty())
                return std::unexpected("a * Views row is not | view | "
                    "documents |");
            out.service.views.push_back({std::string(c[0]),
                std::string(verbatim(c[1]))});
        }
    if (out.service.views.empty())
        out.service.views = http::ops::default_views();
    if (const auto table = r.table_under("Note kinds"); !table.is_none())
        for (const auto row : r.rows(table, "kind")) {
            const auto c = r.cells(row);
            if (c.empty() || c[0].empty())
                return std::unexpected("a * Note kinds row names no kind; fix: write "
                    "| kind | meaning |");
            const auto kind = std::string(verbatim(c[0]));
            if (std::ranges::contains(out.service.note_kinds, kind))
                return std::unexpected(std::format("* Note kinds names '{}' twice",
                    kind));
            out.service.note_kinds.push_back(kind);
        }
    if (const auto views = http::ops::compile_views(out.service.views);
        !views)
        return std::unexpected(views.error());

    const auto chosen = !listen.empty() ? listen
        : !local.serve_listen.empty() ? std::string_view(local.serve_listen)
        : !page_listen.empty() ? std::string_view(page_listen)
                               : default_listen;
    if (auto ok = parse_listen(chosen, out.server); !ok)
        return std::unexpected(ok.error());

    out.database = local.database;
    out.service.gateway_secret = local.serve_secret;
    if (out.service.gateway_secret.empty()) {
        boost::system::error_code ec;
        const auto address = boost::asio::ip::make_address(out.server.address, ec);
        if (ec || !address.is_loopback())
            return std::unexpected(std::format("compass serve listens on {} with "
                "no gateway secret, which would give every document to anyone "
                "who reaches it; fix: listen on 127.0.0.1 or ::1, or set "
                "#+serve_secret: in the local settings", out.server.address));
        if (std::ranges::none_of(out.service.views,
                [](const auto& v) { return v.name == "team"; }))
            return std::unexpected("compass serve with no gateway secret reads "
                "local callers through the view team, which * Views does not "
                "declare; fix: declare a team view, or set #+serve_secret:");
        out.service.local_view = "team";
        out.service.local_subject = std::string(local_subject);
    }
    return out;
}

}
