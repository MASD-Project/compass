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
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.cli/app/application.hpp"
#include "scoped_git_repo.hpp"

namespace {

using namespace compass::cli;
using tests::scoped_git_repo;
using Catch::Matchers::ContainsSubstring;

constexpr std::string_view configuration =
    "#+output: out\n\n* Codecs\n\n"
    "| name | enabled | options |\n"
    "| document_index | no | |\n"
    "| required_sections | no | |\n";

std::string check_document(std::string_view exceptions = {},
    std::string_view examples = {}) {
    return "#+title: Check: portable C++\n\n"
        "* Definition\n"
        ":PROPERTIES:\n"
        ":ENGINE: forbid\n"
        ":FILES: src/**/*.cpp\n"
        ":OUTSIDE: src/platform/**\n"
        ":END:\n\n"
        "** atomic_shared_ptr\n"
        ":PROPERTIES:\n"
        ":CPP_TEXT: \\batomic\\s*<\\s*(std\\s*::\\s*)?shared_ptr\\b\n"
        ":MESSAGE: std::atomic<std::shared_ptr> is not portable\n"
        ":END:\n\n"
        "Apple's libc++ lacks it.\n\n" + std::string(examples) +
        "* Exceptions\n\n"
        "| path | line | rule | expires | approver | reason |\n" +
        std::string(exceptions);
}

constexpr std::string_view violation =
    "std::atomic<std::shared_ptr<int>> current;\n";

void commit_all(const scoped_git_repo& repo) {
    repo.git("add -A");
    repo.git("-c user.name=t -c user.email=t@example.org "
             "-c commit.gpgsign=false commit -q -m c");
}

struct outcome {
    int status = -1;
    std::string out;
    std::string err;

