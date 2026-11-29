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
#ifndef COMPASS_HTTP_OPENAPI_DOCUMENT_HPP
#define COMPASS_HTTP_OPENAPI_DOCUMENT_HPP

#include <optional>
#include <string>
#include <string_view>
#include "compass.http/net/router.hpp"

namespace compass::http::openapi {

/**
 * @brief What the document says about the API as a whole.
 */
struct api_info final {
    std::string title;
    std::string description;
    std::string version;
};

/**
 * @brief The OpenAPI 3.0.3 document of every route @p r holds, the version
 * ORE Studio's ores.http emits.
 *
 * Each route is an operation under its path and method, named by its tool,
 * with its summary, description and tags, its path and query parameters, its
 * body and its response. A route that states no tags is tagged with its area.
 * The codec states a type's schema in JSON Schema 2020-12; the document
 * restates it in OpenAPI 3.0's dialect, each named type once under
 * components.schemas.
 */
[[nodiscard]] std::string document_json(const net::router& r, const api_info& info);

/**
 * @brief The Swagger UI page that browses the document at @p spec_url.
 *
 * The page loads its script and style from swagger/, beside itself, and
 * the document from @p spec_url, both relative, so it works under any prefix
 * a gateway serves it at. It loads nothing from the network.
 */
[[nodiscard]] std::string swagger_page(std::string_view title, std::string_view spec_url);

/**
 * @brief A file of Swagger UI that ships inside compass.
 */
struct swagger_file final {
    std::string_view content_type;
    std::string_view bytes;
};

/**
 * @brief The Swagger UI file named @p name, or nothing when compass ships
 * none by that name.
 */
[[nodiscard]] std::optional<swagger_file> swagger_asset(std::string_view name);

}

#endif
