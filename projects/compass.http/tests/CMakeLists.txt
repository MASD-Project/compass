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
set(tests_target_name ${name}.tests)

add_executable(${tests_target_name}
    agent_llama_tests.cpp
    app_http_server_tests.cpp
    app_service_tests.cpp
    mcp_conformance_tests.cpp
    mcp_endpoint_tests.cpp
    messages_agent_protocol_tests.cpp
    messages_agent_sessions_protocol_tests.cpp
    messages_campaign_writes_protocol_tests.cpp
    messages_codec_tests.cpp
    messages_document_queries_protocol_tests.cpp
    messages_errors_protocol_tests.cpp
    messages_testing_queries_protocol_tests.cpp
    openapi_document_tests.cpp
    ops_agent_tests.cpp
    query_reads_tests.cpp
    query_sessions_tests.cpp
    query_writes_tests.cpp
    turn_writer_tests.cpp
    web_bundle_tests.cpp)

target_link_libraries(${tests_target_name}
    PRIVATE
        ${lib_target_name}
        compass.ingest.lib
        compass.platform.lib
        compass.store.lib
        compass.testing.lib
        Catch2::Catch2WithMain)

# The OpenAPI 3.0 schema the document is validated against, vendored so the
# test reads no network, and the Swagger UI files the served ones must equal.
target_compile_definitions(${tests_target_name} PRIVATE
    COMPASS_HTTP_OPENAPI_SCHEMA="${CMAKE_SOURCE_DIR}/projects/compass.http/vendor/openapi_schema/schema-3.0-2021-09-28.json"
    COMPASS_HTTP_SWAGGER_UI="${CMAKE_SOURCE_DIR}/projects/compass.http/vendor/swagger_ui")

compass_add_catch2_tests(${name} ${tests_target_name})
