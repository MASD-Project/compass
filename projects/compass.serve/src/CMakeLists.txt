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
set(name "compass.serve")
set(lib_target_name ${name}.lib)

add_library(${lib_target_name}
    app/http_server.cpp
    app/service.cpp
    domain/catalogue_rules.cpp
    domain/http_request.cpp
    domain/http_response.cpp
    domain/route.cpp
    mcp/endpoint.cpp
    mcp/route_tools.cpp
    mcp/session_registry.cpp
    messages/campaign_writes_protocol.cpp
    messages/document_queries_protocol.cpp
    messages/errors_protocol.cpp
    messages/testing_queries_protocol.cpp
    net/answer.cpp
    net/binding.cpp
    net/router.cpp
    openapi/endpoint_registry.cpp
    ops/views.cpp
    query/convert.cpp
    query/reads.cpp
    routes/campaign_writes_routes.cpp
    routes/document_queries_routes.cpp
    routes/testing_queries_routes.cpp)

set_target_properties(${lib_target_name} PROPERTIES OUTPUT_NAME ${name})

target_include_directories(${lib_target_name} PUBLIC
    ${CMAKE_SOURCE_DIR}/projects/compass.serve/include)

target_link_libraries(${lib_target_name}
    PUBLIC
        compass.db.lib
        compass.html.lib
        compass.ingest.lib
        Boost::beast)
