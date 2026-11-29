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
#ifndef COMPASS_CLI_TYPES_OPEN_REPORTS_HPP
#define COMPASS_CLI_TYPES_OPEN_REPORTS_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace compass::cli::types {

/**
 * @brief A kind of report a project keeps open until the environment that
 * owns it answers, as a row of the * Open reports table of .compass.org
 * states it: the #+type: of its pages, the field of their * Status table
 * that names the environments owning one, the states that count as open,
 * and whether check and the git hooks surface the open ones. An empty
 * open takes each page's own #+todo: keywords before its |. line is the
 * row of .compass.org.
 */
struct report_kind {
    std::string type;
    std::string owner_field;
    std::vector<std::string> open;
    bool surface = true;
    std::uint32_t line = 0;
};

/**
 * @brief One open report: its page, the #+type: and #+title: of the page,
 * the State of its * Status table, the environments its owner field
 * names, its age in days from #+created: when the page states one, and
 * whether one of the owners is the current environment. surface is the
 * kind's.
 */
struct open_report {
    std::string path;
    std::string type;
    std::string title;
    std::string state;
    std::vector<std::string> owners;
    std::optional<int> age;
    bool owned = false;
    bool surface = true;
};

/**
 * @brief The open reports of a checkout as one environment sees them: its
 * name, the reports it owns first and then the rest, each group oldest
 * first, and the pages of a kind that could not be read, as
 * "<path>: <why>". configured is false when the project states no kind,
 * so there was nothing to look for.
 */
struct open_reports {
    std::string environment;
    std::vector<open_report> reports;
    std::vector<std::string> problems;
    bool configured = false;
};

}

#endif
