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
#ifndef COMPASS_DOCS_OPS_LIBRARY_PAGES_HPP
#define COMPASS_DOCS_OPS_LIBRARY_PAGES_HPP

#include <string>
#include <string_view>
#include <vector>

/**
 * The org pages of the libraries a project layers under its own from
 * outside its checkout, such as the MASD library installed with compass,
 * read from disk as text. A codec cannot record them as inputs, so their
 * digest keys its configuration.
 */
namespace compass::docs::ops {

/**
 * @brief One ID a library page carries, and the #+type: of that page;
 * empty when it states none.
 */
struct library_id {
    std::string id;
    std::string type;
};

/**
 * @brief Every ID property of the org page @p text, the file's own and
 * each heading's, in the order written: the :ID: lines of its property
 * drawers.
 */
[[nodiscard]] std::vector<library_id> ids_of_page(std::string_view text);

/**
 * @brief The IDs of every org page below the directories of the library
 * option @p option that are outside the checkout, in path order; none
 * when the option is empty. A directory inside the checkout gives
 * nothing, since its pages are the checkout's own.
 * @throws std::runtime_error as platform::filesystem::layered_directories
 * does for a malformed option.
 */
[[nodiscard]] std::vector<library_id> outside_library_ids(
    std::string_view option);

/**
 * @brief The path and content ID of every file below the directories of
 * @p option that are outside the checkout, in path order; empty when the
 * option is empty or malformed. Never throws.
 */
[[nodiscard]] std::string outside_library_digest(std::string_view option);

}

#endif
