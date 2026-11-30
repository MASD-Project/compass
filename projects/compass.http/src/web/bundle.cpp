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
#include "compass.http/web/bundle.hpp"
#include "compass.http/net/answer.hpp"

#include <array>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <utility>

namespace compass::http::web {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view index_name = "index.html";

/// Where Vite writes the files whose names carry their content's hash.
constexpr std::string_view assets_prefix = "assets/";

constexpr std::string_view immutable_cache = "public, max-age=31536000, immutable";
constexpr std::string_view revalidate_cache = "no-cache";

struct extension_type final {
    std::string_view extension;
    std::string_view content_type;
};

constexpr auto content_types = std::to_array<extension_type>({
    {"html", "text/html; charset=utf-8"},
    {"js", "text/javascript; charset=utf-8"},
    {"mjs", "text/javascript; charset=utf-8"},
    {"css", "text/css; charset=utf-8"},
    {"json", "application/json"},
    {"map", "application/json"},
    {"svg", "image/svg+xml"},
    {"png", "image/png"},
    {"ico", "image/x-icon"},
    {"woff2", "font/woff2"},
    {"txt", "text/plain; charset=utf-8"},
});

std::string read_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read " + path.generic_string());
    return {std::istreambuf_iterator<char>(in), {}};
}

domain::http_response no_route(std::string_view path) {
    return domain::http_response::api_error(domain::http_status::not_found, "not_found",
                                            "No route answers GET /" + std::string(path) + ".");
}

domain::http_response served(const file& f, std::string_view path) {
    domain::http_response out;
    out.content_type = f.content_type;
    out.body = f.bytes;
    out.set_header("Cache-Control", std::string(path.starts_with(assets_prefix)
                                                    ? immutable_cache
                                                    : revalidate_cache));
    return out;
}

}

bool bundle::holds_application() const {
    return files.contains(std::string(index_name));
}

fs::path bundle_directory(const fs::path& executable) {
    return executable.parent_path().parent_path() / "share" / "compass" / "web";
}

bundle read_bundle(const fs::path& directory) {
    bundle out;
    out.directory = directory;
    std::error_code ec;
    if (!fs::is_directory(directory, ec))
        return out;
    for (const auto& entry : fs::recursive_directory_iterator(directory)) {
        if (!entry.is_regular_file())
            continue;
        auto relative = entry.path().lexically_relative(directory).generic_string();
        const auto type = content_type_of(relative);
        out.files.emplace(std::move(relative), file{std::string(type), read_bytes(entry.path())});
    }
    return out;
}

std::string_view content_type_of(std::string_view path) {
    const auto dot = path.rfind('.');
    if (dot != std::string_view::npos) {
        const auto extension = path.substr(dot + 1);
        for (const auto& [known, type] : content_types)
            if (known == extension)
                return type;
    }
    return "application/octet-stream";
}

domain::http_response answer(const bundle& b, std::string_view path,
                             const std::unordered_set<std::string>& reserved) {
    if (const auto it = b.files.find(std::string(path)); it != b.files.end())
        return served(it->second, path);
    const auto first = path.substr(0, path.find('/'));
    if (reserved.contains(std::string(first)) || path.starts_with(assets_prefix))
        return no_route(path);
    const auto index = b.files.find(std::string(index_name));
    if (index == b.files.end())
        return domain::http_response::api_error(
            domain::http_status::not_found, "not_found",
            "compass.web is not installed beside this compass: " +
                b.directory.generic_string() + " holds no index.html.");
    return served(index->second, index_name);
}

void add_routes(net::router& r, bundle b) {
    std::unordered_set<std::string> reserved;
    for (const auto& route : r.routes()) {
        const auto& pattern = route.pattern;
        const auto end = pattern.find('/', 1);
        reserved.insert(pattern.substr(1, end == std::string::npos ? end : end - 1));
    }
    auto shared = std::make_shared<const bundle>(std::move(b));
    auto state = std::make_shared<const std::unordered_set<std::string>>(std::move(reserved));
    const auto page = [shared, state](const domain::http_request& req, std::string_view path) {
        return net::ready(net::answer(req, domain::caller_need::view, [&](const domain::caller&) {
            return web::answer(*shared, path, *state);
        }));
    };
    r.add_route(r.get("/")
                    .summary("Open compass.web")
                    .description("compass.web's index.html, from the files beside compass.")
                    .catalogue("get_web_index", "documents", "web", false)
                    .no_tool()
                    .caller(domain::caller_need::view)
                    .handler([page](const domain::http_request& req) { return page(req, ""); })
                    .build());
    r.add_route(r.get("/{path}")
                    .summary("Read a file of compass.web, or open one of its screens")
                    .description("A file compass.web's build wrote, or index.html for the "
                                 "address of one of its screens. A path under another route, "
                                 "or an asset the build did not write, is a 404.")
                    .catalogue("get_web_file", "documents", "web", false)
                    .no_tool()
                    .caller(domain::caller_need::view)
                    .handler([page](const domain::http_request& req) {
                        return page(req, req.path_params.at("path"));
                    })
                    .build());
}

}
