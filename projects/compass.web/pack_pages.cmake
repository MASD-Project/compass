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
# Packs @compass/pages at VERSION into DESTINATION, compiled afresh into an
# empty STAGING directory, so the tarball holds only what the sources write
# today and not what the workspace's dist kept of a deleted module. A tarball
# of an earlier version left in DESTINATION goes first, so CI never uploads two.
#
#   cmake -DNPM=... -DWORKSPACE=... -DSTAGING=... -DDESTINATION=... -DVERSION=...
#         -P pack_pages.cmake
set(pages ${WORKSPACE}/packages/pages)

file(GLOB earlier "${DESTINATION}/compass-pages-*.tgz")
file(REMOVE ${earlier})
file(REMOVE_RECURSE "${STAGING}")
file(MAKE_DIRECTORY "${STAGING}" "${DESTINATION}")
file(COPY "${pages}/package.json" "${pages}/styles.css" "${pages}/src" DESTINATION "${STAGING}")

execute_process(
    COMMAND "${NPM}" exec --no -- tsc -p "${pages}/tsconfig.json"
        --outDir "${STAGING}/dist" --tsBuildInfoFile "${STAGING}/tsconfig.tsbuildinfo"
    WORKING_DIRECTORY "${WORKSPACE}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(
    COMMAND "${NPM}" pkg set version=${VERSION}
    WORKING_DIRECTORY "${STAGING}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(
    COMMAND "${NPM}" pack --pack-destination "${DESTINATION}"
    WORKING_DIRECTORY "${STAGING}"
    COMMAND_ERROR_IS_FATAL ANY)
