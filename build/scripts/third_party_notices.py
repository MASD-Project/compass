#!/usr/bin/env python3
"""Write THIRD_PARTY_NOTICES for the libraries a compass package links.

Two sources are read: the copyright file vcpkg installs beside each package,
and the system's own documentation for the system libraries compass links
(libpq, PCRE2, OpenSSL, zlib). Identical licence texts are grouped once and
list every library that carries them, so a package's notices stay readable.

Run by CMake at configure time; also runnable by hand:

    build/scripts/third_party_notices.py --vcpkg <installed-dir> --output out
"""

import argparse
import hashlib
import sys
from pathlib import Path

SYSTEM_PACKAGES = (
    "libpq", "libpcre2", "libssl", "zlib", "libzstd", "liblzma", "libbz2",
)


def read(path):
    try:
        return path.read_text(encoding="utf-8", errors="replace").strip()
    except OSError:
        return ""


def vcpkg_notices(installed):
    found = {}
    share = Path(installed) / "share"
    if not share.is_dir():
        return found
    for copyright_file in sorted(share.glob("*/copyright")):
        text = read(copyright_file)
        if text:
            found.setdefault(copyright_file.parent.name, text)
    return found


def system_notices(doc):
    found = {}
    root = Path(doc)
    if not root.is_dir():
        return found
    for entry in sorted(root.iterdir()):
        if not entry.name.startswith(SYSTEM_PACKAGES):
            continue
        text = read(entry / "copyright")
        if text:
            found.setdefault(entry.name, text)
    return found


def render(libraries, version):
    groups = {}
    for name, text in libraries.items():
        digest = hashlib.sha256(text.encode("utf-8")).hexdigest()
        groups.setdefault(digest, {"names": [], "text": text})["names"].append(name)
    lines = [
        "THIRD PARTY NOTICES",
        "===================",
        "",
        f"compass {version} links the third-party libraries below. Each entry",
        "carries the copyright notice and licence of the library as it ships",
        "with the package.",
        "",
    ]
    for group in sorted(groups.values(), key=lambda g: sorted(g["names"])[0].lower()):
        names = sorted(group["names"], key=str.lower)
        lines.append("-" * 72)
        lines.append(", ".join(names))
        lines.append("")
        lines.append(group["text"])
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vcpkg", action="append", default=[],
                        help="a vcpkg installed directory; repeatable")
    parser.add_argument("--doc", default="/usr/share/doc",
                        help="the system's documentation directory")
    parser.add_argument("--version", default="", help="the compass version")
    parser.add_argument("--output", required=True)
    args = parser.parse_args(argv)

    libraries = {}
    for installed in args.vcpkg:
        libraries.update(vcpkg_notices(installed))
    libraries.update(system_notices(args.doc))
    if not libraries:
        print("no third-party licence texts found", file=sys.stderr)
        return 1
    Path(args.output).write_text(render(libraries, args.version or "(unknown)"),
                                 encoding="utf-8")
    print(f"{args.output}: {len(libraries)} libraries")
    return 0


if __name__ == "__main__":
    sys.exit(main())
