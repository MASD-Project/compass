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
#include "compass.platform/filesystem/library.hpp"

#include <stdexcept>
#include <string>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace {

using compass::platform::filesystem::layered_directories;
using compass::platform::filesystem::outside_the_checkout;

}

TEST_CASE("a library option layers @compass under the project's directories",
    "[platform][filesystem][library]") {
    CHECK(layered_directories("@compass, projects/ores.codegen/library/",
              "/opt/compass/bin/compass") ==
        std::vector<std::string>{"/opt/compass/share/compass/masd",
            "projects/ores.codegen/library"});
    CHECK(layered_directories("share/masd", "/opt/compass/bin/compass") ==
        std::vector<std::string>{"share/masd"});
}

TEST_CASE("a library option refuses an empty entry", "[platform][filesystem]") {
    CHECK_THROWS_WITH(layered_directories("@compass,,lib", "/opt/bin/compass"),
        "the option library names an empty directory");
    CHECK_THROWS_WITH(layered_directories(" ", "/opt/bin/compass"),
        "set the option library");
}

TEST_CASE("a directory is outside the checkout when it is absolute",
    "[platform][filesystem]") {
    CHECK(outside_the_checkout(
        std::filesystem::temp_directory_path().generic_string()));
    CHECK_FALSE(outside_the_checkout("projects/ores.codegen/library"));
}
