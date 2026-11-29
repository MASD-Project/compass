# -*- mode: cmake; cmake-tab-width: 4; indent-tabs-mode: nil -*-
#
# Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
#
# This program is free software; you can redistribute it and/or modify it under
# the terms of the GNU General Public License as published by the Free Software
# Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
# FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along with
# this program; if not, write to the Free Software Foundation, Inc., 51 Franklin
# Street, Fifth Floor, Boston, MA 02110-1301, USA.
#
set(name "compass.cpp")
set(lib_target_name ${name}.lib)

add_library(${lib_target_name}
    codecs/bff_list_requests.cpp
    codecs/catalogue.cpp
    codecs/core_link_edges.cpp
    codecs/exported_types.cpp
    codecs/forbid.cpp
    codecs/format_check.cpp
    codecs/limit.cpp
    codecs/msvc_template_limits.cpp
    codecs/forward_declarable_includes.cpp
    codecs/registrars.cpp
    codecs/route_auth.cpp
    codecs/shell.cpp
    codecs/stream_coverage.cpp
    codecs/test_case_reachability.cpp
    codecs/translation_unit_budget.cpp
    codecs/unique_type_names.cpp
    codecs/unity_collisions.cpp
    codecs/xml_family_census.cpp
    ops/column_chains.cpp
    ops/declarations.cpp
    ops/exported_types.cpp
    ops/forbid.cpp
    ops/format_check.cpp
    ops/glob.cpp
    ops/limit.cpp
    ops/lexer.cpp
    ops/paths.cpp
    ops/report.cpp
    ops/source_model.cpp
    ops/test_case_reachability.cpp
    ops/text.cpp
    ops/type_widths.cpp)

set_target_properties(${lib_target_name} PROPERTIES OUTPUT_NAME ${name})

target_include_directories(${lib_target_name} PUBLIC
    ${CMAKE_SOURCE_DIR}/projects/compass.cpp/include)

target_link_libraries(${lib_target_name}
    PUBLIC
        compass.codec.lib
        compass.platform.lib
    PRIVATE
        compass.model.lib)

compass_code_hash(${lib_target_name} codecs/code_hash.cpp
    compass::cpp::codecs compass.cpp/codecs/catalogue.hpp)
