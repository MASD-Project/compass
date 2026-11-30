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
# compass.web is TypeScript with no compiled target, so this file wires its npm
# build into the CMake build, as ORE Studio's projects/ores.web/CMakeLists.txt
# does. compass serve serves the build from share/compass/web beside the
# directory of its binary, so the build stages it there in the publish tree and
# the package installs it at the same place.
#
# A host with no npm skips the component with a warning: the C++ tree neither
# links nor tests anything here, and compass serve then says compass.web is
# not installed.
option(COMPASS_WEB_ENABLED "Build the TypeScript web front end (compass.web)" ON)
if(NOT COMPASS_WEB_ENABLED)
    return()
endif()

# Windows ships npm as npm.cmd, which find_program does not try unless named.
find_program(COMPASS_NPM_EXECUTABLE NAMES npm.cmd npm)
if(NOT COMPASS_NPM_EXECUTABLE)
    message(WARNING "npm was not found, so compass.web will not be built. "
        "Install Node.js 22 or later to build it.")
    return()
endif()

set(name "compass.web")
set(web_dir ${CMAKE_CURRENT_SOURCE_DIR})
set(dependencies_stamp ${CMAKE_CURRENT_BINARY_DIR}/compass_web_dependencies.stamp)
set(web_staged ${COMPASS_PUBLISH_DIRECTORY}/share/compass/web)

# npm ci is the reproducible install, so it runs only when the manifest or the
# lockfile changes.
add_custom_command(
    OUTPUT ${dependencies_stamp}
    COMMAND ${COMPASS_NPM_EXECUTABLE} ci --no-audit --no-fund
    COMMAND ${CMAKE_COMMAND} -E touch ${dependencies_stamp}
    DEPENDS ${web_dir}/package.json ${web_dir}/package-lock.json
        ${web_dir}/packages/pages/package.json ${web_dir}/packages/web/package.json
    WORKING_DIRECTORY ${web_dir}
    COMMENT "Installing compass.web's dependencies"
    VERBATIM)

# Staging copies afresh, so a file a new build no longer writes is gone from
# the publish tree too.
add_custom_target(${name} ALL
    COMMAND ${COMPASS_NPM_EXECUTABLE} run build
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${web_staged}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${web_dir}/packages/web/dist" "${web_staged}"
    DEPENDS ${dependencies_stamp}
    WORKING_DIRECTORY ${web_dir}
    COMMENT "Building compass.web and staging it beside the compass binary"
    VERBATIM)

install(DIRECTORY ${web_staged}/ DESTINATION share/compass/web)

# The checks are ctest entries rather than steps of the build, as ores.web's
# are. They carry the component's label, which the memcheck run leaves out:
# valgrind cannot check Node. The typecheck rewrites the pages' dist, which the
# web package's tests import, so the two never run together.
add_test(NAME ${name}.typecheck
    COMMAND ${COMPASS_NPM_EXECUTABLE} run typecheck
    WORKING_DIRECTORY ${web_dir})
add_test(NAME ${name}.format
    COMMAND ${COMPASS_NPM_EXECUTABLE} run format:check
    WORKING_DIRECTORY ${web_dir})
add_test(NAME ${name}.tests
    COMMAND ${COMPASS_NPM_EXECUTABLE} run test
    WORKING_DIRECTORY ${web_dir})
set_tests_properties(${name}.typecheck ${name}.tests PROPERTIES
    RESOURCE_LOCK compass_web_dist)
set(web_tests ${name}.typecheck ${name}.format ${name}.tests)

# The shell test starts compass serve against a throwaway cluster, which needs
# PostgreSQL's server programs and a POSIX shell.
if(UNIX)
    add_test(NAME ${name}.shell
        COMMAND bash ${web_dir}/scripts/shell_test.sh $<TARGET_FILE:compass.cli.exe>
        WORKING_DIRECTORY ${web_dir})
    set_tests_properties(${name}.shell PROPERTIES
        SKIP_RETURN_CODE 77
        RESOURCE_LOCK compass_web_dist
        TIMEOUT 300)
    list(APPEND web_tests ${name}.shell)
endif()

set_tests_properties(${web_tests} PROPERTIES LABELS ${name} PROCESSORS 1)
set_property(GLOBAL APPEND PROPERTY COMPASS_TEST_COMPONENTS ${name})
