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
#ifndef COMPASS_HTTP_QUERY_WRITES_HPP
#define COMPASS_HTTP_QUERY_WRITES_HPP

#include <stdexcept>
#include <string>
#include <vector>
#include "compass.db/io/connection.hpp"
#include "compass.db/types/search.hpp"
#include "compass.http/domain/caller.hpp"
#include "compass.http/messages/campaign_writes_protocol.hpp"

/**
 * @file writes.hpp
 * @brief The test campaign writes, and the record of a sync. Each runs in
 * one transaction, is made by a caller with a subject, and records one
 * activity.action row naming the caller's subject and actor and what it
 * touched. A write sees only the rows
 * of its request's environment inside the caller's view: any other row is
 * not found, as a row that does not exist is.
 */
namespace compass::http::query {

/**
 * @brief A campaign write the service refuses, and why: the request is
 * not valid in itself, names a row that does not exist, or conflicts with
 * the row's state, such as a write to a finished run. Nothing is written.
 */
class rejected_write : public std::runtime_error {
public:
    enum class reason { invalid, not_found, conflict, no_subject };

    rejected_write(reason why, const std::string& what)
        : std::runtime_error(what)
        , why_(why) {}

    [[nodiscard]] reason why() const noexcept {
        return why_;
    }

private:
    reason why_;
};

/*
 * Every write throws rejected_write no_subject when @p who has a blank subject,
 * db::query::unknown_environment when the request's environment does not
 * exist, and db::io::error when a statement fails.
 */

/**
 * @brief Starts a run of the scenario as @p r's environment holds it, by
 * @p who, opening the campaign of its parent story there on the first run.
 * The view must see the scenario and its story, so a run is never started
 * in a campaign the caller could not then write a note to.
 */
[[nodiscard]] messages::start_run_response start_run(db::io::connection& c,
                                                     const db::types::view_filter& v,
                                                     const domain::caller& who,
                                                     const messages::start_run_request& r);

/**
 * @brief Records, or replaces, the result of a step of an unfinished run.
 */
void record_step_result(db::io::connection& c, const db::types::view_filter& v,
                        const domain::caller& who, const messages::step_result_request& r);

/**
 * @brief Clears the result of a step of an unfinished run, recording the
 * write only when there was one to clear.
 */
void clear_step_result(db::io::connection& c, const db::types::view_filter& v,
                       const domain::caller& who,
                       const messages::clear_step_result_request& r);

/**
 * @brief Attaches a screenshot to an unfinished run, at one of its steps
 * or to the run as a whole, or to a note, storing its bytes once by their blob ID.
 * Attaching the same bytes to the same place again changes only the
 * caption, when one is given. The bytes must begin with the signature of
 * the declared media type's format.
 */
[[nodiscard]] messages::attach_response attach_screenshot(db::io::connection& c,
                                                          const db::types::view_filter& v,
                                                          const domain::caller& who,
                                                          const messages::attach_request& r);

/**
 * @brief Adds an open note by @p who to a campaign, of one of @p kinds,
 * the project's note kinds.
 */
[[nodiscard]] messages::add_note_response add_note(db::io::connection& c,
                                                   const db::types::view_filter& v,
                                                   const domain::caller& who,
                                                   const std::vector<std::string>& kinds,
                                                   const messages::add_note_request& r);

/**
 * @brief Marks an open note addressed by @p who.
 */
void address_note(db::io::connection& c, const db::types::view_filter& v,
                  const domain::caller& who, const messages::address_note_request& r);

/**
 * @brief Finishes an unfinished run with the outcome its step results
 * give, as db::ops::derive_run_outcome derives it.
 */
[[nodiscard]] messages::finish_run_response finish_run(db::io::connection& c,
                                                       const db::types::view_filter& v,
                                                       const domain::caller& who,
                                                       const messages::finish_run_request& r);

/**
 * @brief Records that @p who synced the environment @p environment. The
 * sync runs in transactions of its own, so this follows it once it has
 * committed.
 */
void record_sync(db::io::connection& c, const domain::caller& who,
                 const std::string& environment);

}

#endif
