#!/usr/bin/env python3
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
"""Compare what msvc_template_limits reports with what MSVC did on CI.

    python3 build/scripts/msvc_template_limits_vs_ci.py <checkout> \
        <compass check output> <gh run view --log-failed output> [<units.tsv>]

The log is of an ORE Studio CI run of the checkout's commit. Ninja prints a
[n/N] line when an edge finishes, and FAILED: before the output of one that
failed, so every unity unit an MSVC job names on a [n/N] line finished, and
failed only when a FAILED: line names it. A reported unit MSVC failed on is
a true positive, one it built a false positive, and a unit it failed on
with C1202 that is not reported a false negative. Units MSVC never reached
are counted apart. With a fourth argument, the units MSVC finished are
written there as target, unit and outcome rows.

A unit is a CMake target's unity unit: a library's, an executable's or a
test suite's, by the <target>.dir/Unity/unity_<n>_cxx of the log. The
check names the unit in its fix, by the directory of its list and, for a
target that filters the list, the variable that holds the target's
sources; the CMakeLists.txt there names the target that compiles that
variable. A source compiled alone is not a unity unit and is not
compared.
"""

import pathlib
import re
import sys

UNIT = re.compile(r"([\w.]+)\.dir[\\/]Unity[\\/]unity_(\d+)_cxx")
REPORTED = re.compile(r"msvc_template_limits/unit_over_budget: .*"
                      r": unity unit (\d+) of (?:the (\w+) of )?(\S+) \(")
SET = re.compile(r'\bset\(\s*(\w+)\s+"?([^\s")]+)"?\s*\)')
ADDED = re.compile(r"\badd_(?:library|executable)\(\s*([^\s)]+)\s+"
                   r"(?:(?:STATIC|SHARED|MODULE|OBJECT|WIN32|MACOSX_BUNDLE|"
                   r"EXCLUDE_FROM_ALL)\s+)*\$\{(\w+)\}")
VARIABLE = re.compile(r"\$\{(\w+)\}")


def target_of(lists, variable):
    """The target the CMakeLists.txt text lists compiles variable into."""
    text = re.sub(r"#[^\n]*", "", lists)
    values = dict(SET.findall(text))

    def expand(v, depth=0):
        if depth > 8:
            return v
        return VARIABLE.sub(lambda m: expand(values.get(m.group(1), ""),
                                             depth + 1), v)

    for expr, v in ADDED.findall(text):
        if v == variable:
            return expand(expr)
    raise SystemExit(f"no target compiles ${{{variable}}}")


def outcomes(log):
    done, failed, c1202 = set(), set(), False
    for line in open(log, errors="replace"):
        if not line.startswith("windows-msvc"):
            continue
        c1202 = c1202 or "C1202" in line
        m = UNIT.search(line)
        if not m:
            continue
        key = (m.group(1), int(m.group(2)))
        if "FAILED:" in line:
            failed.add(key)
        elif re.search(r"\[\d+/\d+\]", line):
            done.add(key)
    return {k: ("failed" if k in failed else "ok") for k in done | failed}, c1202


def main() -> int:
    root = pathlib.Path(sys.argv[1])
    reported = set()
    for line in open(sys.argv[2]):
        m = REPORTED.search(line)
        if m:
            lists = (root / m.group(3) / "CMakeLists.txt").read_text()
            target = target_of(lists, m.group(2) or "files")
            reported.add((target, int(m.group(1))))
    built, c1202 = outcomes(sys.argv[3])
    if len(sys.argv) > 4:
        rows = [f"{t}\t{u}\t{o}" for (t, u), o in sorted(built.items())]
        pathlib.Path(sys.argv[4]).write_text(
            "target\tunit\toutcome\n" + "\n".join(rows) + "\n")
    failed = sorted(k for k, o in built.items() if o == "failed")
    print(f"reported {len(reported)}; MSVC finished {len(built)} units, "
          f"failed {failed}, the log {'has' if c1202 else 'has no'} C1202")
    print(f"true positives: {sorted(reported & set(failed))}")
    print("false positives: "
          f"{sorted(k for k in reported if built.get(k) == 'ok')}")
    missed = sorted(k for k in failed if k not in reported)
    print(f"failed and not reported: {missed}"
          + (" (none of them for C1202)" if missed and not c1202 else ""))
    print("built and quiet: "
          f"{sum(1 for k, o in built.items() if o == 'ok' and k not in reported)}")
    unreached = sorted(k for k in reported if k not in built)
    print(f"reported, not reached by MSVC: {len(unreached)}, in "
          f"{sorted({t for t, _ in unreached})}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
