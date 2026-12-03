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
set(name "compass.http")
set(lib_target_name ${name}.lib)

# Swagger UI ships inside the library: each vendored file the page loads is
# compiled in as an array, so /swagger reads nothing from the network or disk.
# Its licence and notices ride with it, as Apache-2.0 asks of a copy in object
# form.
set(swagger_ui_dir ${CMAKE_SOURCE_DIR}/projects/compass.http/vendor/swagger_ui)
set(embedded_dir ${CMAKE_CURRENT_BINARY_DIR}/embedded)
set(embedded_files)
foreach(file swagger-ui-bundle.js swagger-ui.css swagger-ui-bundle.js.LICENSE.txt LICENSE NOTICE)
    add_custom_command(
        OUTPUT ${embedded_dir}/${file}.inc
        COMMAND "${CMAKE_COMMAND}"
            -DINPUT_FILE=${swagger_ui_dir}/${file}
            -DOUTPUT_FILE=${embedded_dir}/${file}.inc
            -P ${CMAKE_SOURCE_DIR}/cmake/embed_bytes.cmake
        DEPENDS ${swagger_ui_dir}/${file} ${CMAKE_SOURCE_DIR}/cmake/embed_bytes.cmake
        COMMENT "Embedding Swagger UI's ${file}"
        VERBATIM)
    list(APPEND embedded_files ${embedded_dir}/${file}.inc)
endforeach()

add_library(${lib_target_name}
    ${embedded_files}
    agent/llama.cpp
    agent/turn_writer.cpp
    app/http_server.cpp
    app/service.cpp
    domain/catalogue_rules.cpp
    domain/http_request.cpp
    domain/http_response.cpp
    domain/route.cpp
    mcp/endpoint.cpp
    mcp/route_tools.cpp
    mcp/session_registry.cpp
    messages/agent_protocol.cpp
    messages/agent_sessions_protocol.cpp
    messages/campaign_writes_protocol.cpp
    messages/document_queries_protocol.cpp
    messages/errors_protocol.cpp
    messages/testing_queries_protocol.cpp
    net/answer.cpp
    net/binding.cpp
    net/router.cpp
    openapi/document.cpp
    openapi/swagger.cpp
    ops/agent.cpp
    ops/views.cpp
    query/convert.cpp
    query/reads.cpp
    query/sessions.cpp
    query/writes.cpp
    routes/agent_routes.cpp
    routes/agent_sessions_routes.cpp
    routes/campaign_writes_routes.cpp
    routes/document_queries_routes.cpp
    routes/testing_queries_routes.cpp
    web/bundle.cpp)

set_target_properties(${lib_target_name} PROPERTIES OUTPUT_NAME ${name})

target_include_directories(${lib_target_name} PUBLIC
    ${CMAKE_SOURCE_DIR}/projects/compass.http/include)
target_include_directories(${lib_target_name} PRIVATE ${embedded_dir})

target_link_libraries(${lib_target_name}
    PUBLIC
        compass.db.lib
        compass.ingest.lib
        Boost::beast)
