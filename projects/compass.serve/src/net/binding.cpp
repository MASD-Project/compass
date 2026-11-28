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
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_http_service_binding_impl.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.serve/net/binding.hpp"

namespace compass::serve::net {

namespace {

int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

std::string form_decoded(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            out += ' ';
            continue;
        }
        if (text[i] == '%' && i + 2 < text.size()) {
            const auto high = hex_value(text[i + 1]);
            const auto low = hex_value(text[i + 2]);
            if (high >= 0 && low >= 0) {
                out += static_cast<char>(high * 16 + low);
                i += 2;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

}

std::vector<std::pair<std::string, std::string>> query_parameters(std::string_view target) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto mark = target.find('?');
    if (mark == std::string_view::npos)
        return out;
    auto query = target.substr(mark + 1);
    if (const auto hash = query.find('#'); hash != std::string_view::npos)
        query = query.substr(0, hash);
    while (!query.empty()) {
        const auto amp = query.find('&');
        const auto pair = query.substr(0, amp);
        if (!pair.empty()) {
            const auto eq = pair.find('=');
            out.emplace_back(form_decoded(pair.substr(0, eq)),
                eq == std::string_view::npos ? std::string()
                                             : form_decoded(pair.substr(eq + 1)));
        }
        if (amp == std::string_view::npos)
            break;
        query.remove_prefix(amp + 1);
    }
    return out;
}

binding::binding(const domain::http_request& request)
    : request_(request)
    , parameters_(query_parameters(request.target))
    , read_(parameters_.size(), false) {}

std::vector<std::string> binding::take(std::string_view name) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < parameters_.size(); ++i)
        if (parameters_[i].first == name) {
            read_[i] = true;
            out.push_back(parameters_[i].second);
        }
    return out;
}

void binding::finish() const {
    for (std::size_t i = 0; i < parameters_.size(); ++i)
        if (!read_[i])
            throw domain::refusal::invalid("The query parameter " + parameters_[i].first +
                                           " is not one this route takes.");
}

}
