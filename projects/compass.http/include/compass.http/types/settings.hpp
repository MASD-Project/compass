/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */
#ifndef COMPASS_HTTP_TYPES_SETTINGS_HPP
#define COMPASS_HTTP_TYPES_SETTINGS_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace compass::http::types {

/**
 * @brief A view as the project's configuration declares it: its name and
 * which documents it holds, all or conditions on their metadata.
 */
struct view_definition {
    std::string name;
    std::string documents;
};

/**
 * @brief Where the compass agent's model is served: llama-server's host and
 * port, and the model file it is started with, which the agent puts in the
 * command that starts the server. The agent names the model a running
 * server says it has loaded, and this file only when the server does not
 * say.
 */
struct agent_settings {
    std::string host = "127.0.0.1";
    std::uint16_t port = 8081;
    std::string model = "~/.local/share/compass/models/Qwen2.5-7B-Instruct-Q4_K_M.gguf";
    /**
     * The model's context window in tokens, as llama-server is started with
     * it. The history budget keeps the prompt well inside it.
     */
    std::uint32_t context_tokens = 65536;
};

/**
 * @brief How compass serve answers: the views it serves, the kinds a
 * campaign note may have, the secret a gateway must send when one is set,
 * and the caller a request without the gateway's headers takes when serving
 * locally, and where the agent's model is served.
 */
struct settings {
    std::vector<view_definition> views;
    std::vector<std::string> note_kinds;
    std::string gateway_secret;
    std::optional<std::string> local_view;
    std::string local_subject;
    std::string version;
    agent_settings agent;
};

}

#endif
