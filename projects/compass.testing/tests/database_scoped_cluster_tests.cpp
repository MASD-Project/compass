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
#include "compass.testing/database/scoped_cluster.hpp"

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "compass.platform/process/environment.hpp"
#include "compass.testing/filesystem/scoped_directory.hpp"

#ifndef _WIN32

namespace {

namespace fs = std::filesystem;
using compass::testing::database::scoped_cluster;

/// Sets TMPDIR for as long as it lives, then puts the old value back.
class temporary_tmpdir final {
public:
    explicit temporary_tmpdir(const fs::path& dir)
        : old_(compass::platform::process::environment_variable("TMPDIR")) {
        setenv("TMPDIR", dir.c_str(), 1);
    }
    ~temporary_tmpdir() {
        if (old_)
            setenv("TMPDIR", old_->c_str(), 1);
        else
            unsetenv("TMPDIR");
    }
    temporary_tmpdir(const temporary_tmpdir&) = delete;
    temporary_tmpdir& operator=(const temporary_tmpdir&) = delete;

private:
    std::optional<std::string> old_;
};

bool others_may_enter(const fs::path& p) {
    const auto perms = fs::status(p).permissions();
    return (perms & (fs::perms::group_all | fs::perms::others_all)) != fs::perms::none;
}

}

TEST_CASE("a cluster under a long TMPDIR puts its socket under /tmp, where "
          "only this user reaches it", "[testing][database]") {
    const auto programs = compass::testing::database::server_programs();
    if (!programs)
        SKIP("no PostgreSQL server programs");
    const compass::testing::filesystem::scoped_directory parent("compass.testing.long");
    const auto long_dir = parent.path() / std::string(120, 'd');
    fs::create_directories(long_dir);
    // Run as root, the server runs as postgres, which must pass through.
    for (const auto& dir : {parent.path(), long_dir})
        fs::permissions(dir, fs::perms::owner_all | fs::perms::group_read |
                                 fs::perms::group_exec | fs::perms::others_read |
                                 fs::perms::others_exec);

    std::optional<scoped_cluster> cluster;
    {
        const temporary_tmpdir moved(long_dir);
        cluster.emplace("compass.testing.cluster", *programs);
    }
    const auto& socket = cluster->socket_directory();
    CHECK(socket.parent_path() == "/tmp");
    CHECK_FALSE(others_may_enter(socket));
    const auto file = socket / ".s.PGSQL.54329";
    REQUIRE(fs::exists(file));
    CHECK_FALSE(others_may_enter(file));
    CHECK_FALSE(cluster->create_database().empty());
}

TEST_CASE("a cluster's own socket directory admits only this user",
          "[testing][database]") {
    const auto programs = compass::testing::database::server_programs();
    if (!programs)
        SKIP("no PostgreSQL server programs");
    const scoped_cluster cluster("compass.testing.cluster", *programs);
    CHECK_FALSE(others_may_enter(cluster.socket_directory()));
    CHECK_FALSE(others_may_enter(cluster.socket_directory() / ".s.PGSQL.54329"));
}

#endif
