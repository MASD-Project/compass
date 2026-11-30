#!/usr/bin/env python3
"""Assembles the recording of ORE Studio's MCP that the agent panel's run replays.

ORE Studio is not run. The script reads one committed file from a clone of
ORE Studio at a named commit with `git show`, projects/ores.agent/src/help.ts,
which declares ores.agent's `search_help` tool and the hand-written help index
it answers from, and writes both as JSON: the tool as ores.agent's MCP server
lists it, and every entry of the index with the URL search_help gives it.
agent_panel_run.py answers each search_help call from this file with a port of
help.ts's searchHelp.

Usage:
  agent_panel_ore_mcp.py <ORE Studio clone> [<commit>] > agent_panel/ore_mcp_recording.json
"""
import json
import re
import subprocess
import sys

FILE = "projects/ores.agent/src/help.ts"


def show(clone, commit, path):
    return subprocess.run(["git", "-C", clone, "show", f"{commit}:{path}"],
                          check=True, capture_output=True, text=True).stdout


def string_after(block, key):
    match = re.search(key + r":\s*\n?\s*'((?:[^'\\]|\\.)*)'", block)
    if not match:
        raise ValueError(f"no {key} in {block[:80]!r}")
    return match.group(1).replace("\\'", "'")


def main():
    clone = sys.argv[1]
    commit = subprocess.run(["git", "-C", clone, "rev-parse", sys.argv[2] if len(sys.argv) > 2 else "origin/main"],
                            check=True, capture_output=True, text=True).stdout.strip()
    source = show(clone, commit, FILE)
    docs_root = re.search(r"const docsRoot = '([^']+)'", source).group(1)
    repo_root = re.search(r"const repoRoot = '([^']+)'", source).group(1)
    stop_words = re.search(r"const stopWords = new Set\(\s*'([^']+)'", source).group(1).split()
    body = source[source.index("const sections = ["):source.index("];", source.index("const sections = ["))]
    index = []
    for block in re.findall(r"\{(.*?)\n    \}", body, re.S):
        entry = {key: string_after(block, key) for key in ("title", "topics", "keywords", "excerpt", "source")}
        entry["url"] = (repo_root + entry["source"] + ".org" if entry["source"].startswith("recipes/")
                        else docs_root + entry["source"] + ".html")
        index.append(entry)
    description = re.search(r"export const helpTool = \{\s*description:\s*'((?:[^'\\]|\\.)*)'", source).group(1)
    query_description = re.search(r"\.describe\(\s*'((?:[^'\\]|\\.)*)'", source).group(1)
    json.dump({
        "source": {
            "repository": "OreStudio",
            "commit": commit,
            "file": FILE,
            "blob": subprocess.run(["git", "-C", clone, "rev-parse", f"{commit}:{FILE}"],
                                   check=True, capture_output=True, text=True).stdout.strip(),
            "server": "ores.agent's MCP server (projects/ores.agent/src/mcp.ts registers every tool of src/tools.ts, search_help among them)",
        },
        "tools": [{
            "name": "search_help",
            "description": description,
            "inputSchema": {
                "type": "object",
                "properties": {"query": {"type": "string", "minLength": 1, "maxLength": 16000,
                                         "description": query_description}},
                "required": ["query"],
                "additionalProperties": False,
            },
        }],
        "stop_words": stop_words,
        "index": index,
    }, sys.stdout, indent=1, ensure_ascii=False)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