    [[nodiscard]] std::vector<std::string> findings() const {
        static const std::regex finding(
            "^([^: ]+:[0-9]+):[0-9]+: (?:warning: )?([^: ]+): .*");
        std::vector<std::string> lines;
        std::istringstream in(out);
        std::smatch m;
        for (std::string line; std::getline(in, line);) {
            if (std::regex_match(line, m, finding))
                lines.push_back(m[1].str() + ":" + m[2].str());
        }
        return lines;
    }
};

outcome check(const scoped_git_repo& repo,
    std::vector<std::string> extra = {}) {
    std::vector<std::string> args{"check", "-C",
        repo.checkout().generic_string(), "-j", "2", "--today",
        "2026-11-18"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::vector<std::string_view> views(args.begin(), args.end());
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    const auto status = app::run(views, "/", in, out, err);
    return {status, out.str(), err.str()};
}

void write_checkout(const scoped_git_repo& repo) {
    repo.write(".compass.org", configuration);
    repo.write("compass/checks/portable_cpp.org", check_document());
    repo.write("src/core/cache.cpp", std::string("int a;\n") +
        std::string(violation));
    repo.write("src/platform/atomic.cpp", violation);
}

}

TEST_CASE("a check document runs as a codec over the files it covers",
    "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);

    const auto r = check(repo);
    CHECK(r.status == 1);
    CHECK(r.findings() == std::vector<std::string>{
        "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});
}

TEST_CASE("an exception in the check's own table excuses its finding",
    "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    repo.write("compass/checks/portable_cpp.org", check_document(
        "| src/core/cache.cpp | 2 | atomic_shared_ptr | 2027-01-31 | marco "
        "| guarded by a mutex until the platform wrapper lands |\n"));

    const auto r = check(repo);
    CHECK(r.status == 0);
    CHECK_THAT(r.out, ContainsSubstring("1 excused by exception"));
}

TEST_CASE("editing a check's prose runs nothing again; editing its "
    "definition runs it again", "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    CHECK(check(repo).status == 1);

    auto prose = check_document();
    prose.replace(prose.find("lacks it."), 9, "has none.");
    repo.write("compass/checks/portable_cpp.org", prose);
    const auto unchanged = check(repo);
    CHECK(unchanged.findings().size() == 1);
    CHECK_THAT(unchanged.out, ContainsSubstring(" portable_cpp 0"));

    auto definition = prose;
    definition.replace(definition.find(":OUTSIDE: src/platform/**"), 25,
        ":OUTSIDE: src/none/**");
    repo.write("compass/checks/portable_cpp.org", definition);
    const auto changed = check(repo);
    CHECK(changed.findings().size() == 2);
    CHECK_THAT(changed.out, ContainsSubstring(" portable_cpp 1"));
}

TEST_CASE("check of a commit with no check documents uses the working "
    "tree's", "[app][checks]") {
    scoped_git_repo repo;
    repo.write(".compass.org", configuration);
    repo.write("src/core/cache.cpp", violation);
    commit_all(repo);
    repo.write("compass/checks/portable_cpp.org", check_document());

    const auto r = check(repo, {"--commit", "HEAD"});
    CHECK(r.findings() == std::vector<std::string>{
        "src/core/cache.cpp:1:portable_cpp/atomic_shared_ptr"});
    CHECK_THAT(r.err, ContainsSubstring("has no check documents; using the "
        "working tree's"));
}

TEST_CASE("a check document that cannot run fails the command and says "
    "why", "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    auto broken = check_document();
    broken.replace(broken.find(":ENGINE: forbid"), 15, ":ENGINE: count");
    repo.write("compass/checks/portable_cpp.org", broken);

    const auto r = check(repo);
    CHECK(r.status == 2);
    CHECK_THAT(r.err, ContainsSubstring("compass/checks/portable_cpp.org:5: "
        "the engine is 'count'"));
}

TEST_CASE("an example that does not fire is reported on its block, which "
    "moves with the prose around it, and editing it runs the check again",
    "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    const std::string examples =
        "* Examples\n\n"
        "#+begin_src cpp :compass fires=atomic_shared_ptr :path src/a.cpp\n"
        "std::atomic<std::shared_ptr<int>> p;\n"
        "#+end_src\n\n"
        "#+begin_src cpp :compass quiet :path src/platform/a.cpp\n"
        "std::atomic<std::shared_ptr<int>> p;\n"
        "#+end_src\n\n"
        "#+begin_src cpp :compass fires=atomic_shared_ptr :path src/b.cpp\n"
        "std::shared_ptr<int> p;\n"
        "#+end_src\n\n";
    repo.write("compass/checks/portable_cpp.org", check_document({},
        examples));

    const auto r = check(repo);
    CHECK(r.findings() == std::vector<std::string>{
        "compass/checks/portable_cpp.org:28:portable_cpp/example",
        "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});

    auto moved = check_document({}, examples);
    moved.replace(moved.find("Apple's libc++ lacks it."), 24,
        "Apple's libc++\nlacks it.");
    repo.write("compass/checks/portable_cpp.org", moved);
    const auto shifted = check(repo);
    CHECK(shifted.findings() == std::vector<std::string>{
        "compass/checks/portable_cpp.org:29:portable_cpp/example",
        "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});

    auto fixed = examples;
    fixed.replace(fixed.find("std::shared_ptr<int> p;"), 23,
        "std::atomic<std::shared_ptr<int>> q;");
    repo.write("compass/checks/portable_cpp.org", check_document({}, fixed));
    const auto again = check(repo);
    CHECK(again.findings() == std::vector<std::string>{
        "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});
    CHECK_THAT(again.out, ContainsSubstring(" portable_cpp 1"));
}

TEST_CASE("check --codec runs the named checks and codecs and nothing else",
    "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    repo.write(".compass.org", std::string(configuration) +
        "| sql_hygiene | yes | roots=sql |\n");
    repo.write("sql/a.sql", "create table a (x int);\n");

    CHECK(check(repo).findings() == std::vector<std::string>{
        "sql/a.sql:1:sql_hygiene/not_re_runnable",
        "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});
    CHECK(check(repo, {"--codec", "portable_cpp"}).findings() ==
        std::vector<std::string>{
            "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});
    CHECK(check(repo, {"--codec", "sql_hygiene"}).findings() ==
        std::vector<std::string>{"sql/a.sql:1:sql_hygiene/not_re_runnable"});
    CHECK(check(repo, {"--codec", "lint", "--codec", "portable_cpp"})
        .findings() == std::vector<std::string>{
            "src/core/cache.cpp:2:portable_cpp/atomic_shared_ptr"});

    const auto unknown = check(repo, {"--codec", "portable_c"});
    CHECK(unknown.status == 2);
    CHECK_THAT(unknown.err, ContainsSubstring("--codec portable_c: no codec "
        "or check has that name"));
}

namespace {

/**
 * @brief A checkout with a format check over the C++ under src, outside
 * src/platform, run by a fake formatter that puts a line on top of each
 * file once, and three files: one it leaves alone, one it would change,
 * and one it would change that the check does not cover.
 */
void write_format_checkout(const scoped_git_repo& repo,
    std::string_view program = "bin/fake-format") {
    repo.write(".compass.org", configuration);
    repo.write("compass/checks/cpp_format.org",
        "#+title: Check: C++ formatting\n\n"
        "* Definition\n"
        ":PROPERTIES:\n"
        ":ENGINE: format\n"
        ":FORMATTER: clang-format\n"
        ":PROGRAM: " + std::string(program) + "\n"
        ":STYLE: style\n"
        ":FILES: src/**/*.cpp\n"
        ":OUTSIDE: src/platform/**\n"
        ":END:\n\n"
        "* Exceptions\n\n"
        "| path | line | rule | expires | approver | reason |\n");
    repo.write("style", "fake\n");
    repo.write("src/core/good.cpp", "// formatted\nint a;\n");
    repo.write("src/core/bad.cpp", "int b;\n");
    repo.write("src/platform/skipped.cpp", "int c;\n");
    const auto fake = repo.checkout() / "bin/fake-format";
    scoped_git_repo::write_file(fake, "#!/bin/sh\n"
        "if [ \"$1\" = --version ]; then echo fake 1; exit 0; fi\n"
        "for f in \"$@\"; do\n"
        "  case \"$f\" in -*) continue;; esac\n"
        "  if [ \"$(head -n 1 \"$f\")\" != '// formatted' ]; then\n"
        "    { echo '// formatted'; cat \"$f\"; } > \"$f.new\"\n"
        "    mv \"$f.new\" \"$f\"\n"
        "  fi\n"
        "done\n");
    std::filesystem::permissions(fake, std::filesystem::perms::owner_all);
}

int generate(const scoped_git_repo& repo,
    std::vector<std::string> extra = {}) {
    std::vector<std::string> args{"generate", "-C",
        repo.checkout().generic_string(), "-j", "2"};
    args.insert(args.end(), extra.begin(), extra.end());
    const std::vector<std::string_view> views(args.begin(), args.end());
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    return app::run(views, "/", in, out, err);
}

}

TEST_CASE("a format check reports each file it covers that its formatter "
    "would change, and generate leaves the files as they are",
    "[app][checks][posix]") {
    scoped_git_repo repo;
    write_format_checkout(repo);

    const auto r = check(repo);
    CHECK(r.status == 1);
    CHECK(r.findings() == std::vector<std::string>{
        "src/core/bad.cpp:1:cpp_format/unformatted"});
    CHECK_THAT(r.out, ContainsSubstring("clang-format formats this file "
        "differently"));

    CHECK(generate(repo) == 0);
    CHECK(scoped_git_repo::read_file(repo.checkout() / "src/core/bad.cpp") == "int b;\n");

    repo.write("src/core/bad.cpp", "// formatted\nint b;\n");
    CHECK(check(repo).status == 0);
}

TEST_CASE("an exception in a format check's table excuses its file",
    "[app][checks][posix]") {
    scoped_git_repo repo;
    write_format_checkout(repo);
    const auto document = scoped_git_repo::read_file(
        repo.checkout() / "compass/checks/cpp_format.org");
    repo.write("compass/checks/cpp_format.org", document +
        "| src/core/bad.cpp | 1 | unformatted | 2027-01-31 | marco "
        "| vendored as it came |\n");

    const auto r = check(repo);
    CHECK(r.status == 0);
    CHECK_THAT(r.out, ContainsSubstring("1 excused by exception"));
}

TEST_CASE("a format check whose program is not found fails the command and "
    "names it", "[app][checks]") {
    scoped_git_repo repo;
    write_format_checkout(repo, "bin/no-such-format");

    const auto r = check(repo);
    CHECK(r.status == 2);
    CHECK_THAT(r.err, ContainsSubstring("none of bin/no-such-format is a "
        "program, for the formatter clang-format"));
}

namespace {

std::string limit_document(std::string_view ceilings,
    std::string_view drawer) {
    return "#+title: Check: wide types\n\n"
        "* Definition\n"
        ":PROPERTIES:\n"
        ":ENGINE: limit\n"
        ":FILES: src/**/*.hpp\n"
        ":FACT: cpp_fields\n"
        ":CEILING: 2\n" + std::string(drawer) +
        ":END:\n\n"
        "* Ceilings\n\n"
        "| path | type | ceiling |\n"
        "|------+------+---------|\n" + std::string(ceilings);
}

void write_limit_checkout(const scoped_git_repo& repo,
    std::string_view ceilings, std::string_view drawer = "") {
    repo.write(".compass.org", configuration);
    repo.write("compass/checks/wide_types.org", limit_document(ceilings,
        drawer));
    repo.write("src/a.hpp", "struct narrow { int a; int b; };\n"
        "struct wide {\n    int a, b, c;\n    void f();\n};\n");
    repo.write("src/b.hpp", "class listed {\n    int a; int b; int c;\n"
        "    int d;\n};\n");
}

}

TEST_CASE("a limit check reports each type over its ceiling and keeps to "
    "the ceilings its table records", "[app][checks]") {
    scoped_git_repo repo;
    write_limit_checkout(repo, "| src/b.hpp | listed | 4 |\n");

    const auto r = check(repo);
    CHECK(r.status == 1);
    CHECK(r.findings() == std::vector<std::string>{
        "src/a.hpp:2:wide_types/over_ceiling"});
    CHECK_THAT(r.out, ContainsSubstring("struct wide has 3 fields; the "
        "ceiling is 2"));

    write_limit_checkout(repo, "| src/b.hpp | listed | 3 |\n"
        "| src/a.hpp | wide | 3 |\n");
    const auto grown = check(repo);
    CHECK(grown.findings() == std::vector<std::string>{
        "src/b.hpp:1:wide_types/over_ceiling"});
    CHECK_THAT(grown.out, ContainsSubstring("class listed has 4 fields; its "
        "recorded ceiling is 3"));
}

TEST_CASE("a limit check reports a recorded ceiling its type no longer "
    "reaches on the row that records it", "[app][checks]") {
    scoped_git_repo repo;
    write_limit_checkout(repo, "| src/b.hpp | listed | 5 |\n"
        "| src/a.hpp | wide | 3 |\n"
        "| src/a.hpp | narrow | 3 |\n");

    const auto r = check(repo);
    CHECK(r.status == 1);
    CHECK(r.findings() == std::vector<std::string>{
        "compass/checks/wide_types.org:15:wide_types/below_record",
        "compass/checks/wide_types.org:17:wide_types/below_record"});
    CHECK_THAT(r.out, ContainsSubstring("lower its row to 4"));
    CHECK_THAT(r.out, ContainsSubstring("remove its row"));
}

TEST_CASE("a check of severity warning reports its findings as warnings and "
    "fails nothing", "[app][checks]") {
    scoped_git_repo repo;
    write_limit_checkout(repo, "| src/b.hpp | listed | 3 |\n",
        ":SEVERITY: warning\n");

    const auto r = check(repo);
    CHECK(r.status == 0);
    CHECK(r.findings() == std::vector<std::string>{
        "src/a.hpp:2:wide_types/over_ceiling",
        "src/b.hpp:1:wide_types/over_ceiling"});
    CHECK_THAT(r.out, ContainsSubstring("src/a.hpp:2:1: warning: "
        "wide_types/over_ceiling: struct wide has 3 fields"));
    CHECK_THAT(r.out, ContainsSubstring("2 diagnostics, 2 warnings"));
}

namespace {

std::string codec_document(std::string_view codec) {
    return "#+title: Check: data\n\n* Definition\n:PROPERTIES:\n:CODEC: " +
        std::string(codec) + "\n:END:\n\n* Index fields\n\n| field |\n"
        "| Index |\n";
}

}

TEST_CASE("a document that gives data names a codec that reads tables, "
    "once", "[app][checks]") {
    scoped_git_repo repo;
    write_checkout(repo);
    repo.write("compass/checks/data.org", codec_document("no_such_codec"));
    CHECK_THAT(check(repo).err, ContainsSubstring("compass/checks/data.org:5: "
        "no codec is named no_such_codec"));

    repo.write("compass/checks/data.org", codec_document("document_index"));
    CHECK_THAT(check(repo).err, ContainsSubstring("compass/checks/data.org:5: "
        "document_index reads no data tables"));

    repo.write("compass/checks/data.org",
        codec_document("conventions_coverage"));
    repo.write("compass/checks/more.org",
        codec_document("conventions_coverage"));
    const auto twice = check(repo);
    CHECK(twice.status == 2);
    CHECK_THAT(twice.err, ContainsSubstring("compass/checks/more.org:5: "
        "another document already gives conventions_coverage's data"));

    repo.write("compass/checks/more.org",
        codec_document("ore_value_sets conventions_coverage"));
    CHECK_THAT(check(repo).err, ContainsSubstring("compass/checks/more.org:5: "
        "another document already gives conventions_coverage's data"));
    repo.write("compass/checks/more.org",
        codec_document("ore_value_sets parameter_value_sets"));
    const auto shared = check(repo);
    CHECK_THAT(shared.err, !ContainsSubstring("another document"));
    CHECK_THAT(shared.err, !ContainsSubstring("reads no data tables"));
}

namespace {

constexpr std::string_view inventory_configuration =
    "#+output: .\n\n* Codecs\n\n"
    "| name | enabled | options |\n"
    "| document_index | no | |\n"
    "| required_sections | no | |\n"
    "| check_inventory | yes | id=A1D08435-9DCB-4B63-A33F-2E1A87DA62A2 "
    "created=2026-11-21 updated=2026-11-21 |\n";

std::string with_id(std::string_view id, const std::string& document) {
    return ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n" + document;
}

}

TEST_CASE("the check inventory lists every codec and check of the run, "
    "enabled first, each linked to the document that defines it",
    "[app][checks]") {
    scoped_git_repo repo;
    repo.write(".compass.org", inventory_configuration);
    repo.write("compass/checks/portable_cpp.org",
        with_id("11111111-2222-3333-4444-555555555555", check_document()));
    repo.write("compass/checks/data.org",
        with_id("66666666-7777-8888-9999-AAAAAAAAAAAA",
            codec_document("conventions_coverage")));
    repo.write("src/core/a.cpp", "int a;\n");
    repo.git("add -A");
    REQUIRE(generate(repo) == 0);
    const auto page = scoped_git_repo::read_file(repo.checkout() /
        "doc/knowledge/compass/check_inventory.org");

    CHECK(page.starts_with(":PROPERTIES:\n"
        ":ID: A1D08435-9DCB-4B63-A33F-2E1A87DA62A2\n:END:\n"
        "#+title: Check inventory\n"));
    CHECK_THAT(page, ContainsSubstring("#+created: 2026-11-21\n"));
    CHECK_FALSE(page.contains("\n* Summary"));
    CHECK(page.find("\n\nThis page lists every check") <
        page.find("\n* Detail\n"));
    CHECK(page.find("\n* Detail\n") < page.find("\n* See also\n"));
    CHECK_THAT(page, ContainsSubstring("| =portable_cpp= | yes | check | "
        "error | "));
    CHECK_THAT(page, ContainsSubstring("[[id:11111111-2222-3333-4444-"
        "555555555555][compass/checks/portable_cpp.org]] |"));
    CHECK_THAT(page, ContainsSubstring("| =conventions_coverage= | no | "
        "check | error | "));
    CHECK_THAT(page, ContainsSubstring("[[id:66666666-7777-8888-9999-"
        "AAAAAAAAAAAA][compass/checks/data.org]]"));
    CHECK_THAT(page, ContainsSubstring("| =atomic_shared_ptr= | Apple's "
        "libc++ lacks it. |"));
    CHECK_THAT(page, ContainsSubstring("*** check_inventory"));
    CHECK_THAT(page, ContainsSubstring("| =names_missing_file= | "));
    CHECK(page.find("| =portable_cpp= |") <
        page.find("| =conventions_coverage= |"));
    repo.git("add -A");
    CHECK(check(repo).status == 0);

    repo.write("compass/checks/more.org", check_document());
    repo.git("add -A");
    const auto changed = check(repo);
    CHECK(changed.status == 1);
    CHECK(changed.findings() == std::vector<std::string>{
        "doc/knowledge/compass/check_inventory.org:12:check_inventory/drift"});
}

TEST_CASE("the check inventory states the committed configuration, "
    "whatever --set or --codec a run gives", "[app][checks]") {
    scoped_git_repo repo;
    constexpr std::string_view off = "| document_index | no |";
    std::string configuration(inventory_configuration);
    configuration.replace(configuration.find(off), off.size(),
        "| document_index | yes |");
    repo.write(".compass.org", configuration);
    repo.write("compass/checks/portable_cpp.org",
        with_id("11111111-2222-3333-4444-555555555555", check_document()));
    repo.write("src/core/a.cpp", "int a;\n");
    repo.git("add -A");
    REQUIRE(generate(repo) == 0);
    const auto path = repo.checkout() /
        "doc/knowledge/compass/check_inventory.org";
    const auto page = scoped_git_repo::read_file(path);
    REQUIRE_THAT(page, ContainsSubstring("| =document_index= | yes |"));
    repo.git("add -A");
    REQUIRE(check(repo).status == 0);

    const auto overridden =
        check(repo, {"--set", "document_index.enabled=false"});
    CHECK(overridden.findings().empty());
    CHECK(overridden.status == 0);
    const auto selected = check(repo, {"--codec", "check_inventory"});
    CHECK(selected.findings().empty());
    CHECK(selected.status == 0);

    REQUIRE(generate(repo, {"--set", "document_index.enabled=false"}) == 0);
    CHECK(scoped_git_repo::read_file(path) == page);
}

namespace {

constexpr std::string_view auto_ptr_rule =
    "** auto_ptr\n"
    ":PROPERTIES:\n"
    ":CPP_TEXT: \\bauto_ptr\\b\n"
    ":MESSAGE: std::auto_ptr was removed in C++17\n"
    ":END:\n\n";

/**
 * @brief check_document with the rule auto_ptr added to its Definition.
 */
std::string with_auto_ptr(std::string document) {
    document.insert(document.find("* Exceptions"), auto_ptr_rule);
    return document;
}

}

TEST_CASE("ratchet judges the merge base by the check documents of the "
    "checkout", "[app][checks][ratchet]") {
    scoped_git_repo repo;
    repo.write(".compass.org", configuration);
    repo.write("src/core/old.cpp", std::string("int a;\n") +
        std::string(violation) + "std::auto_ptr<int> p;\n");

    SECTION("a check document added over old violations finds none new") {
        commit_all(repo);
        repo.git("branch base");
        repo.write("compass/checks/portable_cpp.org", check_document());
        commit_all(repo);

        const auto r = check(repo, {"--ratchet", "base"});
        INFO(r.out + r.err);
        CHECK(r.status == 0);
        CHECK(r.findings().empty());
        CHECK_THAT(r.out, ContainsSubstring("0 new diagnostics, 1 excused"));
    }
    SECTION("a violation the same commit adds is new") {
        commit_all(repo);
        repo.git("branch base");
        repo.write("compass/checks/portable_cpp.org", check_document());
        repo.write("src/core/new.cpp", violation);
        commit_all(repo);

        const auto r = check(repo, {"--ratchet", "base"});
        INFO(r.out + r.err);
        CHECK(r.status == 1);
        CHECK(r.findings() == std::vector<std::string>{
            "src/core/new.cpp:1:portable_cpp/atomic_shared_ptr"});
    }
    SECTION("a rule added to a check document finds none new") {
        repo.write("compass/checks/portable_cpp.org", check_document());
        commit_all(repo);
        repo.git("branch base");
        repo.write("compass/checks/portable_cpp.org",
            with_auto_ptr(check_document()));
        commit_all(repo);

        const auto r = check(repo, {"--ratchet", "base"});
        INFO(r.out + r.err);
        CHECK(r.status == 0);
        CHECK(r.findings().empty());
        CHECK_THAT(r.out, ContainsSubstring("0 new diagnostics, 2 excused"));
    }
    SECTION("a renamed check document finds none new under its new name") {
        repo.write("compass/checks/portable_cpp.org", check_document());
        commit_all(repo);
        repo.git("branch base");
        repo.git("mv compass/checks/portable_cpp.org "
                 "compass/checks/portable.org");
        commit_all(repo);

        const auto r = check(repo, {"--ratchet", "base"});
        INFO(r.out + r.err);
        CHECK(r.status == 0);
        CHECK(r.findings().empty());
        CHECK_THAT(r.out, ContainsSubstring("0 new diagnostics, 1 excused"));
    }
    SECTION("an exception removed from a check document leaves its finding "
        "old") {
        repo.write("compass/checks/portable_cpp.org", check_document(
            "| src/core/old.cpp | 2 | atomic_shared_ptr | 2027-01-31 | marco "
            "| until the platform wrapper lands |\n"));
        commit_all(repo);
        repo.git("branch base");
        repo.write("compass/checks/portable_cpp.org", check_document());
        commit_all(repo);

        CHECK(check(repo).findings() == std::vector<std::string>{
            "src/core/old.cpp:2:portable_cpp/atomic_shared_ptr"});
        const auto r = check(repo, {"--ratchet", "base"});
        INFO(r.out + r.err);
        CHECK(r.status == 0);
        CHECK(r.findings().empty());
        CHECK_THAT(r.out, ContainsSubstring("0 new diagnostics, 1 excused"));
    }
}

TEST_CASE("a check document tagged evidence defines no check, and outside "
    "an evidence/ directory is reported", "[app][checks][evidence]") {
    scoped_git_repo repo;
    write_checkout(repo);
    repo.write("compass/checks/portable_cpp.org",
        "#+filetags: :evidence:\n" + check_document());

    const auto r = check(repo);
    CHECK(r.status == 1);
    CHECK(r.findings() == std::vector<std::string>{
        "compass/checks/portable_cpp.org:1:"
        "evidence_location/outside_evidence_directory"});
}
