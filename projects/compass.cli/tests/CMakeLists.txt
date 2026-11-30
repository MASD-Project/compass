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
set(name "compass.cli")
set(lib_target_name ${name}.lib)
set(tests_target_name ${name}.tests)

add_executable(${tests_target_name}
    app_application_tests.cpp
    app_attribution_tests.cpp
    app_blames_tests.cpp
    app_blame_tests.cpp
    app_checks_tests.cpp
    app_codecs_tests.cpp
    app_codegen_tests.cpp
    app_commit_tests.cpp
    app_env_tests.cpp
    app_exceptions_tests.cpp
    app_hook_tests.cpp
    app_pipeline_tests.cpp
    app_provenance_tests.cpp
    app_ratchet_tests.cpp
    app_skill_levels_tests.cpp
    app_sync_tests.cpp
    app_test_export_tests.cpp
    app_untouched_tests.cpp
    config_arguments_tests.cpp
    config_precedence_tests.cpp
    config_check_documents_tests.cpp
    config_repository_file_tests.cpp
    config_serve_settings_tests.cpp
    io_version_tests.cpp
    ops_attribution_tests.cpp
    ops_blame_tests.cpp
    ops_open_reports_tests.cpp
    ops_provenance_tests.cpp
    ops_ratchet_tests.cpp)

target_link_libraries(${tests_target_name}
    PRIVATE
        ${lib_target_name}
        compass.ingest.lib
        compass.testing.lib
        Catch2::Catch2WithMain)

compass_add_catch2_tests(${name} ${tests_target_name})

add_test(NAME ${name}.end_to_end
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/end_to_end.sh
        $<TARGET_FILE:${name}.exe>)
set_tests_properties(${name}.end_to_end PROPERTIES LABELS ${name})

# The install script lays compass out in a POSIX home directory.
if(NOT WIN32)
    add_test(NAME ${name}.install
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/install_compass.sh
            ${CMAKE_SOURCE_DIR}/build/scripts/install_compass.sh
            $<TARGET_FILE:${name}.exe>)
    set_tests_properties(${name}.install PROPERTIES LABELS ${name})
endif()
