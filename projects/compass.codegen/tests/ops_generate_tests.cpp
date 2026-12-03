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
#include "compass.codegen/ops/generate.hpp"

#include <string>
#include <catch2/catch_test_macros.hpp>

namespace {

using compass::codegen::ops::model_failure;

}

/*
 * A model that does not load is reported with its path first, so the reader
 * knows the file to edit rather than the template or the output it broke.
 */
TEST_CASE("a model failure names the model's path and then why",
    "[codegen][generate]") {
    CHECK(model_failure("projects/ores.demo/modeling/ores.demo.widget.org",
        "states :name_singular_short:, which a junction reads") ==
        "projects/ores.demo/modeling/ores.demo.widget.org: states "
        ":name_singular_short:, which a junction reads");
}
