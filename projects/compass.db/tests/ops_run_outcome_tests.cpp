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
#include "compass.db/ops/run_outcome.hpp"

#include <optional>
#include <vector>
#include <catch2/catch_test_macros.hpp>

using namespace compass::db;
using types::step_outcome;

TEST_CASE("a run's outcome is failed, then blocked, then passed",
    "[ops][campaign]") {
    using O = std::optional<step_outcome>;
    const auto derive = [](std::vector<O> steps) {
        return ops::derive_run_outcome(steps);
    };
    CHECK(derive({step_outcome::pass, step_outcome::skipped}) ==
        types::run_outcome::passed);
    CHECK(derive({}) == types::run_outcome::passed);
    CHECK(derive({step_outcome::blocked, step_outcome::fail}) ==
        types::run_outcome::failed);
    CHECK(derive({step_outcome::blocked, std::nullopt}) ==
        types::run_outcome::blocked);
    CHECK(derive({step_outcome::fail, std::nullopt}) ==
        types::run_outcome::failed);
    const auto open = derive({step_outcome::pass, std::nullopt,
        step_outcome::skipped, std::nullopt});
    REQUIRE_FALSE(open);
    CHECK(open.error() == std::vector<std::int32_t>{1, 3});
}
