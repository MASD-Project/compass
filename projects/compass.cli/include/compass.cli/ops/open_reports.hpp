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
#ifndef COMPASS_CLI_OPS_OPEN_REPORTS_HPP
#define COMPASS_CLI_OPS_OPEN_REPORTS_HPP

#include <chrono>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "compass.cli/types/open_reports.hpp"
#include "compass.codec/types/corpus.hpp"

/**
 * Open reports: the pages of a kind a project tracks until their owner
 * answers, such as a blame report, picked from the parsed documents by
 * their #+type: and read from their * Status table.
 */
namespace compass::cli::ops {

/**
 * @brief The names a cell of a * Status table states, separated by
 * commas, blanks and the word "and", each without the `, = or ~ that mark
 * it as code: "`solid_dirac` and =eager_maxwell=" names solid_dirac and
 * eager_maxwell. An org link [[target][name]] names its description, or
 * its target when it has none, whole.
 */
[[nodiscard]] std::vector<std::string> names_in(std::string_view cell);

/**
 * @brief True when @p name can be an environment's: it holds no blank and
 * none of the marks of org markup or links.
 */
[[nodiscard]] bool is_plain_name(std::string_view name) noexcept;

/**
 * @brief The keywords of the #+todo: value @p todo that are not done:
 * those before its |, or every one but the last when it has no |, as org
 * reads it.
 */
[[nodiscard]] std::vector<std::string> open_keywords(std::string_view todo);

/**
 * @brief The open reports among the documents of @p corpus, as @p kinds
 * describe them, seen from the environment @p environment, with each
 * report's age as of @p today.
 *
 * A document is a report of a kind when its #+type: is the kind's type
 * and it is not evidence. It is open when the State row of its * Status
 * table holds one of the kind's open states. Its owners are the names in
 * the row of the kind's owner field, and it is owned when one of them is
 * @p environment, whole, or is @p environment less @p owner_prefix: with
 * the prefix ores_dev_, the owner eager_maxwell is the environment
 * ores_dev_eager_maxwell, and maxwell is neither. Without the kind's open
 * states, the open states are those of every #+todo: line of the page,
 * as org merges them. A report with no * Status table, no State row, or
 * no open states to judge by is a problem, not a report; an owner that
 * is_plain_name refuses is a problem beside its report.
 */
[[nodiscard]] types::open_reports select_open_reports(
    std::span<const types::report_kind> kinds,
    const codec::types::corpus& corpus, std::string_view environment,
    std::string_view owner_prefix, std::chrono::year_month_day today);

}

#endif
