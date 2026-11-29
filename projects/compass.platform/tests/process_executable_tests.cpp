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
#include "compass.platform/process/executable.hpp"

#include <filesystem>
#include <fstream>
#include <catch2/catch_test_macros.hpp>
#include "compass.platform/process/run_program.hpp"
#include "compass.testing/filesystem/scoped_directory.hpp"

TEST_CASE("executable_path names this test binary by its real path",
    "[process]") {
    const auto path = compass::platform::process::executable_path();
    CHECK(path.is_absolute());
    CHECK(path.filename().string().starts_with("compass.platform.tests"));
    CHECK(std::filesystem::is_regular_file(path));
    CHECK_FALSE(std::filesystem::is_symlink(path));
}

TEST_CASE("find_program searches PATH and accepts a path with a separator",
    "[process]") {
    using compass::platform::process::find_program;
    const auto self = compass::platform::process::executable_path();
    CHECK(find_program("sh").has_value());
    CHECK(find_program(self.generic_string()) == self);
    CHECK_FALSE(find_program("compass-no-such-program").has_value());
}

TEST_CASE("find_program finds the command a shell starts, not the script npm "
    "leaves beside it on Windows", "[process]") {
    using compass::platform::process::find_program;
    const compass::testing::filesystem::scoped_directory dir(
        "compass.platform.find_program");
    const auto bare = dir.path() / "tool";
    std::ofstream(bare, std::ios::binary) << "#!/bin/sh\necho found\n";
#if defined(_WIN32)
    const auto expected = dir.path() / "tool.cmd";
    std::ofstream(expected, std::ios::binary) << "@echo found\r\n";
#else
    const auto expected = bare;
    std::filesystem::permissions(bare, std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::add);
#endif
    const auto found = find_program(bare.string());
    REQUIRE(found);
    CHECK(std::filesystem::equivalent(*found, expected));

    compass::platform::process::program_call call;
    call.arguments = {found->string()};
    const auto ran = compass::platform::process::run_program(call);
    CHECK(ran.exit_code == 0);
    CHECK(ran.output.starts_with("found"));
}
