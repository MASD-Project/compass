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
"""Writes the MCP archetype pages of masd.cpp.http-service from compass.serve.

usage: mcp_transport_family.py <checkout>

compass's MCP transport was first written in place, under
projects/compass.serve/include/compass.serve/mcp and src/mcp, and compiled and
tested there. This turns each file into an archetype page of
share/masd/templates whose template is the file with the component's
namespace, include root and guard prefix, and the JSON codec runtime's
namespace and include root, made parameters, so a render for compass.serve
gives back the file. It is the lever http_service_family.py is for the copied
route machinery; once it has run, the pages are the source.
"""
import pathlib
import sys
import textwrap

FACET_ID = "58BCC011-F984-4DAA-B054-F3692C529F38"
ORE_MCP = "projects/ores.http/api/"
DESIGN = ("Written by compass, not copied: ORE Studio's transport is not on "
          "main. It follows the behaviour table of the alignment design and "
          "the structure, names and messages of ORE Studio's uncommitted "
          "transport, read on 2026-11-28, so a later diff against ORE "
          "Studio's merged files is small.")

# name, :ID:, rendered file, ORE Studio file it is written to, what it holds,
# how it differs
FILES = [
    ("mcp_tools", "2CC7789E-B095-485A-A023-33F1736EA48C",
     "include/compass.serve/mcp/tools.hpp",
     "include/ores.http.api/mcp/tools.hpp",
     "tool, tool_result and tool_provider: a tool as tools/list states it, "
     "what a call answers, and the seam a provider of tools fills.",
     "A tool states all three of MCP's hints, readOnlyHint, destructiveHint "
     "and idempotentHint, where ORE Studio's states readOnlyHint. A tool's "
     "schema has no default text: the endpoint writes any object when it is "
     "empty. tool_result has structured, a JSON text answered as "
     "structuredContent too. call takes the tool's name by value."),
    ("mcp_session_registry", "F0FBF01C-DD02-4B05-A0CF-14CF8EA61AC2",
     "include/compass.serve/mcp/session_registry.hpp",
     "include/ores.http.api/mcp/session_registry.hpp",
     "session_registry: the MCP sessions an endpoint has opened, each bound "
     "to its owner, idle ones ended and each owner's count capped.",
     "A session keeps the client's name from initialize beside its protocol "
     "revision, and touch answers the session rather than a standing, "
     "because the client's name is the local actor of every call. No export "
     "macro."),
    ("mcp_session_registry_impl", "E5B739EB-DA37-4953-84C6-BACDB2BED661",
     "src/mcp/session_registry.cpp",
     "src/mcp/session_registry.cpp",
     "The definitions of session_registry.",
     "An identifier is 128 bits of std::random_device as hexadecimal, where "
     "ORE Studio's comes from its session store."),
    ("mcp_endpoint", "64DEF6FB-F5D1-420F-BBAA-4630022E5787",
     "include/compass.serve/mcp/endpoint.hpp",
     "include/ores.http.api/mcp/endpoint.hpp",
     "endpoint and register_routes: MCP's Streamable HTTP transport at /mcp.",
     "No logger and no export macro. register_routes takes the router and "
     "no OpenAPI registry, which compass does not serve."),
    ("mcp_endpoint_impl", "E82360B3-6362-4927-BE76-78C7158A61F7",
     "src/mcp/endpoint.cpp",
     "src/mcp/endpoint.cpp",
     "The transport: admission of the origin and the protocol revision, "
     "sessions, the JSON-RPC envelopes and the five methods.",
     "Admission to /mcp is the server's: a request with no view the service "
     "serves is refused before the endpoint, where ORE Studio's endpoint "
     "refuses a token that names no agent with 401 and WWW-Authenticate. "
     "A session's owner is the view, the subject and the actor the gateway's "
     "headers name, where ORE Studio's is the token's subject and act. A tool "
     "call takes the actor mcp: and the client's name when the headers name "
     "none. tools/list states the three hints and the title; tools/call "
     "answers structuredContent beside the text. The transport's own "
     "refusals answer the service's error body. The routes declare the area "
     "documents and the caller position view."),
    ("mcp_route_tools", "EE3F9E7C-2602-4B94-A30F-D3AD11488F29",
     "include/compass.serve/mcp/route_tools.hpp",
     "src/app/catalogue_tools.cpp",
     "route_tools: one direct tool per route of a router.",
     "compass's own provider behind ORE Studio's seam, where ORE Studio's "
     "serves five catalogue tools."),
    ("mcp_route_tools_impl", "37428540-0D2A-4FCC-9776-FAEDB3300666",
     "src/mcp/route_tools.cpp",
     "src/app/catalogue_tools.cpp",
     "The definitions of route_tools: a route's catalogue place as a tool, "
     "and a call to its handler with its refusals as error results.",
     "compass's own, as the header."),
]

