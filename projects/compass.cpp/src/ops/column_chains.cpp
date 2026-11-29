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
#include "compass.cpp/ops/column_chains.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace compass::cpp::ops {

namespace {

constexpr std::array<std::string_view, 4> binders{"key", "bind",
    "key_text", "bind_text"};

}

std::vector<column_chain> column_chains(const lexed& l) {
    const std::string_view code(l.code);
    const auto t = tokens_of(l);
    const auto text = [&](std::size_t k) {
        return code.substr(t[k].begin, t[k].end - t[k].begin);
    };
    const auto is = [&](std::size_t k, std::string_view s) {
        return t[k].kind == token_kind::punct && text(k) == s;
    };
    std::vector<column_chain> out;
    column_chain current;
    for (std::size_t k = 0; k < t.size(); ++k) {
        if (is(k, ";")) {
            if (!current.empty())
                out.push_back(std::move(current));
            current.clear();
            continue;
        }
        if (t[k].kind != token_kind::name || k + 1 == t.size() ||
            !is(k + 1, "(") ||
            std::ranges::find(binders, text(k)) == binders.end())
            continue;
        auto start = k;
        while (start >= 2 && is(start - 1, "::") &&
               t[start - 2].kind == token_kind::name)
            start -= 2;
        if (start > 0 && is(start - 1, "|"))
            current.push_back(t[k].begin);
    }
    if (!current.empty())
        out.push_back(std::move(current));
    return out;
}

}
