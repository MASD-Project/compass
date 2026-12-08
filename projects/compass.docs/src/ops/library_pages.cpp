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
#include "compass.docs/ops/library_pages.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include "compass.platform/filesystem/library.hpp"
#include "compass.platform/process/executable.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::docs::ops {

namespace {

namespace pf = compass::platform::filesystem;

std::string_view stripped(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
        return {};
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

bool starts_with_folded(std::string_view s, std::string_view lower) {
    return s.size() >= lower.size() && std::ranges::equal(
        s.substr(0, lower.size()), lower, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == b;
        });
}

std::vector<std::string> outside_directories(std::string_view option) {
    if (stripped(option).empty())
        return {};
    auto out = pf::layered_directories(option,
        compass::platform::process::executable_path());
    std::erase_if(out, [](const std::string& d) {
        return !pf::outside_the_checkout(d);
    });
    return out;
}

}

std::vector<library_id> ids_of_page(std::string_view text) {
    std::vector<library_id> out;
    std::string type;
    bool in_drawer = false;
    bool before_headings = true;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = stripped(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size()
                                                         : end + 1);
        if (!in_drawer && line.starts_with("* "))
            before_headings = false;
        if (starts_with_folded(line, ":properties:")) {
            in_drawer = true;
        } else if (starts_with_folded(line, ":end:")) {
            in_drawer = false;
        } else if (in_drawer && starts_with_folded(line, ":id:")) {
            const auto id = stripped(line.substr(4));
            if (!id.empty())
                out.push_back({std::string(id), {}});
        } else if (before_headings && type.empty() &&
                   starts_with_folded(line, "#+type:")) {
            type = std::string(stripped(line.substr(7)));
        }
    }
    for (auto& id : out)
        id.type = type;
    return out;
}

std::vector<library_id> outside_library_ids(std::string_view option) {
    std::vector<library_id> out;
    for (const auto& directory : outside_directories(option)) {
        for (const auto& path : pf::files_below(
                 std::filesystem::path(directory))) {
            if (!path.ends_with(".org"))
                continue;
            const auto text = pf::read_disk_file(path);
            if (!text)
                continue;
            for (auto& id : ids_of_page(*text))
                out.push_back(std::move(id));
        }
    }
    return out;
}

std::string outside_library_digest(std::string_view option) {
    std::vector<std::string> directories;
    try {
        directories = outside_directories(option);
    } catch (const std::runtime_error&) {
        return {};
    }
    std::string bytes;
    for (const auto& directory : directories) {
        bytes += directory;
        bytes.push_back('\0');
        for (const auto& path : pf::files_below(
                 std::filesystem::path(directory))) {
            bytes += path;
            bytes.push_back('\0');
            const auto content = pf::read_disk_file(path);
            bytes += content ? compass::store::ops::to_hex(
                compass::store::ops::blob_id_of(*content)) : std::string();
            bytes.push_back('\n');
        }
    }
    return bytes;
}

}
