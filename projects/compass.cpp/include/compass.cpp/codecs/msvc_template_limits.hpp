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
#ifndef COMPASS_CPP_CODECS_MSVC_TEMPLATE_LIMITS_HPP
#define COMPASS_CPP_CODECS_MSVC_TEMPLATE_LIMITS_HPP

#include "compass.codec/types/descriptor.hpp"

namespace compass::cpp::codecs {

/**
 * @brief Where MSVC stops with C1202 on the column lists a translation unit
 * builds, by the rule measured on MSVC 14.51 with ORE Studio's release
 * flags.
 *
 * The units are the ones CMake builds from each target's source list, a
 * component_files.cmake under projects/. A target is an add_library or
 * add_executable of the CMakeLists.txt beside the list whose sources are
 * the list's, or a copy of it its list(FILTER ... REGEX) calls filter, as
 * ORE Studio's services keep main.cpp out of their library; with no
 * CMakeLists.txt the list is one target. A target's sources, in list
 * order, batch to a unity unit, and each source
 * cmake/unity_exclusions.cmake keeps out of the unity build is compiled
 * alone. A unit includes its sources in order
 * and every header they reach through a quoted or angled include that
 * names a file of the checkout, by the includer's directory or by its path
 * below an include directory, each header once and after the headers it
 * includes. Counting every binding of every operator| chain in that order,
 * MSVC fails at the first that is binding budget of the unit or later and
 * binding length of its chain or later. Rule unit_over_budget: a unit
 * reaches that binding, reported on the line MSVC names, two bindings
 * before it. Rule struct_over_budget: one chain is longer than the widest
 * MSVC compiled alone, 600; it ran out of heap on 1,000. Each such chain
 * is reported once, and a unit that stops in it is not reported again.
 *
 * A finding's message names the target, never the unit's position, its
 * sources or the binding's count, so that a source added to the list
 * does not change it; its fix names them.
 */
extern const compass::codec::types::descriptor msvc_template_limits;

}

#endif
