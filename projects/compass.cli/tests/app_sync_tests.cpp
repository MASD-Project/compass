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
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.cli/app/application.hpp"
#include "compass.cli/app/serve.hpp"
#include "compass.cli/config/local_settings.hpp"
#include "compass.db/io/connection.hpp"
#include "compass.db/ops/migrations.hpp"
#include "compass.platform/process/environment.hpp"
#include "compass.platform/process/executable.hpp"
#include "compass.serve/ops/views.hpp"
#include "compass.testing/database/scoped_cluster.hpp"
#include "scoped_git_repo.hpp"

namespace {

using namespace compass::cli;
using tests::scoped_git_repo;
using Catch::Matchers::ContainsSubstring;

struct outcome {
    int status = -1;
    std::string out;
    std::string err;
};

outcome run(std::vector<std::string> args, std::string_view input = {}) {
    const std::vector<std::string_view> views(args.begin(), args.end());
    std::istringstream in{std::string(input)};
    std::ostringstream out;
    std::ostringstream err;
    const auto status = app::run(views, "/", in, out, err);
    return {status, out.str(), err.str()};
}

std::string fresh_database() {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster(
        "compass.cli.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    return cluster->create_database();
}

/**
 * @brief A repository whose compass database is a fresh one of the suite's
 * cluster, initialised by compass db init.
 */
struct synced_repo {
    scoped_git_repo repo;
    std::string database = fresh_database();

    synced_repo() {
        const auto r = run({"db", "init", "-C", checkout(), "--database",
            database});
        REQUIRE(r.status == 0);
    }

    [[nodiscard]] std::string checkout() const {
        return repo.checkout().generic_string();
    }

    outcome command(std::vector<std::string> args) const {
        args.insert(args.begin() + 1, {"-C", checkout(), "-j", "2"});
        return run(std::move(args));
    }

    [[nodiscard]] std::string query(const std::string& sql) const {
        compass::db::io::connection c(database);
        return std::string(c.exec(sql).value(0, 0));
    }

    [[nodiscard]] std::string placed(const std::string& environment) const {
        return query("SELECT count(*) FROM corpus.placement p JOIN "
            "corpus.environment e ON e.id = p.environment WHERE e.name = '" +
            environment + "'");
    }
};

std::string payload(const std::string& file) {
    return "{\"session_id\": \"s\", \"transcript_path\": \"/t.jsonl\", "
           "\"cwd\": \"/\", \"permission_mode\": \"default\", "
           "\"hook_event_name\": \"PostToolUse\", \"tool_name\": \"Edit\", "
           "\"tool_input\": {\"file_path\": \"" + file + "\", "
           "\"old_string\": \"a\", \"new_string\": \"b\"}, "
           "\"tool_response\": {\"filePath\": \"" + file + "\", \"type\": "
           "\"update\"}, \"tool_use_id\": \"toolu_1\"}";
}

}

TEST_CASE("with no database configured, sync says how to configure one and "
    "check says nothing of it", "[app][sync]") {
    const scoped_git_repo repo;
    const auto sync = run({"sync", "-C", repo.checkout().generic_string()});
    CHECK(sync.status == app::exit_failure);
    CHECK_THAT(sync.err, ContainsSubstring("compass db init --database"));
    const auto check = run({"check", "-C", repo.checkout().generic_string(),
        "--no-blame"});
    CHECK_THAT(check.err, !ContainsSubstring("database"));
}

TEST_CASE("db init records the connection in the repository's local "
    "settings", "[app][sync]") {
    const synced_repo s;
    const auto file = config::repository_settings_path(s.repo.checkout());
    CHECK(file == s.repo.checkout() / ".git" / "compass" / "local.org");
    const auto settings = config::read_local_settings(s.repo.checkout());
    REQUIRE(settings);
    CHECK(settings->database == s.database);
    const auto status = s.command({"db", "status"});
    CHECK(status.status == 0);
    const auto version = std::to_string(compass::db::ops::known_version());
    CHECK_THAT(status.out, ContainsSubstring(
        "schema: version " + version + " of " + version));
    CHECK_THAT(status.out, ContainsSubstring("text search: english"));
}

TEST_CASE("sync places every document of the worktree", "[app][sync]") {
    const synced_repo s;
    const auto r = s.command({"sync"});
    CHECK(r.status == 0);
    CHECK_THAT(r.out, ContainsSubstring("synced checkout: 4 documents"));
    CHECK(s.placed("checkout") == "4");
    CHECK(s.query("SELECT count(*) FROM corpus.document") == "4");

    const auto again = s.command({"sync"});
    CHECK_THAT(again.out, ContainsSubstring("0 new to the corpus"));
    CHECK_THAT(again.out, ContainsSubstring("0 added, 0 changed, 0 removed"));
}

TEST_CASE("sync names the environment by the local settings or the option",
    "[app][sync]") {
    const synced_repo s;
    config::write_local_setting(
        config::worktree_settings_path(s.repo.checkout()), "environment",
        "bright_faraday");
    s.command({"sync"});
    CHECK(s.placed("bright_faraday") == "4");
    s.command({"sync", "--environment", "other"});
    CHECK(s.placed("other") == "4");
    CHECK(s.query("SELECT count(*) FROM corpus.document") == "4");
}

TEST_CASE("sync --commit syncs a release from git's objects", "[app][sync]") {
    const synced_repo s;
    s.repo.git("-c user.name=t -c user.email=t@t commit -q -m base");
    s.repo.write("doc/task_c.org", "#+title: Task: c\n#+type: task\n");
    const auto r = s.command({"sync", "--commit", "HEAD", "--environment",
        "v1"});
    CHECK(r.status == 0);
    CHECK(s.placed("v1") == "4");
    CHECK(s.query("SELECT kind FROM corpus.environment WHERE name = 'v1'") ==
        "release");
}

TEST_CASE("check and generate sync the worktree when a database is "
    "configured", "[app][sync]") {
    const synced_repo s;
    s.repo.write("doc/task_c.org", "#+title: Task: c\n#+type: task\n");
    s.repo.git("add doc/task_c.org");
    s.command({"check", "--no-blame"});
    CHECK(s.placed("checkout") == "5");
    std::filesystem::remove(s.repo.checkout() / "doc/task_c.org");
    s.repo.git("add -A");
    s.command({"generate"});
    CHECK(s.placed("checkout") == "4");
}

TEST_CASE("the edit hook syncs the one file it names", "[app][sync]") {
    const synced_repo s;
    s.command({"sync"});
    const auto before = s.query("SELECT count(*) FROM corpus.document");
    s.repo.write("doc/task_b.org",
        "#+title: Task: b\n#+type: task\n* Goal\nEdited.\n");
    run({"hook", "-j", "2"},
        payload((s.repo.checkout() / "doc/task_b.org").generic_string()));
    CHECK(s.placed("checkout") == "4");
    CHECK(s.query("SELECT count(*) FROM corpus.document") ==
        std::to_string(std::stoi(before) + 1));
    CHECK(s.query("SELECT count(*) FROM corpus.section WHERE text = "
        "'Edited.'") == "1");
}

TEST_CASE("compass serve's sync route syncs the checkout's environment as "
    "compass sync does, and no other", "[app][sync][serve]") {
    namespace serve = compass::serve;
    const synced_repo s;
    const auto local = config::read_local_settings(s.repo.checkout());
    REQUIRE(local);
    serve::app::connection_pool pool(s.database);
    serve::types::settings settings;
    settings.views = serve::ops::default_views();
    settings.local_view = "team";
    settings.local_subject = "dev";
    serve::app::service service(settings, pool,
        app::environment_sync_of(s.repo.checkout(), *local, 2));
    serve::net::router router;
    service.add_write_routes(router);
    const auto post = [&](const std::string& target) {
        serve::domain::http_request req;
        req.method = serve::domain::http_method::post;
        req.target = target;
        req.headers["host"] = "localhost";
        REQUIRE_FALSE(service.admit(req));
        const auto route = router.match(req.method, req.target,
            req.path_params);
        REQUIRE(route);
        boost::asio::io_context io;
        auto done = boost::asio::co_spawn(io, route->handler(req),
            boost::asio::use_future);
        io.run();
        return done.get();
    };

    const auto synced = post("/v1/checkout/sync");

    INFO(synced.body);
    CHECK(synced.status == serve::domain::http_status::ok);
    CHECK_THAT(synced.body, ContainsSubstring("\"environment\":\"checkout\"") &&
        ContainsSubstring("\"placed\":4") &&
        ContainsSubstring("\"loaded\":4"));
    CHECK(s.placed("checkout") == "4");
    CHECK(s.query("SELECT string_agg(concat_ws(' ', operation, subject, "
        "environment), ' | ') FROM activity.action") ==
        "sync_environment dev checkout");

    s.repo.write("doc/task_c.org", "#+title: Task: c\n#+type: task\n");
    s.repo.git("add doc/task_c.org");
    CHECK(post("/v1/checkout/sync").status ==
        serve::domain::http_status::ok);
    CHECK(s.placed("checkout") == "5");

    const auto other = post("/v1/other/sync");
    CHECK(other.status == serve::domain::http_status::conflict);
    CHECK_THAT(other.body, ContainsSubstring("syncs only checkout"));
    CHECK(s.query("SELECT count(*) FROM corpus.environment") == "1");
    CHECK(s.query("SELECT count(*) FROM activity.action") == "2");
}

TEST_CASE("db prune drops an environment and collects its documents",
    "[app][sync]") {
    const synced_repo s;
    s.command({"sync"});
    s.repo.write("doc/task_b.org", "#+title: Task: b, other\n#+type: task\n");
    s.command({"sync", "--environment", "other"});
    CHECK(s.query("SELECT count(*) FROM corpus.document") == "5");
    const auto r = s.command({"db", "prune", "--environment", "other"});
    CHECK(r.status == 0);
    CHECK_THAT(r.out, ContainsSubstring("1 documents removed, 4 left"));
    CHECK(s.query("SELECT count(*) FROM corpus.environment") == "1");
}

TEST_CASE("db hooks install writes the git hooks and leaves another's alone",
    "[app][sync]") {
    const scoped_git_repo repo;
    const auto hooks = repo.checkout() / ".git" / "hooks";
    scoped_git_repo::write_file(hooks / "post-merge", "#!/bin/sh\necho mine\n");
    const auto r = run({"db", "hooks", "install", "-C",
        repo.checkout().generic_string()});
    CHECK(r.status == app::exit_findings);
    CHECK_THAT(r.err, ContainsSubstring("post-merge exists and is not "
        "compass's"));
    CHECK(scoped_git_repo::read_file(hooks / "post-merge") ==
        "#!/bin/sh\necho mine\n");
    for (const auto* name : {"post-checkout", "post-rewrite"}) {
        const auto text = scoped_git_repo::read_file(hooks / name);
        CHECK_THAT(text, ContainsSubstring("sync -C \"$PWD\""));
        CHECK_THAT(text, ContainsSubstring("Written by compass db hooks "
            "install"));
    }
    const auto again = run({"db", "hooks", "install", "-C",
        repo.checkout().generic_string()});
    CHECK_THAT(again.out, ContainsSubstring("post-checkout already current"));
}

/// Puts a directory first on PATH for as long as it lives.
class path_first final {
public:
    explicit path_first(const std::filesystem::path& dir)
        : old_(compass::platform::process::environment_variable("PATH")
                   .value_or("")) {
        compass::platform::process::set_environment_variable("PATH",
            dir.generic_string() + ":" + old_);
    }
    ~path_first() {
        compass::platform::process::set_environment_variable("PATH", old_);
    }
    path_first(const path_first&) = delete;
    path_first& operator=(const path_first&) = delete;

private:
    std::string old_;
};

std::string post_checkout_after_install(const scoped_git_repo& repo) {
    const auto r = run({"db", "hooks", "install", "-C",
        repo.checkout().generic_string()});
    REQUIRE(r.status == 0);
    return scoped_git_repo::read_file(
        repo.checkout() / ".git" / "hooks" / "post-checkout");
}

TEST_CASE("db hooks install runs this compass, not another compass-ng on "
    "PATH", "[app][sync]") {
    const scoped_git_repo repo;
    const auto bin = repo.checkout().parent_path() / "bin";
    scoped_git_repo::write_file(bin / "compass-ng", "#!/bin/sh\nexit 0\n");
    std::filesystem::permissions(bin / "compass-ng",
        std::filesystem::perms::owner_all);
    const path_first on_path(bin);
    const auto hook = post_checkout_after_install(repo);
    CHECK_THAT(hook, ContainsSubstring("\"" + compass::platform::process::
        executable_path().generic_string() + "\" sync -C \"$PWD\""));
    CHECK_THAT(hook, !ContainsSubstring("compass-ng"));
    CHECK_THAT(hook, ContainsSubstring(
        ">\"$(git rev-parse --git-dir)/compass-sync.log\" 2>&1 &"));
}

TEST_CASE("db hooks install runs compass-ng when PATH's is this compass",
    "[app][sync]") {
    const scoped_git_repo repo;
    const auto bin = repo.checkout().parent_path() / "bin";
    std::filesystem::create_directories(bin);
    std::filesystem::create_symlink(
        compass::platform::process::executable_path(), bin / "compass-ng");
    const path_first on_path(bin);
    CHECK_THAT(post_checkout_after_install(repo),
        ContainsSubstring("\"compass-ng\" sync -C \"$PWD\""));
}
