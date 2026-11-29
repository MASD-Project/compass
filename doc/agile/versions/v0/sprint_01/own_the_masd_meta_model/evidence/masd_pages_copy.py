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
"""Copy the MASD-class pages and template families of ORE Studio into compass.

usage: masd_pages_copy.py <ORE Studio extract> <compass checkout> [--write]
       masd_pages_copy.py --sources <ORE Studio extract>

The extract is ORE Studio at a commit, read without touching its repository.
The copy in compass was made from 7ecea3088c:
  git --git-dir=<ORE Studio git dir> archive 7ecea3088c projects/modeling \
      projects/ores.codegen/library | tar -x -C <extract>

Without --write it prints the plan. The copy keeps every ORE :ID:, names the
compass page in each tangle header, points an id: link whose target compass
lacks at compass's 404 page, and points a compass link at the 404 page to the
copied page whose title it names. Run over compass d3b95ce5 it reproduces the
same bytes; once the copies are tracked it refuses to overwrite them.

With --sources it prints the ORE Studio path of every file it copies, one per
line, and reads nothing from compass.
"""
import pathlib
import re
import subprocess
import sys

NOT_FOUND = "4D3C2B1A-9E8F-4A7B-6C5D-3E2F1A0B9C8D"
ORE_LIB = "projects/ores.codegen/library/templates"
COMPASS_LIB = "share/masd/templates"

MODELING = [
    "assets_facet", "documentation_facet", "type_definition_facet",
    "variability_feature_append_insert",
    "variability_feature_cmake_license", "variability_feature_cpp_license",
    "variability_feature_sql_license", "variability_feature_current_state",
    "variability_feature_extra_checks", "variability_feature_extra_delete_sets",
    "variability_feature_fk_copy_validations",
    "variability_feature_text_code_validations",
    "variability_feature_has_pagination", "variability_feature_has_parent_id",
    "variability_feature_has_parent_scoped_list",
    "variability_feature_parent_key_field",
    "variability_feature_parent_key_param",
    "variability_feature_has_uuid_primary_key", "variability_feature_read_only",
    "variability_read_model", "variability_read_only_current_state",
    "variability_table_less_record", "variability_sql_only_store",
]
SPACE_NODES = ["ores.doc", "ores.cmake", "ores.plantuml"]
FAMILIES = ["ores.cpp.component", "ores.cpp.scaffold", "ores.cpp.enum"]

ID_RE = re.compile(r"^:ID:\s*(\S+)", re.M)
TITLE_RE = re.compile(r"^#\+title:\s*(.+)$", re.M)
LINK_RE = re.compile(r"\[\[id:([0-9A-Fa-f-]+)\]\[([^\]]*)\]\]")
TANGLE_RE = re.compile(r":tangle (\S+)")
HEADER_RE = re.compile(r"tangled from \S+\.org\.")
RETANGLE_RE = re.compile(
    r"The full template source\. Edit here and re-tangle with\n"
    r"=compass build --direct tangle_codegen_templates= to regenerate\n"
    r"=library/templates/([^=]+)=\.")
RUN_TANGLE = ("Edit this document, then run the\n"
              "tangle (=compass build --direct tangle_codegen_templates=).")
SKIPPED_ROOTS = ("build", ".git", "vcpkg")


def plan(ore):
    """(ORE path, compass path, owning archetype page or None) per copy."""
    pairs = [(f"projects/modeling/{m}.org", f"projects/modeling/{m}.org", None)
             for m in MODELING]
    lib = ore / ORE_LIB
    pages = [f"{n}.org" for n in SPACE_NODES]
    for family in FAMILIES:
        pages += sorted(p.name for p in lib.glob(f"{family}.org"))
        pages += sorted(p.name for p in lib.glob(f"{family}.*.org"))
    for page in pages:
        pairs.append((f"{ORE_LIB}/{page}", f"{COMPASS_LIB}/{page}", page))
        for target in TANGLE_RE.findall((lib / page).read_text()):
            pairs.append((f"{ORE_LIB}/{target}", f"{COMPASS_LIB}/{target}", page))
    return pairs


def org_files(root, skip=frozenset()):
    for path in root.rglob("*.org"):
        rel = path.relative_to(root)
        if path.is_file() and str(rel) not in skip and rel.parts[0] not in SKIPPED_ROOTS:
            yield rel, path


def compass_ids(root, skip):
    ids = {}
    for rel, path in org_files(root, skip):
        for i in ID_RE.findall(path.read_text(errors="replace")):
            ids.setdefault(i.upper(), []).append(str(rel))
    return ids


def adjust_template(text, page):
    text = HEADER_RE.sub(f"tangled from {COMPASS_LIB}/{page}.", text)
    text = text.replace(RUN_TANGLE, "Edit this document; compass's =tangle=\n"
                        "codec writes the =.mustache=.")
    return RETANGLE_RE.sub(
        lambda m: "The full template source. compass's =tangle= codec writes it to\n"
                  f"={m.group(1)}= beside this page.", text)


def main():
    if sys.argv[1] == "--sources":
        for src, _, _ in plan(pathlib.Path(sys.argv[2])):
            print(src)
        return
    ore, compass = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    write = "--write" in sys.argv
    pairs = plan(ore)
    destinations = {dst for _, dst, _ in pairs}
    tracked = set(subprocess.run(["git", "-C", str(compass), "ls-files"],
                                 capture_output=True, text=True,
                                 check=True).stdout.split("\n"))
    existing = compass_ids(compass, destinations)
    copied = {}
    for src, dst, _ in pairs:
        if dst in tracked:
            sys.exit(f"refusing: {dst} is already compass's own file")
        text = (ore / src).read_text()
        for i in ID_RE.findall(text):
            if i.upper() in existing:
                sys.exit(f"refusing: {src} has {i}, held by {existing[i.upper()]}")
            title = TITLE_RE.search(text)
            copied[i.upper()] = title.group(1).strip() if title else ""
    known = set(existing) | set(copied)

    retargeted = []

    def to_404(m):
        if m.group(1).upper() in known:
            return m.group(0)
        retargeted.append(m.group(1))
        return f"[[id:{NOT_FOUND}][{m.group(2)}]]"

    outputs = {}
    for src, dst, page in pairs:
        text = (ore / src).read_text()
        if page:
            text = adjust_template(text, page)
        if dst.endswith(".org"):
            text = LINK_RE.sub(to_404, text)
        outputs[dst] = text

    by_title = {t.lower(): i for i, t in copied.items()}
    restored = []
    for rel, path in org_files(compass, destinations):
        text = path.read_text(errors="replace")
        if NOT_FOUND not in text:
            continue

        def restore(m):
            if m.group(1).upper() != NOT_FOUND:
                return m.group(0)
            hit = by_title.get(m.group(2).strip().lower())
            if not hit:
                return m.group(0)
            restored.append((str(rel), m.group(2), hit))
            return f"[[id:{hit}][{m.group(2)}]]"

        new = LINK_RE.sub(restore, text)
        if new != text:
            outputs[str(rel)] = new

    print(f"copies: {len(pairs)}")
    for src, dst, _ in pairs:
        print(f"  {src} -> {dst}")
    print(f"links pointed at 404: {len(retargeted)} "
          f"({len(set(retargeted))} distinct ids)")
    print(f"compass links restored from 404: {len(restored)}")
    for r in restored:
        print("  ", *r)
    if write:
        for dst, text in outputs.items():
            out = compass / dst
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(text)


main()
