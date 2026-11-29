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
#ifndef COMPASS_CPP_OPS_COLUMN_CHAINS_HPP
#define COMPASS_CPP_OPS_COLUMN_CHAINS_HPP

#include <cstdint>
#include <vector>
#include "compass.cpp/ops/lexer.hpp"

/**
 * @brief The column lists a C++ source builds by a chain of operator|, as
 * ORE Studio's entity headers do.
 */
namespace compass::cpp::ops {

/**
 * @brief One chain: where the name of each of its bindings is, in order. A
 * binding is a call of key, bind, key_text or bind_text, with any
 * qualifier, that follows a |. A ; ends the chain. A binding passed as an
 * argument, as make_columns takes them, follows no | and is no chain's.
 */
using column_chain = std::vector<std::uint32_t>;

/**
 * @brief Each chain of @p l, in the order its first binding comes.
 */
[[nodiscard]] std::vector<column_chain> column_chains(const lexed& l);

}

#endif