PARAMETERS = [
    ("compass::db::codec", "<%wire_namespace%>"),
    ("compass.db/codec/", "<%wire_root%>/"),
    ("compass::serve", "<%component_namespace%>"),
    ("compass.serve/", "<%component_root%>/"),
    ("COMPASS_SERVE_", "<%guard_prefix%>"),
]

# The licence and the generated-file banner, which cpp_license writes.
HEADER_LINES = 24


def fill(text):
    return textwrap.fill(text, 76, break_long_words=False,
                         break_on_hyphens=False)


def template_of(text):
    body = "".join(text.splitlines(keepends=True)[HEADER_LINES:])
    if "<%" in body or "%>" in body:
        raise SystemExit("a file already holds a delimiter <% or %>")
    for old, new in PARAMETERS:
        body = body.replace(old, new)
    return body


def page(name, ident, rendered, ore, holds, differs, text):
    stem = f"masd.cpp.http-service.{name}"
    ext = "cpp" if rendered.endswith(".cpp") else "hpp"
    tangle = f"masd_cpp_http_service_{name}.{ext}.mustache"
    output = ("projects/{component_dir}/" +
              rendered.replace("compass.serve/", "{component_dir}/"))
    origin = (f"{DESIGN} Its counterpart is ORE Studio's ={ORE_MCP}{ore}=.")
    return f""":PROPERTIES:
:ID: {ident}
:END:
#+title: {stem}
#+description: {holds.replace('=', '')} Output {output}.
#+type: archetype
#+output: {output}
#+facet: masd.cpp.http-service
#+level: cross
#+filetags: :codegen:templates:literate:archetype:masd:mcp:
#+created: 2026-11-28
#+updated: 2026-11-28

This page is an archetype of the [[id:{FACET_ID}][masd.cpp.http-service]] facet:
one file of compass's MCP transport, rendered into the component that switches
the facet on.

* Origin

{fill(origin)}

{fill(differs)}

* Context

The context is the library's values and =masd_component=:
=component_namespace=, =component_root=, the directory the component's
headers are included from, =guard_prefix=, and =wire_namespace= and
=wire_root=, the JSON codec runtime's namespace and include directory. The
template switches the delimiters to =<% %>=, because the C++ it holds has
braces of its own.

* Template

The template source. compass's =tangle= codec writes it to
={tangle}= beside this page.

#+begin_src mustache :tangle {tangle}
{{{{! GENERATED FILE — tangled from share/masd/templates/{stem}.org. Edit the org source. }}}}
{{{{=<% %>=}}}}
<%& cpp_license%>
<%#masd_component%>
{text}<%/masd_component%>
#+end_src

* See also

- Parent facet: [[id:{FACET_ID}][masd.cpp.http-service]]
"""


def main():
    root = pathlib.Path(sys.argv[1])
    out = root / "share/masd/templates"
    for name, ident, rendered, ore, holds, differs in FILES:
        text = (root / "projects/compass.serve" / rendered).read_text()
        (out / f"masd.cpp.http-service.{name}.org").write_text(
            page(name, ident, rendered, ore, holds, differs,
                 template_of(text)))


main()
