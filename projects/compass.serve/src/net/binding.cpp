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
#include <algorithm>
#include <cctype>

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

bool is_text(std::string_view text) {
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    const auto* const end = p + text.size();
    while (p < end) {
        const unsigned c = *p++;
        if (c == 0)
            return false;
        if (c < 0x80)
            continue;
        std::size_t more = 0;
        unsigned point = 0;
        unsigned least = 0;
        if ((c & 0xE0) == 0xC0) {
            more = 1;
            point = c & 0x1F;
            least = 0x80;
        } else if ((c & 0xF0) == 0xE0) {
            more = 2;
            point = c & 0x0F;
            least = 0x800;
        } else if ((c & 0xF8) == 0xF0) {
            more = 3;
            point = c & 0x07;
            least = 0x10000;
        } else {
            return false;
        }
        if (static_cast<std::size_t>(end - p) < more)
            return false;
        for (; more > 0; --more) {
            const unsigned next = *p++;
            if ((next & 0xC0) != 0x80)
                return false;
            point = (point << 6) | (next & 0x3F);
        }
        if (point < least || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF))
            return false;
    }
    return true;
}

bool is_json_text(std::string_view json) {
    if (!is_text(json))
        return false;
    // A backslash is only ever an escape inside a string, so a scan that
    // skips each escaped character finds every escaped NUL.
    for (std::size_t i = 0; i < json.size(); ++i) {
        if (json[i] != '\\')
            continue;
        if (json.substr(i + 1, 5) == "u0000")
            return false;
        ++i;
    }
    return true;
}

void require_json(const domain::http_request& request) {
    const auto declared = request.get_header("Content-Type");
    if (request.body.empty() && declared.empty())
        return;
    std::string type = declared.substr(0, declared.find(';'));
    while (!type.empty() && (type.back() == ' ' || type.back() == '\t'))
        type.pop_back();
    std::ranges::transform(type, type.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (type != "application/json")
        throw domain::refusal(domain::http_status::unsupported_media_type,
                              "unsupported_media_type",
                              "The body is " +
                                  (declared.empty() ? std::string("of no declared type")
                                                    : "of type " + declared) +
                                  "; send it as application/json.");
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
