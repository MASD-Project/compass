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
#include "compass.cpp/ops/report.hpp"

#include <algorithm>
#include <string>

namespace compass::cpp::ops {

void report(compass::codec::types::diagnostic_table& out,
    std::string_view file, std::uint32_t offset, std::uint32_t rule,
    std::string_view message, std::string_view fix) {
    namespace ct = compass::codec::types;
    out.add({.document = compass::org::types::document_id::none(),
        .range = {offset, offset},
        .rule = ct::rule_id{rule},
        .level = ct::severity::error,
        .message = message,
        .fix = fix,
        .file = file});
}

void refuse(compass::codec::types::file_output& out, std::string_view output,
    std::string_view why, std::string_view fix) {
    report(out.refusals, output, 0, 0, std::string(output) +
        " is not generated: " + std::string(why), fix);
}

bool report_unconfigured(compass::codec::types::diagnostic_table& out,
    std::uint32_t rule, std::string_view codec,
    std::span<const path_setting> settings, setting_kind kind,
    std::string_view where) {
    namespace ct = compass::codec::types;
    if (std::ranges::any_of(settings, &path_setting::set))
        return false;
    std::string names;
    for (std::size_t k = 0; k < settings.size(); ++k)
        names += std::string(k == 0 ? "" : k + 1 == settings.size()
            ? " or " : ", ") + std::string(settings[k].name);
    const bool option = kind == setting_kind::option;
    const auto message = std::string(codec) + " is enabled but none of its "
        "paths are set, so it reads and writes nothing: " + (option
            ? "set one or more of the options " : "give one or more of the "
            "tables ") + names + " in " + std::string(where);
    const auto fix = option ? "Set the options in the codec's row of "
        + std::string(where) + ", or disable the codec."
        : "Add the tables to " + std::string(where) +
            ", or disable the codec.";
    out.add({.document = compass::org::types::document_id::none(),
        .range = {0, 0},
        .rule = ct::rule_id{rule},
        .level = ct::severity::warning,
        .message = message,
        .fix = fix,
        .file = where});
    return true;
}

std::string listed(std::span<const std::string> problems) {
    std::string out;
    for (const auto& p : problems) {
        if (!out.empty())
            out += "; ";
        out += p;
    }
    return out;
}

}
