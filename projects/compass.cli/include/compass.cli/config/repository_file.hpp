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
#ifndef COMPASS_CLI_CONFIG_REPOSITORY_FILE_HPP
#define COMPASS_CLI_CONFIG_REPOSITORY_FILE_HPP

#include <expected>
#include <optional>
#include <filesystem>
#include <string>
#include <string_view>
#include "compass.cli/types/configuration.hpp"
#include "compass.store/io/git_objects.hpp"
#include "compass.store/types/git_object.hpp"

namespace compass::cli::config {

/**
 * @brief The name of the configuration file at the root of a checkout.
 * It configures the run and is not part of the corpus.
 */
inline constexpr std::string_view repository_file_name = ".compass.org";

/**
 * @brief The layer the org document @p text sets, or the first error in
 * it as "<label>:<line>: <what>; fix: <how>".
 *
 * #+output: sets the output root and #+meta: the contract directory. The
 * first table under the level-1 heading "* Codecs" has one codec per row:
 * name, enabled as yes or no, and options as space-separated key=value
 * pairs. A first row whose first cell is "name" is a header; separator
 * lines are skipped. A row with other than three cells, an enabled value
 * other than yes or no, a pair with no key or no "=", the key enabled
 * among the options, a codec named twice and a document with no such
 * table are errors. Codec and option names are not checked here.
 *
 * The first table under the level-1 heading "* Exceptions", when there
 * is one, has one exception per row: path, line, rule, expires, approver
 * and reason, as codec::ops::add_exception_row reads them, with the = or
 * ~ that marks a path or rule verbatim dropped. A first row whose first
 * cell is "path" is a header. A row that does not hold is not an error
 * but a malformed exception on its line of .compass.org, which check
 * reports, whatever @p label says.
 *
 * The first table under the level-1 heading "* Open reports", when there
 * is one, has one kind of report per row: type, the #+type: of its pages;
 * owner, the field of their * Status table that names the environments
 * owning one; open, the states that count as open, separated by spaces,
 * or nothing for each page's #+todo: keywords before its |; and surface,
 * yes, no, or nothing for yes, whether check and the git hooks show the
 * open ones. A first row whose first cell is "type" is a header. A row
 * with other than four cells, no type or owner, a type named twice or
 * another surface is an error.
 *
 * #+owner_prefix: is the prefix an environment's name carries that the
 * owner fields of the reports leave out: with ores_dev_, an owner
 * eager_maxwell is the environment ores_dev_eager_maxwell. Only the open
 * reports read it; it renames no environment.
 */
[[nodiscard]] std::expected<types::layer, std::string> parse_repository_file(
    std::string_view text, std::string_view label);

/**
 * @brief The layer the configuration file of @p checkout sets: an empty
 * layer when the file does not exist, else as parse_repository_file
 * reads it.
 */
[[nodiscard]] std::expected<types::layer, std::string> read_repository_file(
    const std::filesystem::path& checkout);

/**
 * @brief The layer the configuration file of the commit @p commit sets,
 * read from @p objects: nothing when the commit has no such file, else as
 * parse_repository_file reads it, labelled "<abbreviated ID>:.compass.org"
 * as git names a file of a commit.
 *
 * @throws as store::io::read_commit_file does.
 */
[[nodiscard]] std::expected<std::optional<types::layer>, std::string>
read_repository_file(
    const store::io::git_objects& objects,
    const store::types::object_id& commit);

}

#endif
