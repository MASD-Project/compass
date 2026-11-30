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
#ifndef COMPASS_HTTP_WEB_BUNDLE_HPP
#define COMPASS_HTTP_WEB_BUNDLE_HPP

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "compass.http/domain/http_request.hpp"
#include "compass.http/domain/http_response.hpp"
#include "compass.http/net/router.hpp"

namespace compass::http::web {

/**
 * @brief One file of compass.web's build.
 */
struct file final {
    std::string content_type;
    std::string bytes;
};

/**
 * @brief The files Vite wrote for compass.web, by their path below the
 * build's directory with forward slashes, read once into memory.
 *
 * A request names a file by that path and nothing is joined to the directory
 * at request time, so no path leaves it.
 */
struct bundle final {
    std::filesystem::path directory;
    std::unordered_map<std::string, file> files;
    /// Each file or directory below the directory that could not be read, and why.
    std::vector<std::string> unread;

    /**
     * @brief Whether the bundle holds the application: an index.html.
     */
    [[nodiscard]] bool holds_application() const;
};

/**
 * @brief The directory compass.web ships in for the compass at
 * @p executable: share/compass/web beside the directory that holds it, as
 * the package and a build tree lay it out.
 */
[[nodiscard]] std::filesystem::path bundle_directory(const std::filesystem::path& executable);

/**
 * @brief Every regular file below @p directory; an empty bundle when the
 * directory does not exist, as in a build with no npm. A file or directory
 * that cannot be read is left out and named in the bundle's unread, so the
 * service still starts and its operator is told.
 */
[[nodiscard]] bundle read_bundle(const std::filesystem::path& directory);

/**
 * @brief The content type of the file at @p path, by its extension.
 */
[[nodiscard]] std::string_view content_type_of(std::string_view path);

/**
 * @brief What @p b answers for @p path, the request's path without its
 * leading slash.
 *
 * A file of the bundle is answered as it is: a file under assets/, whose
 * name carries its content's hash, is cached for a year, and any other is
 * revalidated. A path whose first segment is one of @p reserved, the first
 * segments of the service's other routes, is a 404, so a misspelt API
 * address is never answered with the page. So is a path under assets/ the
 * build did not write. Any other path is a screen of the application, and
 * is answered with index.html, whose router shows it.
 */
[[nodiscard]] domain::http_response
answer(const bundle& b, std::string_view path,
       const std::unordered_set<std::string>& reserved);

/**
 * @brief Which requests open one of compass.web's pages.
 */
struct pages final {
    /// The first segments of the service's other routes.
    std::unordered_set<std::string> reserved;

    /**
     * @brief Whether @p request is a browser's top-level navigation to a
     * page: a GET with a Sec-Fetch-Mode of navigate and a Sec-Fetch-Dest of
     * document, to a path neither under one of the reserved segments nor
     * under assets/. A link on another site makes such a request, and only
     * such a request; a fetch, a frame or a script it loads does not.
     */
    [[nodiscard]] bool opened_by(const domain::http_request& request) const;
};

/**
 * @brief Serves @p b at GET / and GET /{path}, as answer() answers, with the
 * first segment of every route @p r holds already as the reserved ones.
 *
 * Add these after every other route. The routes are no MCP tool and are in
 * the OpenAPI document. Every answer from the bundle forbids framing it, by
 * Content-Security-Policy frame-ancestors and X-Frame-Options.
 *
 * @returns the pages, for the admission: a navigation to one of them from
 * another site is admitted, as service::admit() tells.
 */
[[nodiscard]] pages add_routes(net::router& r, bundle b);

}

#endif
