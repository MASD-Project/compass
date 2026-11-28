#!/bin/sh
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
# hdiutil_create_checked.sh — the hdiutil that CPack's DragNDrop generator
# runs, wired in through CPACK_COMMAND_HDIUTIL.
#
# On macOS 26, "hdiutil create" can exit 0 and leave an image that no hdiutil
# verb can read: its block table names an offset past the end of the data
# fork. It happens while other processes write to the disk, which is the
# state a build leaves behind when the package target runs straight after the
# last link. CPack trusts the exit code, so its next step, "hdiutil convert",
# fails with "corrupt image". The same verb also fails outright now and then
# with "Resource busy".
#
# So a create counts as done only when hdiutil can read the image back. A
# create that fails either way runs again, since -ov makes it overwrite its
# own output. Every other verb passes straight through.
hdiutil=/usr/bin/hdiutil

if [ "${1:-}" != "create" ]; then
    exec "$hdiutil" "$@"
fi

# CPack puts the image path last.
for image in "$@"; do :; done

attempts=5
attempt=1
while :; do
    if "$hdiutil" "$@"; then
        if "$hdiutil" imageinfo "$image" > /dev/null 2>&1; then
            exit 0
        fi
        echo "hdiutil create exited 0 but hdiutil cannot read $image" \
            "(attempt $attempt of $attempts)" >&2
    else
        echo "hdiutil create failed (attempt $attempt of $attempts)" >&2
    fi
    if [ "$attempt" -ge "$attempts" ]; then
        exit 1
    fi
    sleep $((attempt * 2))
    attempt=$((attempt + 1))
done
