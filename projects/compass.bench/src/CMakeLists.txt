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
set(name "compass.bench")
set(lib_target_name ${name}.lib)
set(exe_target_name ${name}.exe)

add_library(${lib_target_name}
    io/compile_commands.cpp
    io/report.cpp
    ops/campaign_stage.cpp
    ops/codecs_stage.cpp
    ops/gc_stage.cpp
    ops/html_stage.cpp
    ops/ids_stage.cpp
    ops/include_graph.cpp
    ops/include_resolve.cpp
    ops/include_scan.cpp
    ops/includes_stage.cpp
    ops/listing.cpp
    ops/model_corpus.cpp
    ops/models_stage.cpp
    ops/org_dump.cpp
    ops/org_stage.cpp
    ops/parse.cpp
    ops/parse_stage.cpp
    ops/partition.cpp
    ops/read_stage.cpp
    ops/render_stage.cpp
    ops/search_paths.cpp
    ops/search_stage.cpp
    ops/store_stage.cpp
    ops/testing_stage.cpp
    ops/types_stage.cpp
    ops/warm_stage.cpp)

set_target_properties(${lib_target_name} PROPERTIES OUTPUT_NAME ${name})

target_include_directories(${lib_target_name} PUBLIC
    ${CMAKE_SOURCE_DIR}/projects/compass.bench/include)

target_link_libraries(${lib_target_name}
    PUBLIC
        compass.codec.lib
        compass.codegen.lib
        compass.db.lib
        compass.html.lib
        compass.ingest.lib
        compass.model.lib
        compass.platform.lib
        compass.serve.lib
        compass.store.lib
        Threads::Threads
        unofficial::tree-sitter::tree-sitter
    PRIVATE
        compass.cli.lib
        unofficial::tree-sitter-cpp::tree-sitter-cpp
        unofficial::tree-sitter-sql::tree-sitter-sql)

add_executable(${exe_target_name}
    main.cpp)

set_target_properties(${exe_target_name} PROPERTIES OUTPUT_NAME compass-bench)

target_link_libraries(${exe_target_name}
    PRIVATE
        ${lib_target_name}
        compass.cli.lib)
