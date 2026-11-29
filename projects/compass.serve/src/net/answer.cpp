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
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_http_service_answer_impl.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.serve/net/answer.hpp"

namespace compass::serve::net {

domain::caller caller_of(const domain::http_request& request, domain::caller_need need) {
    domain::caller c;
    c.view = request.get_header("Compass-View");
    if (c.view.empty())
        throw domain::refusal(domain::http_status::unauthorized, "no_view",
                              "The request names no view in Compass-View.");
    c.subject = request.get_header("Compass-Subject");
    if (need == domain::caller_need::subject &&
        c.subject.find_first_not_of(" \t\r\n") == std::string::npos)
        throw domain::refusal(domain::http_status::unauthorized, "no_subject",
                              "The request names no subject in Compass-Subject.");
    if (auto actor = request.get_header("Compass-Actor"); !actor.empty())
        c.actor = std::move(actor);
    return c;
}

}
