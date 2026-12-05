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
#include "compass.platform/filesystem/library.hpp"

#include <stdexcept>

namespace compass::platform::filesystem {

namespace fs = std::filesystem;

namespace {

std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

}

fs::path compass_library_directory(const fs::path& executable) {
    return executable.parent_path().parent_path() / "share" / "compass" /
        "masd";
}

std::vector<std::string> layered_directories(std::string_view option,
    const fs::path& executable) {
    std::vector<std::string> out;
    if (trimmed(option).empty())
        throw std::runtime_error("set the option library");
    while (true) {
        const auto comma = option.find(',');
        const auto entry = trimmed(option.substr(0, comma));
        if (entry.empty())
            throw std::runtime_error(
                "the option library names an empty directory");
        std::string directory;
        if (entry == compass_library) {
            if (executable.empty())
                throw std::runtime_error("the option library names @compass, "
                    "but where this compass runs from is unknown");
            directory = compass_library_directory(executable)
                .lexically_normal().generic_string();
        } else {
            directory = fs::path(entry).generic_string();
        }
        while (directory.size() > 1 && directory.ends_with('/'))
            directory.pop_back();
        out.push_back(std::move(directory));
        if (comma == std::string_view::npos)
            break;
        option.remove_prefix(comma + 1);
    }
    return out;
}

bool outside_the_checkout(std::string_view directory) {
    return !directory.empty() && fs::path(directory).is_absolute();
}

}
