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
set(web_staged ${COMPASS_PUBLISH_DIRECTORY}/share/compass/web)

# npm ci is the reproducible install, so it runs only when the manifest or the
# lockfile changes, or when node_modules is gone: its output is the lockfile
# npm writes inside node_modules, not a stamp of the build tree's.
set(installed_lockfile ${web_dir}/node_modules/.package-lock.json)
add_custom_command(
    OUTPUT ${installed_lockfile}
    COMMAND ${COMPASS_NPM_EXECUTABLE} ci --no-audit --no-fund
    COMMAND ${CMAKE_COMMAND} -E touch ${installed_lockfile}
    DEPENDS ${web_dir}/package.json ${web_dir}/package-lock.json
        ${web_dir}/packages/pages/package.json ${web_dir}/packages/web/package.json
    WORKING_DIRECTORY ${web_dir}
    COMMENT "Installing compass.web's dependencies"
    VERBATIM)

# The build runs again only when a file it reads changes, or when the staged
# copy is gone. The pages' dist and the staged copy both start afresh, so a
# module a new build no longer writes is gone from the publish tree and from
# the @compass/pages tarball, as tsc --build would leave it in dist.
file(GLOB_RECURSE web_sources CONFIGURE_DEPENDS
    ${web_dir}/packages/*/src/*
    ${web_dir}/packages/*/package.json
    ${web_dir}/packages/*/tsconfig.json
    ${web_dir}/packages/pages/styles.css
    ${web_dir}/packages/web/index.html
    ${web_dir}/packages/web/vite.config.ts)
set(staged_index ${web_staged}/index.html)
add_custom_command(
    OUTPUT ${staged_index}
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${web_dir}/packages/pages/dist"
    COMMAND ${COMPASS_NPM_EXECUTABLE} run build
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${web_staged}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${web_dir}/packages/web/dist" "${web_staged}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${staged_index}"
    DEPENDS ${installed_lockfile} ${web_sources}
        ${web_dir}/tsconfig.base.json ${web_dir}/tsconfig.json
        ${PROJECT_SOURCE_DIR}/assets/images/compass_rose.svg
    WORKING_DIRECTORY ${web_dir}
    COMMENT "Building compass.web and staging it beside the compass binary"
    VERBATIM)

set(pages_version_copy ${CMAKE_CURRENT_BINARY_DIR}/pages)
set(pages_tarball ${CMAKE_BINARY_DIR}/packages/compass-pages-${PROJECT_VERSION}.tgz)
add_custom_command(
    OUTPUT ${pages_tarball}
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${pages_version_copy}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${pages_version_copy}" "${CMAKE_BINARY_DIR}/packages"
    COMMAND "${CMAKE_COMMAND}" -E copy
        "${web_dir}/packages/pages/package.json" "${web_dir}/packages/pages/styles.css"
        "${pages_version_copy}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${web_dir}/packages/pages/dist" "${pages_version_copy}/dist"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${web_dir}/packages/pages/src" "${pages_version_copy}/src"
    COMMAND "${CMAKE_COMMAND}" -E chdir "${pages_version_copy}"
        ${COMPASS_NPM_EXECUTABLE} pkg set version=${PROJECT_VERSION}
    COMMAND "${CMAKE_COMMAND}" -E chdir "${pages_version_copy}"
        ${COMPASS_NPM_EXECUTABLE} pack --pack-destination "${CMAKE_BINARY_DIR}/packages"
    DEPENDS ${staged_index} ${web_dir}/packages/pages/styles.css
    COMMENT "Packing @compass/pages for ores.web"
    VERBATIM)
add_custom_target(${name} ALL DEPENDS ${staged_index} ${pages_tarball})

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
    add_test(NAME ${name}.gateway
        COMMAND bash ${web_dir}/scripts/gateway_test.sh $<TARGET_FILE:compass.cli.exe>
            ${pages_tarball}
        WORKING_DIRECTORY ${web_dir})
    set_tests_properties(${name}.gateway PROPERTIES
        SKIP_RETURN_CODE 77
        TIMEOUT 600)
    list(APPEND web_tests ${name}.gateway)
    add_test(NAME ${name}.package
        COMMAND bash ${web_dir}/scripts/package_test.sh ${CMAKE_CPACK_COMMAND}
            ${CMAKE_BINARY_DIR})
    set_tests_properties(${name}.package PROPERTIES
        SKIP_RETURN_CODE 77
        TIMEOUT 600)
    list(APPEND web_tests ${name}.package)
endif()

set_tests_properties(${web_tests} PROPERTIES LABELS ${name} PROCESSORS 1)
set_property(GLOBAL APPEND PROPERTY COMPASS_TEST_COMPONENTS ${name})
