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
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.cli/app/application.hpp"
#include "compass.cli/app/database.hpp"
#include "compass.cli/app/serve.hpp"
#include "compass.cli/config/local_settings.hpp"
#include "compass.db/io/connection.hpp"
#include "compass.db/ops/migrations.hpp"
#include "compass.platform/process/environment.hpp"
#include "compass.platform/process/executable.hpp"
#include "compass.platform/process/run_program.hpp"
#include "compass.http/ops/views.hpp"
#include "compass.testing/database/scoped_cluster.hpp"
#include "scoped_git_repo.hpp"

namespace {

using namespace compass::cli;
using tests::scoped_git_repo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::EndsWith;
using Catch::Matchers::StartsWith;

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

TEST_CASE("the owner prefix of .compass.org renames no environment that "
    "sync, a run, test export or serve names", "[app][sync]") {
    const synced_repo s;
    s.repo.write(".compass.org", "#+owner_prefix: check\n");
    s.repo.git("add .compass.org");

    CHECK(s.command({"sync"}).status == 0);
    s.command({"check", "--no-blame"});
    const auto exported = s.command({"test", "export"});

    CHECK(s.query("SELECT string_agg(name, ' ') FROM corpus.environment") ==
        "checkout");
    CHECK_THAT(exported.out, ContainsSubstring("test campaigns of "
        "checkout:"));
    const auto local = config::read_local_settings(s.repo.checkout());
    REQUIRE(local);
    CHECK(app::environment_sync_of(s.repo.checkout(), *local, 2).environment
        == "checkout");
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

TEST_CASE("sync lays out the link graph, and again only when a document or "
    "a link of it changed", "[app][sync][layout]") {
    const synced_repo s;
    s.repo.write("doc/a.org",
        ":PROPERTIES:\n:ID: A\n:END:\n#+title: A\n\nSee [[id:B][b]].\n");
    s.repo.write("doc/b.org", ":PROPERTIES:\n:ID: B\n:END:\n#+title: B\n");
    const std::string layout = "SELECT xmin::text || ' ' || laid_out_at "
        "FROM corpus.layout";
    const std::string positions = "SELECT string_agg(org_id, ',' ORDER BY "
        "org_id) FROM corpus.position";

    const auto first = s.command({"sync", "--timings"});
    CHECK(first.status == 0);
    CHECK_THAT(first.out, ContainsSubstring(
        "laid out the link graph: 3 documents, 1 links, "));
    CHECK_THAT(first.out, ContainsSubstring("sync step layout: "));
    CHECK(s.query(positions) == "A,A-1,B");
    const auto written = s.query(layout);

    const auto again = s.command({"sync", "--timings"});
    CHECK(again.out.find("laid out the link graph") == std::string::npos);
    CHECK_THAT(again.out, ContainsSubstring("sync step layout: "));
    CHECK(s.query(layout) == written);

    s.repo.write("doc/b.org",
        ":PROPERTIES:\n:ID: B\n:END:\n#+title: B\n\nSee [[id:A][a]].\n");
    run({"hook", "-j", "2"},
        payload((s.repo.checkout() / "doc/b.org").generic_string()));
    CHECK(s.query(layout) != written);
    CHECK(s.query(positions) == "A,A-1,B");

    const std::string layouts = "SELECT count(*) FROM corpus.layout";
    CHECK(s.query("WITH gone AS (DELETE FROM corpus.layout RETURNING 1) "
        "SELECT count(*) FROM gone") == "1");
    run({"hook", "-j", "2"},
        payload((s.repo.checkout() / "doc/b.org").generic_string()));
    CHECK(s.query(layouts) == "0");
    CHECK(s.command({"sync"}).status == 0);
    CHECK(s.query(layouts) == "1");
}

TEST_CASE("compass serve's sync route syncs the checkout's environment as "
    "compass sync does, and no other", "[app][sync][serve]") {
    namespace http = compass::http;
    const synced_repo s;
    const auto local = config::read_local_settings(s.repo.checkout());
    REQUIRE(local);
    http::app::connection_pool pool(s.database);
    http::types::settings settings;
    settings.views = http::ops::default_views();
    settings.local_view = "team";
    settings.local_subject = "dev";
    http::app::service service(settings, pool,
        app::environment_sync_of(s.repo.checkout(), *local, 2));
    http::net::router router;
    service.add_write_routes(router);
    const auto post = [&](const std::string& target) {
        http::domain::http_request req;
        req.method = http::domain::http_method::post;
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
    CHECK(synced.status == http::domain::http_status::ok);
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
        http::domain::http_status::ok);
    CHECK(s.placed("checkout") == "5");

    const auto other = post("/v1/other/sync");
    CHECK(other.status == http::domain::http_status::conflict);
    CHECK_THAT(other.body, ContainsSubstring("syncs only checkout"));
    CHECK(s.query("SELECT count(*) FROM corpus.environment") == "1");
    CHECK(s.query("SELECT count(*) FROM activity.action") == "2");
}

namespace {

std::string sprint_page() {
    return ":PROPERTIES:\n:ID: SPRINT-C\n:END:\n#+title: Sprint 7\n"
        "#+type: sprint\n#+created: 2026-11-01\n#+start_date: 2026-11-01\n"
        "#+end_date: 2026-11-05\n\nThis page documents a sprint.\n\n"
        "* Status\n\n| Field | Value |\n|-------+-------|\n"
        "| State | STARTED |\n";
}

std::string story_page(std::string_view rows) {
    return ":PROPERTIES:\n:ID: STORY-C\n:END:\n#+title: Story: Chart it\n"
        "#+type: story\n\nThis page documents a story in "
        "[[id:SPRINT-C][Sprint 7]].\n\n* Status\n\n| Field | Value |\n"
        "|-------+-------|\n| State | STARTED |\n\n* Tasks\n\n"
        "| Task | State | Start | End | Description |\n"
        "|------+-------+-------+-----+-------------|\n" +
        std::string(rows);
}

std::string task_page(std::string_view id, std::string_view state) {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n"
        "#+title: Task: " + std::string(id) + "\n#+type: task\n\n"
        "This page documents a task in [[id:STORY-C][Chart it]].\n\n"
        "* Status\n\n| Field | Value |\n|-------+-------|\n| State | " +
        std::string(state) + " |\n";
}

}

TEST_CASE("the sprint charts change with a task's state and end date in its "
    "org files once a sync has stored them", "[app][sync][serve][charts]") {
    namespace http = compass::http;
    const synced_repo s;
    const auto write = [&](std::string_view t1, std::string_view t2,
                           std::string_view rows) {
        s.repo.write("doc/sprint_07/sprint.org", sprint_page());
        s.repo.write("doc/sprint_07/chart_it/story.org", story_page(rows));
        s.repo.write("doc/sprint_07/chart_it/task_one.org",
            task_page("TASK-ONE", t1));
        s.repo.write("doc/sprint_07/chart_it/task_two.org",
            task_page("TASK-TWO", t2));
        s.repo.git("add -A");
        REQUIRE(s.command({"sync"}).status == 0);
    };
    http::app::connection_pool pool(s.database);
    http::types::settings settings;
    settings.views = http::ops::default_views();
    settings.local_view = "team";
    settings.local_subject = "dev";
    http::app::service service(settings, pool);
    http::net::router router;
    service.add_read_routes(router);
    const auto charts = [&] {
        http::domain::http_request req;
        req.method = http::domain::http_method::get;
        req.target = "/v1/checkout/sprint/charts";
        req.headers["host"] = "localhost";
        REQUIRE_FALSE(service.admit(req));
        const auto route = router.match(req.method, req.target,
            req.path_params);
        REQUIRE(route);
        boost::asio::io_context io;
        auto done = boost::asio::co_spawn(io, route->handler(req),
            boost::asio::use_future);
        io.run();
        const auto r = done.get();
        REQUIRE(r.status == http::domain::http_status::ok);
        return r.body;
    };

    write("DONE", "STARTED",
        "| [[id:TASK-ONE][One]] | DONE | 2026-11-01 | 2026-11-02 | |\n"
        "| [[id:TASK-TWO][Two]] | STARTED | 2026-11-02 | | |\n");
    const auto before = charts();
    INFO(before);
    CHECK_THAT(before, ContainsSubstring(
        R"("burnup":[{"date":"2026-11-02","done":1}],"scope":2)"));
    CHECK_THAT(before, ContainsSubstring(
        R"("by_state":[{"state":"STARTED","count":1},{"state":"DONE","count":1}])"));
    CHECK_THAT(before, ContainsSubstring(R"("disagreements":[])"));

    write("DONE", "DONE",
        "| [[id:TASK-ONE][One]] | DONE | 2026-11-01 | 2026-11-03 | |\n"
        "| [[id:TASK-TWO][Two]] | DONE | 2026-11-02 | 2026-11-04 | |\n");
    const auto after = charts();
    INFO(after);
    CHECK_THAT(after, ContainsSubstring(
        R"("burnup":[{"date":"2026-11-03","done":1},)"
        R"({"date":"2026-11-04","done":2}],"scope":2)"));
    CHECK_THAT(after, ContainsSubstring(
        R"({"date":"2026-11-02","day":2,"done":0,"future":false},)"
        R"({"date":"2026-11-03","day":3,"done":1,"future":false},)"
        R"({"date":"2026-11-04","day":4,"done":1,"future":false})"));
    CHECK_THAT(after, ContainsSubstring(
        R"("by_state":[{"state":"DONE","count":2}])"));

    write("DONE", "BLOCKED",
        "| [[id:TASK-ONE][One]] | DONE | 2026-11-01 | 2026-11-03 | |\n"
        "| [[id:TASK-TWO][Two]] | DONE | 2026-11-02 | 2026-11-04 | |\n");
    const auto differs = charts();
    INFO(differs);
    CHECK_THAT(differs, ContainsSubstring(
        R"("by_state":[{"state":"BLOCKED","count":1},{"state":"DONE","count":1}])"));
    CHECK_THAT(differs, ContainsSubstring(
        R"({"kind":"row_state_differs","story_id":"STORY-C",)"
        R"("story":"Story: Chart it","task_id":"TASK-TWO",)"
        R"("task":"Task: TASK-TWO","row_state":"DONE",)"
        R"("document_state":"BLOCKED"})"));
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
    CHECK_THAT(r.err, ContainsSubstring("blames -C \"$PWD\" --brief"));
    CHECK(scoped_git_repo::read_file(hooks / "post-merge") ==
        "#!/bin/sh\necho mine\n");
    for (const auto* name : {"post-checkout", "post-rewrite"}) {
        const auto text = scoped_git_repo::read_file(hooks / name);
        CHECK_THAT(text, ContainsSubstring("sync -C \"$PWD\""));
        CHECK_THAT(text, ContainsSubstring("blames -C \"$PWD\" --brief"));
        CHECK_THAT(text, ContainsSubstring("Written by compass db hooks "
            "install"));
    }
    const auto again = run({"db", "hooks", "install", "-C",
        repo.checkout().generic_string()});
    CHECK_THAT(again.out, ContainsSubstring("post-checkout already current"));
}

#ifdef _WIN32
constexpr char path_list_separator = ';';
constexpr std::string_view compass_ng_file = "compass-ng.exe";
#else
constexpr char path_list_separator = ':';
constexpr std::string_view compass_ng_file = "compass-ng";
#endif

/// Puts a directory first on PATH for as long as it lives.
class path_first final {
public:
    explicit path_first(const std::filesystem::path& dir)
        : old_(compass::platform::process::environment_variable("PATH")
                   .value_or("")) {
        compass::platform::process::set_environment_variable("PATH",
            dir.string() + path_list_separator + old_);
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

/// Requires that PATH names @p file as compass-ng, so a test cannot pass
/// because the lookup found nothing.
void require_found(const std::filesystem::path& file) {
    const auto found = compass::platform::process::find_program("compass-ng");
    REQUIRE(found);
    REQUIRE(std::filesystem::equivalent(*found, file));
}

TEST_CASE("db hooks install runs this compass, not another compass-ng on "
    "PATH", "[app][sync]") {
    const scoped_git_repo repo;
    const auto bin = repo.checkout().parent_path() / "bin";
    const auto other = bin / compass_ng_file;
    scoped_git_repo::write_file(other, "#!/bin/sh\nexit 0\n");
    std::filesystem::permissions(other, std::filesystem::perms::owner_all);
    const path_first on_path(bin);
    require_found(other);
    const auto hook = post_checkout_after_install(repo);
    CHECK_THAT(hook, ContainsSubstring("'" + compass::platform::process::
        executable_path().generic_string() + "' sync -C \"$PWD\""));
    CHECK_THAT(hook, !ContainsSubstring("'compass-ng'"));
    CHECK_THAT(hook, ContainsSubstring(
        "/compass-sync-post-checkout.log\""));
}

TEST_CASE("db hooks install runs compass-ng when PATH's is this compass",
    "[app][sync]") {
    const scoped_git_repo repo;
    const auto bin = repo.checkout().parent_path() / "bin";
    std::filesystem::create_directories(bin);
    const auto self = compass::platform::process::executable_path();
    const auto link = bin / compass_ng_file;
    std::error_code ec;
    std::filesystem::create_symlink(self, link, ec);
#ifdef _WIN32
    if (ec) {
        ec.clear();
        std::filesystem::create_hard_link(self, link, ec);
    }
    if (ec)
        SKIP("this Windows account may not make a symbolic link, and the "
            "test binary's volume is not the temporary directory's, so no "
            "hard link either: " + ec.message());
#endif
    REQUIRE_FALSE(ec);
    const path_first on_path(bin);
    require_found(link);
    const auto hook = post_checkout_after_install(repo);
    CHECK_THAT(hook, ContainsSubstring("'compass-ng' sync -C \"$PWD\""));
    CHECK_THAT(hook, ContainsSubstring("runs\n# whatever compass-ng PATH "
        "names then"));
}

TEST_CASE("a hook runs compass-ng when the system cannot name this compass",
    "[app][sync]") {
    CHECK(app::hook_program({}, std::filesystem::path("/bin/compass-ng")) ==
        "compass-ng");
}

TEST_CASE("a hook refuses to be written with no compass it could run",
    "[app][sync]") {
    CHECK_THROWS_WITH(app::hook_program({}, std::nullopt),
        ContainsSubstring("no compass-ng is on PATH") &&
        ContainsSubstring("fix: install compass"));
}

/**
 * @brief Runs the lines of the post-checkout hook for @p program in the
 * checkout of @p repo with sh, after @p before, and waits for the sync
 * they start in the background.
 */
void run_hook_lines(const scoped_git_repo& repo, const std::string& program,
    const std::string& before) {
    if (!compass::platform::process::find_program("sh"))
        SKIP("no POSIX sh on PATH to run the hook with");
    compass::platform::process::program_call call;
    call.arguments = {"sh", "-c",
        before + app::hook_lines(program, "post-checkout") + "wait\n"};
    call.directory = repo.checkout();
    call.errors = compass::platform::process::error_stream::merge;
    const auto r = compass::platform::process::run_program(call);
    REQUIRE(r.exit_code == 0);
}

/**
 * @brief A program in a directory whose name holds what sh would expand or
 * end a quote at, which writes its arguments beside itself and says so
 * on standard output.
 */
std::filesystem::path awkward_program(const scoped_git_repo& repo) {
#ifdef _WIN32
    const std::string name = "a dir $HOME `x` it's";
#else
    const std::string name = "a dir $HOME `x` it's \\ \"q\"";
#endif
    const auto program = repo.checkout().parent_path() / name / "prog";
    scoped_git_repo::write_file(program, "#!/bin/sh\n"
        "printf '%s\\n' \"$@\" >\"$(dirname \"$0\")/ran\"\n"
        "echo prog wrote this\n");
    std::filesystem::permissions(program, std::filesystem::perms::owner_all);
    return program;
}

TEST_CASE("a hook runs a program whose path sh would otherwise expand",
    "[app][sync]") {
    const scoped_git_repo repo;
    const auto program = awkward_program(repo);
    run_hook_lines(repo, program.generic_string(), "");
    const auto ran = scoped_git_repo::read_file(program.parent_path() / "ran");
    CHECK_THAT(ran, StartsWith("sync\n-C\n") && EndsWith("/checkout\n"));
    CHECK(scoped_git_repo::read_file(repo.checkout() / ".git" /
        "compass-sync-post-checkout.log") == "prog wrote this\n");
}

TEST_CASE("a hook still syncs when git cannot name the git directory",
    "[app][sync]") {
    const scoped_git_repo repo;
    const auto program = awkward_program(repo);
    run_hook_lines(repo, program.generic_string(),
        "GIT_DIR=/nonexistent; export GIT_DIR\n");
    CHECK(std::filesystem::exists(program.parent_path() / "ran"));
    CHECK_FALSE(std::filesystem::exists("/compass-sync-post-checkout.log"));
}
