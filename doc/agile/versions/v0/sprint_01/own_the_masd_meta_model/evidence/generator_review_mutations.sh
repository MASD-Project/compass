#!/bin/bash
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
# usage: generator_review_mutations.sh <old compass> <new compass> <clone> <main commit>
#
# Makes the three mutations of compass.db.section.org that the review of
# #195 made, on a scratch clone of compass: * Foreign keys misspelt, the
# schema misspelt, a column of SQL type uuid with no C++ type. The old
# binary runs on <main commit> with the mutation, the new one on the
# clone's HEAD with it. Prints each run's exit status and first
# diagnostic, and for the schema whether schema.sql loses corpus.section.
set -uo pipefail
old="$1"; new="$2"; clone="$3"; main="$4"
model=projects/compass.db/modeling/compass.db.section.org
cd "$clone" || exit 2
base=$(git rev-parse HEAD)

mutate() {
    local name="$1" expr="$2"
    for bin in old new; do
        local b status=0
        [ "$bin" = old ] && b="$old" || b="$new"
        git checkout -q "$([ "$bin" = old ] && echo "$main" || echo "$base")"
        sed -i "$expr" "$model"
        git -c user.name=scratch -c user.email=scratch@example.invalid \
            commit -qam "$name"
        "$b" diff --files >/dev/null 2>err.txt || status=$?
        echo "$name, $bin: exit $status; $(grep -m1 -E 'compass:|section|corpsu|uuid|Foreign' err.txt | cut -c1-220)"
        if [ "$name" = schema ]; then
            "$b" diff --files 2>/dev/null | grep -c '^-CREATE TABLE corpus.section' |
                sed "s/^/$name, $bin: CREATE TABLE corpus.section lines removed from schema.sql: /"
        fi
    done
}

mutate section 's/^\* Foreign keys$/* Foreign key/'
mutate schema 's/^:schema:  *corpus$/:schema:  corpsu/'
mutate cpp_type 's/^:type:  text$/:type:  uuid/'
git checkout -q "$base"
