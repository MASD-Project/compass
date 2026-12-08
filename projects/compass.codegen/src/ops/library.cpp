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
#include "compass.codegen/ops/library.hpp"

#include <algorithm>
#include <deque>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>
#include "compass.ingest/org/parser.hpp"
#include "compass.org/types/tables.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::codegen::ops {

namespace {

namespace fs = std::filesystem;

/**
 * @brief A page outside the checkout that with_files_outside parsed; none
 * of its members moves once it is held, since view points into tables.
 */
struct parsed_page {
    std::string path;
    std::optional<std::string> source;
    compass::org::types::tables tables;
    compass::org::types::tables_view view;
};

/**
 * @brief The paths with_files_outside listed, which the views it returns
 * point into for as long as the reader lives.
 */
struct listed {
    std::mutex mutex;
    std::deque<std::string> paths;
    std::deque<parsed_page> pages;
};

}

fs::path compass_library_directory(const fs::path& executable) {
    return compass::platform::filesystem::compass_library_directory(
        executable);
}

std::vector<std::string> library_directories(std::string_view option,
    const fs::path& executable) {
    // The options are the ones the other readers of the library take, so the
    // layers mean the same thing in every codec; the message names codegen
    // because that is the codec the reader is configuring.
    try {
        return compass::platform::filesystem::layered_directories(option,
            executable);
    } catch (const std::runtime_error& e) {
        throw std::runtime_error("codegen: " + std::string(e.what()));
    }
}

bool outside_the_checkout(std::string_view directory) {
    return compass::platform::filesystem::outside_the_checkout(directory);
}

checkout_reader with_files_outside(checkout_reader checkout) {
    auto state = std::make_shared<listed>();
    auto r = checkout;
    r.list = [list = checkout.list, state](std::string_view prefix,
                 std::string_view suffix) -> std::vector<std::string_view> {
        if (!outside_the_checkout(prefix))
            return list(prefix, suffix);
        const auto slash = prefix.rfind('/');
        const auto directory = slash == std::string_view::npos
            ? prefix : prefix.substr(0, slash);
        std::vector<std::string_view> out;
        const std::lock_guard lock(state->mutex);
        for (auto& path : compass::platform::filesystem::files_below(
                 fs::path(directory))) {
            if (!path.starts_with(prefix) || !path.ends_with(suffix))
                continue;
            out.emplace_back(state->paths.emplace_back(std::move(path)));
        }
        return out;
    };
    r.find = [find = checkout.find, state](std::string_view path)
        -> std::optional<compass::model::ops::document> {
        if (!outside_the_checkout(path))
            return find(path);
        const std::lock_guard lock(state->mutex);
        auto it = std::ranges::find(state->pages, path, &parsed_page::path);
        if (it == state->pages.end()) {
            auto& page = state->pages.emplace_back();
            page.path = std::string(path);
            page.source = compass::platform::filesystem::read_disk_file(
                fs::path(path));
            if (page.source) {
                compass::ingest::org::parse(*page.source, page.tables);
                page.view = compass::org::types::view(page.tables);
            }
            it = std::prev(state->pages.end());
        }
        if (!it->source)
            return std::nullopt;
        return compass::model::ops::document{it->path, *it->source,
            &it->view};
    };
    r.read = [read = checkout.read](std::string_view path) {
        return outside_the_checkout(path)
            ? compass::platform::filesystem::read_disk_file(fs::path(path))
            : read(path);
    };
    r.exists = [exists = checkout.exists](std::string_view path) {
        if (!outside_the_checkout(path))
            return exists(path);
        std::error_code ec;
        return fs::is_regular_file(fs::path(path), ec);
    };
    return r;
}

checkout_reader with_library_modeling(checkout_reader reader,
    std::vector<std::string> libraries) {
    auto r = reader;
    r.find = [find = reader.find, libraries = std::move(libraries)](
                 std::string_view path)
        -> std::optional<compass::model::ops::document> {
        if (auto found = find(path); found ||
            !path.starts_with(project_modeling))
            return found;
        const auto name = path.substr(project_modeling.size());
        for (auto it = libraries.rbegin(); it != libraries.rend(); ++it)
            if (auto found = find(*it + "/modeling/" + std::string(name)))
                return found;
        return std::nullopt;
    };
    return r;
}

std::string outside_files_digest(const std::vector<std::string>& directories) {
    std::string out;
    for (const auto& directory : directories) {
        if (!outside_the_checkout(directory))
            continue;
        out += directory;
        out.push_back('\0');
        for (const auto& path : compass::platform::filesystem::files_below(
                 fs::path(directory))) {
            const auto bytes =
                compass::platform::filesystem::read_disk_file(fs::path(path));
            out += path;
            out.push_back('\0');
            out += bytes ? compass::store::ops::to_hex(
                compass::store::ops::blob_id_of(*bytes)) : std::string();
            out.push_back('\n');
        }
    }
    return out;
}

}
