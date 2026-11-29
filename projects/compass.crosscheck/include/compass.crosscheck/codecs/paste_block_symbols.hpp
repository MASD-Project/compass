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
#ifndef COMPASS_CROSSCHECK_CODECS_PASTE_BLOCK_SYMBOLS_HPP
#define COMPASS_CROSSCHECK_CODECS_PASTE_BLOCK_SYMBOLS_HPP

#include "compass.codec/types/descriptor.hpp"

namespace compass::crosscheck::codecs {

/**
 * @brief ORE Studio's paste-block gate: every qualified name a model's
 * pasted C++ block spells exists in the tree.
 *
 * A pasted block is a cpp source block of an org file under a component's
 * modeling directory whose header names :implements. It reaches the
 * compiler only when its component is regenerated, so a rename elsewhere
 * leaves it broken in silence. Rule unresolved_name: a name rooted at ores,
 * as ores::a::b, that no header under an include directory declares, where
 * a header declares (scope, identifier) for each identifier inside the
 * namespace, class, struct, union or enum braces of scope. A use counts as
 * a declaration, which errs towards resolving: it is a lint for a rename,
 * not a compiler. Rule nothing_to_check: the tree has no :implements
 * block, no header or no name rooted at ores in its blocks, so the check
 * would pass whatever the tree holds. Ported from
 * check_paste_block_symbols.py, which refused on the same three.
 */
extern const compass::codec::types::descriptor paste_block_symbols;

}

#endif
