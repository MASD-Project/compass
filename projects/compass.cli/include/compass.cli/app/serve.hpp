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
#ifndef COMPASS_CLI_APP_SERVE_HPP
#define COMPASS_CLI_APP_SERVE_HPP

#include <filesystem>
#include <ostream>
#include "compass.cli/config/local_settings.hpp"
#include "compass.cli/types/options.hpp"
#include "compass.serve/app/service.hpp"

namespace compass::cli::app {

/**
 * @brief The sync compass serve offers on demand: the one compass sync runs
 * in the worktree @p checkout, of the environment its local settings @p s
 * name, into the database they name, with @p threads threads. Each run
 * connects anew, as compass sync does.
 */
[[nodiscard]] serve::app::environment_sync environment_sync_of(
    const std::filesystem::path& checkout, const config::local_settings& s,
    unsigned threads);

/**
 * @brief compass serve: answers the service's read routes over HTTP from
 * the database the local settings name, until SIGINT or SIGTERM, then
 * stops accepting, lets the requests in flight finish and returns.
 */
int run_serve(const types::invocation& i, std::ostream& out,
    std::ostream& err);

}

#endif
