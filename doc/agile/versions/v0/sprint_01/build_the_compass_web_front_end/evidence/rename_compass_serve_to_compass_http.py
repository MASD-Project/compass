"""Renames the component compass.serve to compass.http.

Moves projects/compass.serve, its include directory and its models with
git mv, so git log --follow traces each file, then rewrites the name in
every live file: the include paths, the namespace compass::serve, the CMake
targets and test names, the component name of the models and the codegen
catalogue, and the pages that name the component. The compass serve command
keeps its name.

Records of what was true then keep the old name: every page and evidence
file under doc/agile, except the two scripts continuous-linux.yml runs on
the live models. The task page says which open agile pages were edited by
hand.

Org tables whose rows changed width are aligned again with Emacs's
org-table-align. An org page the script changes gets today's #+updated:.

Safe to rerun: a second run moves nothing and changes nothing.

Usage:
  python3 -I rename_compass_serve_to_compass_http.py <repository root> [move] [rewrite]
With no phase it runs both. Commit after move and before rewrite: a
generated file whose namespace changes on most of its lines is no longer
similar enough for git to see a rename, so the move needs a commit of its
own for git log --follow to trace it.
Prints each moved path and each changed file with its count of edits.
"""
import datetime
import pathlib
import re
import subprocess
import sys

OLD = "projects/compass.serve"
NEW = "projects/compass.http"

HISTORICAL = ("doc/agile/",)

LIVE_UNDER_HISTORICAL = {
    "doc/agile/versions/v0/sprint_01/own_the_masd_meta_model/evidence/"
    "service_model_struct_check.py",
    "doc/agile/versions/v0/sprint_01/own_the_masd_meta_model/evidence/"
    "service_model_binding_check.py",
}

EVERYWHERE = [
    (re.compile(r"compass::serve\b"), "compass::http"),
    (re.compile(r"compass\.serve\b"), "compass.http"),
    (re.compile(r"compass_serve\b"), "compass_http"),
    (re.compile(r"\bCOMPASS_SERVE_"), "COMPASS_HTTP_"),
]

# In C++ outside the component, compass's other namespaces name it
# relatively, as serve::app or through the alias namespace serve.
CPP = [
    (re.compile(r"(?<![\w:])serve::"), "http::"),
    (re.compile(r"\bnamespace serve = "), "namespace http = "),
]

# The component's name in its models, in the codegen catalogue, and in the
# fixtures of the model and codegen tests, which use compass's own service
# as their example.
COMPONENT_NAME = [
    (re.compile(r"^#\+component: serve$", re.M), "#+component: http"),
    (re.compile(r"^:component:  serve$", re.M), ":component:  http"),
    (re.compile(r":model:operation:serve:"), ":model:operation:http:"),
    (re.compile(r'\bcomponent = "serve"'), 'component = "http"'),
    (re.compile(r'\bcomponent == "serve"'), 'component == "http"'),
    (re.compile(r"^\| serve \|", re.M), "| http |"),
]

COMPONENT_NAME_FILES = (
    NEW + "/modeling/",
    "projects/compass.codegen/library/component_catalogue.org",
    "projects/compass.codegen/tests/",
    "projects/compass.model/tests/",
)

TEXT_SUFFIXES = {".cpp", ".hpp", ".org", ".txt", ".cmake", ".yml", ".yaml",
                 ".py", ".sh", ".md", ".json", ".in", ".el", ".sql", ".tmpl"}


def git(root, *args):
    return subprocess.run(["git", "-C", str(root), *args], check=True,
                          capture_output=True, text=True).stdout


def mv(root, old, new):
    if (root / old).exists() and not (root / new).exists():
        git(root, "mv", old, new)
        print(f"moved {old} -> {new}")


def move(root):
    mv(root, OLD, NEW)
    mv(root, NEW + "/include/compass.serve", NEW + "/include/compass.http")
    for model in sorted((root / NEW / "modeling").glob("compass.serve.*.org")):
        rel = model.relative_to(root).as_posix()
        mv(root, rel, rel.replace("/compass.serve.", "/compass.http."))


def live(path):
    if path in LIVE_UNDER_HISTORICAL:
        return True
    if path.startswith(HISTORICAL):
        return False
    name = pathlib.PurePosixPath(path).name
    return (pathlib.PurePosixPath(path).suffix in TEXT_SUFFIXES
            or name in {"CMakeLists.txt", ".compass.org"})


def rules_for(path):
    rules = list(EVERYWHERE)
    if path.startswith("projects/") and path.endswith((".cpp", ".hpp")):
        rules += CPP
    if path.startswith(COMPONENT_NAME_FILES):
        rules += COMPONENT_NAME
    return rules


def aligned_before(old, i):
    # A table someone left unaligned stays as it was, so the diff shows only
    # the rename.
    row = lambda j: 0 <= j < len(old) and old[j].lstrip().startswith("|")
    start, end = i, i
    while row(start - 1):
        start -= 1
    while row(end + 1):
        end += 1
    return len({len(old[j].rstrip()) for j in range(start, end + 1)}) == 1


def changed_table_lines(before, after):
    old = before.splitlines()
    return [i + 1 for i, line in enumerate(after.splitlines())
            if line.lstrip().startswith("|") and old[i] != line
            and aligned_before(old, i)]


def align_tables(path, lines):
    # org-table-align on each changed row's table, the way Emacs aligns it
    # when a person edits the row.
    calls = " ".join(f"(progn (goto-char (point-min)) (forward-line {n - 1})"
                     " (org-table-align))" for n in lines)
    subprocess.run(["emacs", "--batch", "-Q", str(path), "--eval",
                    f"(progn (require 'org) (org-mode) {calls}"
                    " (save-buffer))"], check=True, capture_output=True)


def rewrite(root, today):
    for path in git(root, "ls-files").splitlines():
        if not live(path):
            continue
        file = root / path
        if not file.is_file() or file.is_symlink():
            continue
        try:
            before = file.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue
        after, edits = before, 0
        for pattern, replacement in rules_for(path):
            after, n = pattern.subn(replacement, after)
            edits += n
        if not edits:
            continue
        if path.endswith(".org"):
            after = re.sub(r"^#\+updated: .*$", f"#+updated: {today}", after,
                           count=1, flags=re.M)
        file.write_text(after, encoding="utf-8")
        if path.endswith(".org"):
            lines = changed_table_lines(before, after)
            if lines:
                align_tables(file, lines)
        print(f"{edits:4d} {path}")


def main():
    root = pathlib.Path(sys.argv[1]).resolve()
    phases = sys.argv[2:] or ["move", "rewrite"]
    if "move" in phases:
        move(root)
    if "rewrite" in phases:
        rewrite(root, datetime.date.today().isoformat())


if __name__ == "__main__":
    main()
