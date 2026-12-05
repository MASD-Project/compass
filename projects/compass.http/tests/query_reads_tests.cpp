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
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/use_future.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "compass.db/io/corpus.hpp"
#include "compass.db/io/layout.hpp"
#include "compass.db/io/schema.hpp"
#include "compass.db/ops/extract.hpp"
#include "compass.ingest/org/parser.hpp"
#include "compass.http/app/service.hpp"
#include "compass.http/net/binding.hpp"
#include "compass.http/ops/views.hpp"
#include "compass.http/query/reads.hpp"
#include "compass.http/query/writes.hpp"
#include "compass.store/ops/blob_hash.hpp"
#include "compass.testing/database/scoped_cluster.hpp"
#include "llama_stub.hpp"

namespace {

using namespace compass::http;
using Catch::Matchers::ContainsSubstring;
namespace db = compass::db;

std::string page(std::string_view id, std::string_view type, std::string_view title,
                 std::string_view audience, std::string_view body,
                 std::string_view header = "") {
    std::string out = ":PROPERTIES:\n:ID: " + std::string(id) + "\n:END:\n#+title: " +
        std::string(title) + "\n#+type: " + std::string(type) + "\n" + std::string(header);
    if (!audience.empty())
        out += "#+audience: " + std::string(audience) + "\n";
    return out + "\n" + std::string(body) + "\n";
}

std::string scenario(std::string_view id, std::string_view story, std::string_view audience) {
    return page(id, "test_scenario", "Test Scenario: " + std::string(id), audience,
                "This page documents a test scenario.\n\n* Scenario Info\n\n"
                "| Field         | Value |\n|---------------+-------|\n"
                "| Parent story  | [[id:" + std::string(story) + "][Story]] |\n\n"
                "* Steps\n\n** Log in\n\n- Sign in.\n\n** Open\n\n- Open it.");
}

/*
 * The corpus of environment main. The public view, audience: user, sees
 * STORY-PUB, its scenario SC-PUB, the guide and SPRINT-1, the started sprint
 * of STORY-PUB and STORY-1; team sees every page,
 * STORY-PUB's scenario SC-HID too. The guide, tagged howto, links to
 * STORY-PUB and to STORY-1, to the heading PLAN-PUB of STORY-PUB, and by
 * path to SC-PUB and SC-HID. Environment other places the same pages and
 * holds no run or campaign.
 */
struct corpus final {
    std::string conninfo;
    std::int64_t public_run = 0;
    std::int64_t team_run = 0;
    std::int64_t public_campaign = 0;
    std::int64_t team_campaign = 0;
};

/// The seeded corpus, made once. Skips the test when the machine has no
/// PostgreSQL server programs.
const corpus& seeded() {
    static std::unique_ptr<corpus> made;
    if (made)
        return *made;
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto out = std::make_unique<corpus>();
    out->conninfo = cluster->create_database();
    db::io::connection c(out->conninfo);
    db::io::init(c, "english");

    std::deque<std::string> sources;
    std::deque<compass::org::types::tables> tables;
    std::vector<db::types::corpus_document> documents;
    const auto add = [&](std::string text) {
        auto& s = sources.emplace_back(std::move(text));
        auto& t = tables.emplace_back();
        compass::ingest::org::parse(s, t);
        documents.push_back(db::ops::extract(compass::store::ops::blob_id_of(s), s,
                                             compass::org::types::view(t)));
    };
    add(page("STORY-PUB", "story", "Publish the guide", "user",
             "A story users see, in [[id:SPRINT-1][the sprint]].\n\n* Plan\n:PROPERTIES:\n:ID: PLAN-PUB\n:END:\n\nWrite it."));
    add(page("STORY-1", "story", "Tune the index", "",
             "A story for the team, in [[id:SPRINT-1][the sprint]]."));
    add(scenario("SC-PUB", "STORY-PUB", "user"));
    add(scenario("SC-1", "STORY-1", ""));
    add(scenario("SC-HID", "STORY-PUB", ""));
    add(page("GUIDE", "knowledge", "The guide", "user",
             "See [[id:STORY-PUB][the published story]], [[id:PLAN-PUB][its plan]] and "
             "[[id:STORY-1][the index]]; the scenarios [[file:p12.org][in public]] and "
             "[[file:p14.org][in hiding]].\n\n"
             "* Usage\n\nRead it.",
             "#+filetags: :howto:\n"));
    add(page("SPRINT-1", "sprint", "Sprint 1", "user",
             "This page documents a sprint.\n\n* Status\n\n| Field | Value |\n"
             "|-------+-------|\n| State | STARTED |\n| Owner | brave_hopper |\n| Found by | solid_dirac |",
             "#+created: 2026-11-01\n"));
    std::vector<db::types::placement> placed;
    for (std::size_t i = 0; i < documents.size(); ++i)
        placed.push_back({"doc/p" + std::to_string(10 + i) + ".org", documents[i].hash});
    db::types::environment e;
    e.name = "main";
    e.root = "/work/main";
    db::io::write_environment(c, e, documents, placed);
    db::io::lay_out(c, "main");
    db::types::environment other;
    other.name = "other";
    other.root = "/work/other";
    db::io::write_environment(c, other, documents, placed);

    const db::types::view_filter all{"true"};
    const domain::caller ana{"team", "ana", std::nullopt};
    const auto start = [&](std::string id) {
        messages::start_run_request r;
        r.environment = "main";
        r.scenario_id = std::move(id);
        return query::start_run(c, all, ana, r);
    };
    const auto pub = start("SC-PUB");
    const auto team = start("SC-1");
    out->public_run = pub.run;
    out->public_campaign = pub.campaign;
    out->team_run = team.run;
    out->team_campaign = team.campaign;
    const std::vector<std::string> kinds{"defect", "question"};
    const auto note = [&](std::int64_t campaign, std::optional<std::string> on,
                          std::string text) {
        messages::add_note_request r;
        r.environment = "main";
        r.campaign = campaign;
        r.scenario_id = std::move(on);
        r.kind = "defect";
        r.text = std::move(text);
        static_cast<void>(query::add_note(c, all, ana, kinds, r));
    };
    note(out->public_campaign, std::nullopt, "The guide has a typo.");
    note(out->public_campaign, "SC-HID", "The index is slow.");
    note(out->team_campaign, std::nullopt, "The index is stale.");
    made = std::move(out);
    return *made;
}

domain::http_response answer(const app::service& s, const net::router& router,
                             const std::string& target, const std::string& view) {
    domain::http_request req;
    req.target = target;
    req.headers["compass-view"] = view;
    req.headers["host"] = "localhost";
    const auto path = req.target.substr(0, req.target.find('?'));
    const auto route = router.match(req.method, path, req.path_params);
    REQUIRE(route);
    for (auto& [name, value] : net::query_parameters(req.target))
        req.query_params.try_emplace(name, value);
    REQUIRE_FALSE(s.admit(req));
    boost::asio::io_context io;
    auto done = boost::asio::co_spawn(io, route->handler(req), boost::asio::use_future);
    io.run();
    return done.get();
}

/*
 * A corpus of three pages in environment main: TARGET, which users see;
 * LINKER, which only the team sees and links to TARGET before its first
 * heading, twice in one paragraph three headings down, in a table cell, in a
 * table row and in a paragraph of accented words too long to keep whole, in a
 * list item, a heading, a table's caption, a drawer and a source block;
 * and STALE, whose stored link to TARGET names the ordinal of its other link.
 */
const std::string& linked() {
    static std::string conninfo;
    if (!conninfo.empty())
        return conninfo;
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    const auto made = cluster->create_database();
    db::io::connection c(made);
    db::io::init(c, "english");
    std::string filler;
    while (filler.size() < 700)
        filler += "word ";
    std::string accents;
    while (accents.size() < 701)
        accents += "ação é ";
    std::deque<std::string> sources;
    std::deque<compass::org::types::tables> tables;
    std::vector<db::types::corpus_document> documents;
    for (auto text : {page("TARGET", "story", "The target", "user", "Linked to."),
                      page("LINKER", "knowledge", "The linker", "",
                           "Before any heading, [[id:TARGET][the top]].\n\n"
                           "* Outer\n\n** Inner\n\n*** Deep\n\n"
                           "First [[id:TARGET][one]] then\nagain [[id:TARGET][two]] in one paragraph.\n\n"
                           "* Tables and lists\n\n| Cell | [[id:TARGET][in a cell]] |\n\n"
                           "- an item with [[id:TARGET][in a list]]\n- another item\n\n"
                           "| Wide | " + filler + " [[id:TARGET][in a wide cell]] " + filler + " |\n\n"
                           "** A heading with [[id:TARGET][a heading link]]\n"
                           ":PROPERTIES:\n:SEE: [[id:TARGET][in a drawer]]\n:END:\n\n"
                           "#+caption: About [[id:TARGET][a caption]].\n| Captioned |\n\n"
                           "#+begin_src org\n[[id:TARGET][in a block]]\n#+end_src\n\n"
                           "* Long\n\nStart " + filler + " [[id:OTHER][elsewhere]] and " + filler +
                           " middle [[id:TARGET][in the middle]] end " + filler + " stop.\n\n"
                           "* Accents\n\n" + accents + " [[id:TARGET][among accents]] " + accents),
                      page("STALE", "knowledge", "The stale linker", "",
                           "[[id:OTHER][first]] then [[id:TARGET][second]].")}) {
        auto& src = sources.emplace_back(std::move(text));
        auto& t = tables.emplace_back();
        compass::ingest::org::parse(src, t);
        documents.push_back(db::ops::extract(compass::store::ops::blob_id_of(src), src,
                                             compass::org::types::view(t)));
    }
    std::vector<db::types::placement> placed{{"doc/target.org", documents[0].hash},
                                             {"doc/linker.org", documents[1].hash},
                                             {"doc/stale.org", documents[2].hash}};
    db::types::environment e;
    e.name = "main";
    e.root = "/work/main";
    db::io::write_environment(c, e, documents, placed);
    c.exec("UPDATE corpus.link l SET ord = l.ord + 100 FROM corpus.placement p\n"
           "WHERE p.hash = l.hash AND p.path = 'doc/stale.org'");
    c.exec("UPDATE corpus.link l SET ord = 0 FROM corpus.placement p\n"
           "WHERE p.hash = l.hash AND p.path = 'doc/stale.org' AND l.target_id = 'TARGET'");
    conninfo = made;
    return conninfo;
}

/// Whether @p s is whole UTF-8: no sequence cut short and none begun midway.
bool valid_utf8(std::string_view s) {
    for (std::size_t at = 0; at < s.size();) {
        const auto lead = static_cast<unsigned char>(s[at]);
        const std::size_t length = lead < 0x80 ? 1 : lead >> 5 == 0x6 ? 2 : lead >> 4 == 0xE ? 3
            : lead >> 3 == 0x1E ? 4 : 0;
        if (length == 0 || at + length > s.size())
            return false;
        for (std::size_t n = 1; n < length; ++n)
            if ((static_cast<unsigned char>(s[at + n]) & 0xC0) != 0x80)
                return false;
        at += length;
    }
    return true;
}

/// A router answering the read routes from the seeded database.
struct reads final {
    explicit reads(const corpus& data,
                   std::vector<types::view_definition> views = ops::default_views())
        : reads(data.conninfo, std::move(views)) {}

    explicit reads(const std::string& conninfo,
                   std::vector<types::view_definition> views = ops::default_views())
        : pool(conninfo)
        , s(settings(std::move(views)), pool) {
        s.add_read_routes(router);
    }

    static types::settings settings(std::vector<types::view_definition> views) {
        types::settings out;
        out.views = std::move(views);
        return out;
    }

    domain::http_response get(const std::string& target, const std::string& view = "team") {
        return answer(s, router, target, view);
    }

    app::connection_pool pool;
    app::service s;
    net::router router;
};

/// Skips the test when the machine has no PostgreSQL server programs.
const std::string& lighthouse() {
    static std::string conninfo;
    if (!conninfo.empty())
        return conninfo;
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto made = cluster->create_database();
    db::io::connection c(made);
    db::io::init(c, "english");
    std::deque<std::string> sources;
    std::deque<compass::org::types::tables> tables;
    std::vector<db::types::corpus_document> documents;
    for (auto text :
         {page("LAMP", "knowledge", "The lighthouse", "",
               "A page.\n\n* The lamp\n\nThe lighthouse lamp burns colza oil, which the keeper "
               "trims and fills each evening before dusk falls on the rock."),
          page("REPAIR", "story", "Repair the lighthouse", "",
               "A story.\n\n* Plan\n\nThe lighthouse lamp will burn paraffin once the ZEPHYR-9 "
               "burner is fitted, which the team decided this winter and tells nobody.")}) {
        auto& source = sources.emplace_back(std::move(text));
        auto& t = tables.emplace_back();
        compass::ingest::org::parse(source, t);
        documents.push_back(db::ops::extract(compass::store::ops::blob_id_of(source), source,
                                             compass::org::types::view(t)));
    }
    db::types::environment e;
    e.name = "main";
    e.root = "/work/main";
    const std::vector<db::types::placement> placed{{"doc/lamp.org", documents[0].hash},
                                                   {"doc/agile/repair.org", documents[1].hash}};
    db::io::write_environment(c, e, documents, placed);
    conninfo = std::move(made);
    return conninfo;
}

struct asking final {
    explicit asking(const types::agent_settings& model)
        : pool(lighthouse())
        , s(settings(model), pool) {
        s.add_agent_routes(router);
    }

    static types::settings settings(const types::agent_settings& model) {
        types::settings out;
        out.views = ops::default_views();
        out.agent = model;
        return out;
    }

    domain::http_response get(const std::string& target, const std::string& view) {
        return answer(s, router, target, view);
    }

    std::string events_text(const std::string& target, const std::string& view) {
        const auto response = get(target, view);
        REQUIRE(response.status == domain::http_status::ok);
        REQUIRE(response.body_awaitable);
        std::string out;
        for (const auto& e : compass::http::tests::drain(*response.body_awaitable, 4096))
            out += e.name + " " + e.data + "\n";
        return out;
    }

    app::connection_pool pool;
    app::service s;
    net::router router;
};

/// The value of the JSON member that follows @p key in @p body, up to the next quote.
std::string member_after(const std::string& body, const std::string& key) {
    const auto at = body.find(key);
    if (at == std::string::npos)
        return {};
    const auto from = at + key.size();
    return body.substr(from, body.find('"', from) - from);
}

/// How many links of doc/img.org after file:pic.png come file:escape.png and id:IMG.
constexpr int escape_after_pic = 3;
constexpr int id_link_after_pic = 5;

struct pictures final {
    std::string conninfo;
    std::filesystem::path scratch;
    std::filesystem::path root;

    pictures() = default;
    pictures(const pictures&) = delete;
    pictures& operator=(const pictures&) = delete;
    ~pictures() {
        std::error_code ignored;
        std::filesystem::remove_all(scratch, ignored);
    }
};

const pictures& pictured() {
    static std::unique_ptr<pictures> made;
    if (made)
        return *made;
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    auto out = std::make_unique<pictures>();
    out->conninfo = cluster->create_database();
    out->scratch = std::filesystem::temp_directory_path() /
        ("compass.http.tests.pictures." +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto& scratch = out->scratch;
    out->root = scratch / "checkout";
    std::filesystem::create_directories(out->root / "doc");
    std::filesystem::create_directories(out->root / "assets");
    std::ofstream(out->root / "doc/pic.png", std::ios::binary) << "\x89PNG\r\n\x1a\n";
    std::ofstream(out->root / "assets/logo.svg") << "<svg xmlns=\"http://www.w3.org/2000/svg\"/>";
    std::ofstream(scratch / "secret.png", std::ios::binary) << "secret";
    std::filesystem::create_directories(out->root / ".git/compass");
    std::ofstream(out->root / ".git/compass/local.org") << "#+title: local settings";
    std::ofstream(out->root / ".git/inside.png", std::ios::binary) << "\x89PNG\r\n\x1a\n";
    std::ofstream(out->root / "notes.txt") << "not an image";
    const auto link = [&](const std::filesystem::path& to, const std::string& at) {
        std::error_code ec;
        std::filesystem::create_symlink(to, out->root / at, ec);
        REQUIRE_FALSE(ec);
    };
    link(scratch / "secret.png", "doc/escape.png");
    link("../.git/compass/local.org", "doc/settings.png");
    link("../.git/inside.png", "doc/git.png");
    link("../notes.txt", "doc/named.png");
    const auto sized = [&](const std::string& at, std::uintmax_t bytes) {
        std::ofstream(out->root / at, std::ios::binary) << "\x89PNG\r\n\x1a\n";
        std::filesystem::resize_file(out->root / at, bytes);
    };
    sized("doc/limit.png", query::max_image_bytes);
    sized("doc/over.png", query::max_image_bytes + 1);

    db::io::connection c(out->conninfo);
    db::io::init(c, "english");
    std::deque<std::string> sources;
    std::deque<compass::org::types::tables> tables;
    std::vector<db::types::corpus_document> documents;
    const auto add = [&](std::string text) {
        auto& s = sources.emplace_back(std::move(text));
        auto& t = tables.emplace_back();
        compass::ingest::org::parse(s, t);
        documents.push_back(db::ops::extract(compass::store::ops::blob_id_of(s), s,
                                             compass::org::types::view(t)));
    };
    add(page("IMG", "knowledge", "Pictures", "user",
             "[[file:pic.png]] and [[proj:assets/logo.svg]], [[file:missing.png]], "
             "[[file:escape.png]] and [[file:../../outside.png]], all in "
             "[[id:IMG][this page]]. [[file:settings.png]], [[file:git.png]], "
             "[[file:limit.png]] and [[file:over.png]]. [[file:named.png]]."
             "\n\n* First\n\n* First"));
    add(page("HIDDEN", "knowledge", "Hidden", "", "[[file:pic.png]]"));
    add(page("IMG/2 é", "knowledge", "Slashed", "user", "[[file:pic.png]]"));
    db::types::environment e;
    e.name = "pics";
    e.root = out->root.string();
    const std::vector<db::types::placement> placed{{"doc/img.org", documents[0].hash},
                                                   {"doc/hidden.org", documents[1].hash},
                                                   {"doc/slashed.org", documents[2].hash}};
    db::io::write_environment(c, e, documents, placed);
    made = std::move(out);
    return *made;
}

}

TEST_CASE("documents lists the pages the view sees, filtered and paged", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto team = r.get("/v1/main/documents");
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring("\"total\":7"));
    CHECK_THAT(team.body, ContainsSubstring("Tune the index"));

    const auto pub = r.get("/v1/main/documents", "public");
    CHECK_THAT(pub.body, ContainsSubstring("\"total\":4"));
    CHECK_THAT(pub.body, ContainsSubstring("Publish the guide"));
    CHECK(pub.body.find("Tune the index") == std::string::npos);

    const auto stories = r.get("/v1/main/documents?type=story&limit=1&offset=1");
    CHECK_THAT(stories.body, ContainsSubstring("\"total\":2"));
    CHECK_THAT(stories.body, ContainsSubstring("Tune the index"));
    CHECK(stories.body.find("Publish the guide") == std::string::npos);

    const auto past = r.get("/v1/main/documents?type=story&offset=10");
    CHECK_THAT(past.body, ContainsSubstring("\"total\":2"));
    CHECK_THAT(past.body, ContainsSubstring("\"documents\":[]"));
}

TEST_CASE("documents carries a Status field's value only when the request names "
          "it, and only for a name it can read", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto owner = r.get("/v1/main/documents?type=sprint&owner_field=Owner");
    CHECK_THAT(owner.body, ContainsSubstring("\"owner\":\"brave_hopper\""));
    CHECK_THAT(owner.body, ContainsSubstring("\"state\":\"STARTED\""));

    const auto none = r.get("/v1/main/documents?type=sprint");
    CHECK_THAT(none.body, ContainsSubstring("\"owner\":\"\""));

    const auto unsafe = r.get("/v1/main/documents?type=sprint&owner_field=Owner%29");
    CHECK_THAT(unsafe.body, ContainsSubstring("\"owner\":\"\""));

    const auto found = r.get(
        "/v1/main/documents?type=sprint&found_by_field=Found%20by");
    CHECK_THAT(found.body, ContainsSubstring("\"found_by\":\"solid_dirac\""));

    const auto answered = r.get(
        "/v1/main/documents?type=sprint&answered_heading=Status");
    CHECK_THAT(answered.body, ContainsSubstring("\"answered\":true"));

    const auto silent = r.get(
        "/v1/main/documents?type=sprint&answered_heading=Nowhere");
    CHECK_THAT(silent.body, ContainsSubstring("\"answered\":false"));
}

TEST_CASE("document answers a page's org source, never HTML, and only in a view that "
          "sees it", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto org = r.get("/v1/main/documents/GUIDE", "public");
    REQUIRE(org.status == domain::http_status::ok);
    CHECK_THAT(org.body, ContainsSubstring("[[id:STORY-PUB][the published story]]"));
    CHECK(org.body.find("\"format\"") == std::string::npos);
    CHECK(org.body.find("<a ") == std::string::npos);

    for (const auto format : {"html", "org"}) {
        const auto refused = r.get(std::string("/v1/main/documents/GUIDE?format=") + format);
        CHECK(refused.status == domain::http_status::bad_request);
        CHECK_THAT(refused.body, ContainsSubstring("format"));
    }

    const auto hidden = r.get("/v1/main/documents/STORY-1", "public");
    CHECK(hidden.status == domain::http_status::not_found);
    CHECK(r.get("/v1/main/documents/NONE").status == domain::http_status::not_found);
}

TEST_CASE("document answers each heading's stored anchor and each link resolved inside "
          "the view", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto pub = r.get("/v1/main/documents/GUIDE", "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK_THAT(pub.body, ContainsSubstring("\"anchors\":[\"usage\"]"));
    CHECK_THAT(pub.body, ContainsSubstring(
        R"({"written":"id:STORY-PUB","target":{"org_id":"STORY-PUB","anchor":"","title":"Publish the guide"}})"));
    CHECK_THAT(pub.body, ContainsSubstring(
        R"({"written":"id:PLAN-PUB","target":{"org_id":"STORY-PUB","anchor":"PLAN-PUB","title":"Publish the guide"}})"));
    CHECK_THAT(pub.body, ContainsSubstring(R"({"written":"id:STORY-1","target":null})"));
    CHECK_THAT(pub.body, ContainsSubstring(
        R"({"written":"file:p12.org","target":{"org_id":"SC-PUB","anchor":"")"));
    CHECK_THAT(pub.body, ContainsSubstring(R"({"written":"file:p14.org","target":null})"));
    CHECK(pub.body.find("Tune the index") == std::string::npos);

    const auto team = r.get("/v1/main/documents/GUIDE");
    CHECK_THAT(team.body, ContainsSubstring(
        R"({"written":"id:STORY-1","target":{"org_id":"STORY-1","anchor":"","title":"Tune the index"}})"));
    CHECK_THAT(team.body, ContainsSubstring(
        R"({"written":"file:p14.org","target":{"org_id":"SC-HID","anchor":"")"));

    const auto story = r.get("/v1/main/documents/STORY-PUB", "public");
    CHECK_THAT(story.body, ContainsSubstring("\"anchors\":[\"PLAN-PUB\"]"));
}

TEST_CASE("document gives each image an address only when the checkout holds it inside "
          "the root, and the address reads it only in a view that sees the document",
          "[serve][query]") {
    const auto& data = pictured();
    reads r(corpus{data.conninfo});
    const auto doc = r.get("/v1/pics/documents/IMG", "public");
    REQUIRE(doc.status == domain::http_status::ok);
    CHECK_THAT(doc.body, ContainsSubstring("\"anchors\":[\"first\",\"first-2\"]"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:missing.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:escape.png","address":null})"));
    CHECK_THAT(doc.body,
               ContainsSubstring(R"({"written":"file:../../outside.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:settings.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:git.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:over.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(R"({"written":"file:named.png","address":null})"));
    CHECK_THAT(doc.body, ContainsSubstring(
        R"({"written":"id:IMG","target":{"org_id":"IMG","anchor":"","title":"Pictures"}})"));

    const auto pic = member_after(doc.body, R"("written":"file:pic.png","address":")");
    REQUIRE_THAT(pic, Catch::Matchers::StartsWith("/v1/pics/documents/IMG/images/"));
    const auto read = r.get(pic, "public");
    REQUIRE(read.status == domain::http_status::ok);
    CHECK_THAT(read.body, ContainsSubstring(R"("media_type":"image/png")"));
    CHECK_THAT(read.body, ContainsSubstring(R"("bytes":"iVBORw0KGgo=")"));

    const auto logo = member_after(doc.body, R"("written":"proj:assets/logo.svg","address":")");
    REQUIRE_FALSE(logo.empty());
    CHECK_THAT(r.get(logo, "public").body, ContainsSubstring(R"("media_type":"image/svg+xml")"));

    const auto link = pic.substr(pic.rfind('/') + 1);
    const auto escape = std::to_string(std::stoi(link) + escape_after_pic);
    CHECK(r.get("/v1/pics/documents/IMG/images/" + escape, "public").status ==
          domain::http_status::not_found);
    const auto by_id = std::to_string(std::stoi(link) + id_link_after_pic);
    CHECK(r.get("/v1/pics/documents/IMG/images/" + by_id, "public").status ==
          domain::http_status::not_found);
    CHECK(r.get("/v1/pics/documents/IMG/images/99", "public").status ==
          domain::http_status::not_found);

    const auto settings = std::to_string(std::stoi(link) + id_link_after_pic + 1);
    CHECK(r.get("/v1/pics/documents/IMG/images/" + settings, "public").status ==
          domain::http_status::not_found);
    const auto git = std::to_string(std::stoi(link) + id_link_after_pic + 2);
    CHECK(r.get("/v1/pics/documents/IMG/images/" + git, "public").status ==
          domain::http_status::not_found);
    const auto named = std::to_string(std::stoi(link) + id_link_after_pic + 5);
    CHECK(r.get("/v1/pics/documents/IMG/images/" + named, "public").status ==
          domain::http_status::not_found);

    const auto hidden = r.get("/v1/pics/documents/HIDDEN");
    const auto hidden_pic = member_after(hidden.body, R"("written":"file:pic.png","address":")");
    REQUIRE_FALSE(hidden_pic.empty());
    CHECK(r.get(hidden_pic).status == domain::http_status::ok);
    CHECK(r.get(hidden_pic, "public").status == domain::http_status::not_found);
}

TEST_CASE("an image address reads a file of the largest size and encodes the environment "
          "and the :ID:", "[serve][query]") {
    const auto& data = pictured();
    reads r(corpus{data.conninfo});
    const auto doc = r.get("/v1/pics/documents/IMG", "public");
    const auto limit = member_after(doc.body, R"("written":"file:limit.png","address":")");
    REQUIRE_FALSE(limit.empty());
    const auto read = r.get(limit, "public");
    REQUIRE(read.status == domain::http_status::ok);
    CHECK(read.body.size() > query::max_image_bytes / 3 * 4);
    const auto at = std::stoi(limit.substr(limit.rfind('/') + 1));
    CHECK(r.get("/v1/pics/documents/IMG/images/" + std::to_string(at + 1), "public").status ==
          domain::http_status::not_found);

    const auto slashed = r.get("/v1/pics/documents/IMG%2F2%20%C3%A9", "public");
    REQUIRE(slashed.status == domain::http_status::ok);
    const auto pic = member_after(slashed.body, R"("written":"file:pic.png","address":")");
    REQUIRE_THAT(pic, Catch::Matchers::StartsWith("/v1/pics/documents/IMG%2F2%20%C3%A9/images/"));
    CHECK(r.get(pic, "public").status == domain::http_status::ok);
}

TEST_CASE("backlinks lists the pages that link to a document, as the view sees them",
          "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto team = r.get("/v1/main/documents/STORY-1/backlinks");
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring("The guide"));
    CHECK_THAT(team.body, ContainsSubstring("the index"));

    CHECK(r.get("/v1/main/documents/STORY-1/backlinks", "public").status ==
          domain::http_status::not_found);
    const auto pub = r.get("/v1/main/documents/STORY-PUB/backlinks", "public");
    CHECK_THAT(pub.body, ContainsSubstring("the published story"));
    CHECK_THAT(pub.body, ContainsSubstring("SC-PUB"));
    CHECK(pub.body.find("SC-HID") == std::string::npos);
    CHECK_THAT(r.get("/v1/main/documents/STORY-PUB/backlinks").body,
               ContainsSubstring("SC-HID"));
}

TEST_CASE("backlinks gives each link its heading path and the paragraph that holds it",
          "[serve][query]") {
    reads r(linked());
    const auto team = r.get("/v1/main/documents/TARGET/backlinks");
    REQUIRE(team.status == domain::http_status::ok);
    INFO(team.body);
    const auto count = [&](const std::string& needle) {
        std::size_t n = 0;
        for (auto at = team.body.find(needle); at != std::string::npos;
             at = team.body.find(needle, at + 1))
            ++n;
        return n;
    };
    CHECK(count("\"document\":") == 11);
    CHECK(count("\"excerpt\":\"Before any heading, [[id:TARGET][the top]].\"") == 1);
    CHECK(count("\"headings\":[]") == 2);
    CHECK(count("\"headings\":[{\"title\":\"Outer\",\"anchor\":\"outer\"},"
                "{\"title\":\"Inner\",\"anchor\":\"outer-inner\"},"
                "{\"title\":\"Deep\",\"anchor\":\"outer-inner-deep\"}]") == 2);
    CHECK(count("\"excerpt\":\"First [[id:TARGET][one]] then\\nagain [[id:TARGET][two]] "
                "in one paragraph.\"") == 2);
    CHECK(count("\"excerpt\":\"| Cell | [[id:TARGET][in a cell]] |\"") == 1);
    CHECK(count("\"excerpt\":\"an item with [[id:TARGET][in a list]]\"") == 1);
    CHECK(count("\"headings\":[{\"title\":\"Tables and lists\",\"anchor\":\"tables-and-lists\"}]") == 3);

    const auto excerpt_holding = [&](const std::string& link) {
        const auto at = team.body.find(link);
        REQUIRE(at != std::string::npos);
        const auto begin = team.body.rfind("\"excerpt\":\"", at) + 11;
        return team.body.substr(begin, team.body.find('"', at) - begin);
    };
    const auto excerpt = excerpt_holding("[[id:TARGET][in the middle]]");
    INFO(excerpt);
    CHECK(excerpt.starts_with("… "));
    CHECK(excerpt.ends_with(" …"));
    CHECK(excerpt.size() > 500);
    CHECK(excerpt.size() <= 620);
    CHECK(excerpt.find("[[id:OTHER]") == std::string::npos);
    CHECK(excerpt.find("Start") == std::string::npos);

    CHECK(count("\"excerpt\":\"A heading with [[id:TARGET][a heading link]]\"") == 1);
    CHECK(count("\"excerpt\":\"About [[id:TARGET][a caption]].\"") == 1);
    CHECK(count("in a drawer") == 0);
    CHECK(count("in a block") == 0);

    const auto wide = excerpt_holding("[[id:TARGET][in a wide cell]]");
    CHECK(wide.starts_with("| … "));
    CHECK(wide.ends_with(" … |"));

    const auto accented = excerpt_holding("[[id:TARGET][among accents]]");
    INFO(accented);
    CHECK(accented.starts_with("… "));
    CHECK(accented.ends_with(" …"));
    CHECK(valid_utf8(accented));

    CHECK(count("\"text\":\"second\",\"headings\":[],\"excerpt\":\"\"") == 1);

    const auto pub = r.get("/v1/main/documents/TARGET/backlinks", "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK(pub.body.find("The linker") == std::string::npos);
    CHECK(pub.body.find("excerpt\":\"First") == std::string::npos);
}

TEST_CASE("environments lists the environments the view sees a page of, counting "
          "only those pages, and names no checkout or commit", "[serve][query]") {
    const auto& data = seeded();
    reads r(data, {{"team", "all"}, {"public", "audience: user"}, {"none", "type: nothing"}});
    const auto e = r.get("/v1/environments");
    REQUIRE(e.status == domain::http_status::ok);
    CHECK_THAT(e.body, ContainsSubstring("{\"name\":\"main\",\"kind\":\"worktree\""));
    CHECK_THAT(e.body, ContainsSubstring("\"name\":\"other\""));
    CHECK_THAT(e.body, ContainsSubstring("\"documents\":7"));
    CHECK(e.body.find("/work/") == std::string::npos);
    CHECK(e.body.find("root") == std::string::npos);
    CHECK(e.body.find("head") == std::string::npos);
    const auto pub = r.get("/v1/environments", "public");
    CHECK_THAT(pub.body, ContainsSubstring("\"documents\":4"));
    CHECK(pub.body.find("\"documents\":7") == std::string::npos);
    CHECK(r.get("/v1/environments", "none").body == "{\"environments\":[]}");
    CHECK(r.get("/v1/nowhere/documents").status == domain::http_status::not_found);
    CHECK_THAT(r.get("/v1/nowhere/documents").body,
               ContainsSubstring("The database holds no environment named nowhere."));
}

TEST_CASE("run answers a run and its steps only to a view that sees its scenario",
          "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto team_run = "/v1/main/runs/" + std::to_string(data.team_run);
    const auto team = r.get(team_run);
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring("\"scenario_id\":\"SC-1\""));
    CHECK_THAT(team.body, ContainsSubstring("\"title\":\"Log in\""));
    CHECK_THAT(team.body, ContainsSubstring("\"title\":\"Open\""));

    CHECK(r.get(team_run, "public").status == domain::http_status::not_found);
    const auto pub = r.get("/v1/main/runs/" + std::to_string(data.public_run), "public");
    CHECK(pub.status == domain::http_status::ok);
    CHECK(r.get("/v1/main/runs/999999").status == domain::http_status::not_found);
    CHECK(r.get("/v1/other/runs/" + std::to_string(data.team_run)).status ==
          domain::http_status::not_found);
}

TEST_CASE("notes answers a campaign's notes to a view that sees its story, but a "
          "note on a scenario the view does not see", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto public_notes =
        "/v1/main/campaigns/" + std::to_string(data.public_campaign) + "/notes";
    const auto team = r.get(public_notes);
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring("The guide has a typo."));
    CHECK_THAT(team.body, ContainsSubstring("The index is slow."));

    const auto pub = r.get(public_notes, "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK_THAT(pub.body, ContainsSubstring("The guide has a typo."));
    CHECK(pub.body.find("The index is slow.") == std::string::npos);

    const auto team_notes =
        "/v1/main/campaigns/" + std::to_string(data.team_campaign) + "/notes";
    CHECK_THAT(r.get(team_notes).body, ContainsSubstring("The index is stale."));
    CHECK(r.get(team_notes, "public").status == domain::http_status::not_found);
    CHECK(r.get("/v1/other/campaigns/" + std::to_string(data.team_campaign) + "/notes")
              .status == domain::http_status::not_found);
}

TEST_CASE("a view's conditions are literals, split at semicolons, and tag matches a "
          "filetag", "[serve][query]") {
    const auto& data = seeded();
    reads r(data, {{"sly", "type: story' OR 'a' = 'a"},
                   {"two", "type: story; audience: user"},
                   {"tagged", "tag: howto other"}});
    const auto sly = r.get("/v1/main/documents", "sly");
    REQUIRE(sly.status == domain::http_status::ok);
    CHECK_THAT(sly.body, ContainsSubstring("\"total\":0"));
    const auto two = r.get("/v1/main/documents", "two");
    CHECK_THAT(two.body, ContainsSubstring("\"total\":1"));
    CHECK_THAT(two.body, ContainsSubstring("Publish the guide"));
    const auto tagged = r.get("/v1/main/documents", "tagged");
    CHECK_THAT(tagged.body, ContainsSubstring("\"total\":1"));
    CHECK_THAT(tagged.body, ContainsSubstring("The guide"));
}

TEST_CASE("search, facets and testing answer only what the view sees", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto team = r.get("/v1/main/search?q=index");
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring("STORY-1"));
    const auto pub = r.get("/v1/main/search?q=index", "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK(pub.body.find("STORY-1") == std::string::npos);

    CHECK_THAT(r.get("/v1/main/facets").body, ContainsSubstring("\"documents\":7"));
    CHECK_THAT(r.get("/v1/main/facets", "public").body, ContainsSubstring("\"documents\":4"));

    const auto testing = r.get("/v1/main/testing", "public");
    REQUIRE(testing.status == domain::http_status::ok);
    CHECK_THAT(testing.body, ContainsSubstring("SC-PUB"));
    CHECK(testing.body.find("SC-1") == std::string::npos);
    CHECK(testing.body.find("SC-HID") == std::string::npos);
    const auto all_testing = r.get("/v1/main/testing");
    CHECK_THAT(all_testing.body, ContainsSubstring("SC-HID"));
    CHECK_THAT(all_testing.body, ContainsSubstring("SC-1"));

    const auto sprint = r.get("/v1/main/sprint", "public");
    REQUIRE(sprint.status == domain::http_status::ok);
    CHECK_THAT(sprint.body, ContainsSubstring("Publish the guide"));
    CHECK(sprint.body.find("Tune the index") == std::string::npos);
    CHECK_THAT(r.get("/v1/main/sprint").body, ContainsSubstring("Tune the index"));
}

TEST_CASE("work item answers a story with its sprint only in a view that sees it, and "
          "backlog answers its four buckets", "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto pub = r.get("/v1/main/work_items/STORY-PUB", "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK_THAT(pub.body, ContainsSubstring(R"("sprint":{"org_id":"SPRINT-1")"));
    CHECK_THAT(pub.body, ContainsSubstring(R"("story":{"story":{"org_id":"STORY-PUB")"));
    CHECK(r.get("/v1/main/work_items/STORY-1", "public").status ==
          domain::http_status::not_found);
    CHECK(r.get("/v1/main/work_items/STORY-1").status == domain::http_status::ok);
    CHECK(r.get("/v1/main/work_items/SPRINT-1").status == domain::http_status::not_found);
    CHECK(r.get("/v1/nowhere/work_items/STORY-1").status == domain::http_status::not_found);

    const auto backlog = r.get("/v1/main/backlog");
    REQUIRE(backlog.status == domain::http_status::ok);
    CHECK_THAT(backlog.body,
               ContainsSubstring(R"({"buckets":[{"name":"inbox","items":[]},{"name":"next",)"));
}

/// How many times @p part occurs in @p body.
std::size_t occurrences(const std::string& body, std::string_view part) {
    std::size_t n = 0;
    for (auto at = body.find(part); at != std::string::npos; at = body.find(part, at + 1))
        ++n;
    return n;
}

TEST_CASE("the link graph answers the view's documents, the links among them and where "
          "the layout put each",
          "[serve][query][graph]") {
    const auto& data = seeded();
    reads r(data);
    const auto pub = r.get("/v1/main/graph", "public");
    REQUIRE(pub.status == domain::http_status::ok);
    CHECK(occurrences(pub.body, R"({"id":")") == 4);
    CHECK_THAT(pub.body, ContainsSubstring(R"({"nodes":[{"id":"STORY-PUB","title":"Publish the guide","type":"story",)"));
    CHECK_THAT(pub.body, ContainsSubstring(R"({"id":"SPRINT-1","title":"Sprint 1","type":"sprint","state":"STARTED",)"));
    CHECK_THAT(pub.body, ContainsSubstring(R"("tags":["howto"],"path":"doc/p15.org",)"));
    CHECK(pub.body.find("STORY-1") == std::string::npos);
    CHECK(pub.body.find("SC-HID") == std::string::npos);
    CHECK_THAT(pub.body,
               ContainsSubstring(R"("edges":[{"source":0,"target":3,"links":1},)"
                                 R"({"source":1,"target":0,"links":1},)"
                                 R"({"source":2,"target":0,"links":2}],)"));
    CHECK(occurrences(pub.body, R"("x":)") == 4);
    CHECK(occurrences(pub.body, R"("y":)") == 4);
    CHECK(pub.body.find(R"("x":null)") == std::string::npos);
    CHECK(pub.body.find(R"("y":null)") == std::string::npos);
    CHECK_THAT(pub.body, ContainsSubstring(R"(],"total":4,"truncated":false,"layout":null})"));

    const auto team = r.get("/v1/main/graph");
    REQUIRE(team.status == domain::http_status::ok);
    CHECK_THAT(team.body, ContainsSubstring(R"(],"total":7,"truncated":false,"layout":{"iterations":)"));
    CHECK_THAT(team.body, ContainsSubstring(R"("settled":true,"laid_out_at":"20)"));
    CHECK(occurrences(team.body, R"({"id":")") == 7);
    CHECK(occurrences(team.body, R"("x":)") == 7);
    CHECK(team.body.find(R"("x":null)") == std::string::npos);
    CHECK(occurrences(team.body, R"({"source":)") == 7);

    const auto never = r.get("/v1/other/graph");
    REQUIRE(never.status == domain::http_status::ok);
    CHECK(occurrences(never.body, R"({"id":")") == 7);
    CHECK(occurrences(never.body, R"("x":null,"y":null})") == 7);
    CHECK_THAT(never.body, ContainsSubstring(R"("layout":null})"));

    const auto nowhere = r.get("/v1/nowhere/graph");
    CHECK(nowhere.status == domain::http_status::not_found);
    CHECK_THAT(nowhere.body, ContainsSubstring("unknown_environment"));
}

TEST_CASE("the guide's link to a story the view hides is a broken link in that view, and none "
          "in a view that sees the story",
          "[serve][query][graph]") {
    const auto& data = seeded();
    reads r(data);
    const auto guide = [&](const std::string& view) {
        const auto answer = r.get("/v1/main/graph", view);
        REQUIRE(answer.status == domain::http_status::ok);
        return member_after(answer.body, R"("path":"doc/p15.org","broken_links":)");
    };
    CHECK(guide("public").starts_with("1,"));
    CHECK(guide("team").starts_with("0,"));
}

TEST_CASE("a local graph answers the documents within the hops asked for, and refuses a "
          "document the view lacks",
          "[serve][query][graph]") {
    const auto& data = seeded();
    reads r(data);
    const auto ids = [&](const std::string& target, const std::string& view = "team") {
        const auto answer = r.get(target, view);
        REQUIRE(answer.status == domain::http_status::ok);
        std::vector<std::string> out;
        const std::string key = R"({"id":")";
        for (auto at = answer.body.find(key); at != std::string::npos;
             at = answer.body.find(key, at + 1))
            out.push_back(member_after(answer.body.substr(at), key));
        return out;
    };
    using names = std::vector<std::string>;
    CHECK(ids("/v1/main/graph?around=SPRINT-1") == names{"STORY-PUB", "STORY-1", "SPRINT-1"});
    CHECK(ids("/v1/main/graph?around=SPRINT-1&hops=1") ==
          names{"STORY-PUB", "STORY-1", "SPRINT-1"});
    CHECK(ids("/v1/main/graph?around=SPRINT-1&hops=2") ==
          names{"STORY-PUB", "STORY-1", "SC-PUB", "SC-1", "SC-HID", "GUIDE", "SPRINT-1"});
    CHECK(ids("/v1/main/graph?around=SC-1&hops=2") == names{"STORY-1", "SC-1", "GUIDE", "SPRINT-1"});
    CHECK(ids("/v1/main/graph?around=SPRINT-1", "public") == names{"STORY-PUB", "SPRINT-1"});

    const auto local = r.get("/v1/main/graph?around=SPRINT-1", "public");
    CHECK_THAT(local.body, ContainsSubstring(R"("edges":[{"source":0,"target":1,"links":1}],)"));
    CHECK(local.body.find(R"("x":null)") == std::string::npos);

    const auto hidden = r.get("/v1/main/graph?around=STORY-1", "public");
    CHECK(hidden.status == domain::http_status::not_found);
    CHECK_THAT(hidden.body, ContainsSubstring("not_found"));
    CHECK(r.get("/v1/main/graph?around=STORY-1").status == domain::http_status::ok);
    CHECK(r.get("/v1/main/graph?around=NOWHERE").status == domain::http_status::not_found);

    for (const auto* hops : {"0", "5", "-1"}) {
        const auto refused = r.get(std::string("/v1/main/graph?around=SPRINT-1&hops=") + hops);
        CHECK(refused.status == domain::http_status::bad_request);
        CHECK_THAT(refused.body, ContainsSubstring("invalid"));
    }
    CHECK(r.get("/v1/main/graph?around=SPRINT-1&hops=4").status == domain::http_status::ok);
}

TEST_CASE("the link graph answers at most the limit asked for, the best linked first, and "
          "says what it left out",
          "[serve][query][graph]") {
    const auto& data = seeded();
    reads r(data);
    const auto few = r.get("/v1/main/graph?limit=2");
    REQUIRE(few.status == domain::http_status::ok);
    CHECK(occurrences(few.body, R"({"id":")") == 2);
    CHECK_THAT(few.body, ContainsSubstring(R"("total":7,"truncated":true,)"));

    const auto around = r.get("/v1/main/graph?around=SC-HID&hops=2&limit=1");
    REQUIRE(around.status == domain::http_status::ok);
    CHECK_THAT(around.body, ContainsSubstring(R"({"nodes":[{"id":"SC-HID",)"));
    CHECK_THAT(around.body, ContainsSubstring(R"("edges":[],)"));
    CHECK_THAT(around.body, ContainsSubstring(R"("truncated":true,)"));

    for (const auto* limit : {"0", "20001"}) {
        const auto refused = r.get(std::string("/v1/main/graph?limit=") + limit);
        CHECK(refused.status == domain::http_status::bad_request);
        CHECK_THAT(refused.body, ContainsSubstring("limit is"));
    }
    CHECK(r.get("/v1/main/graph?limit=20000").status == domain::http_status::ok);
}

TEST_CASE("sprint charts answer the sprint's series inside the view, and refuse a sprint "
          "or an environment there is not",
          "[serve][query]") {
    const auto& data = seeded();
    reads r(data);
    const auto charts = r.get("/v1/main/sprint/charts?sprint=SPRINT-1", "public");
    REQUIRE(charts.status == domain::http_status::ok);
    CHECK_THAT(charts.body, ContainsSubstring(R"({"sprint":{"org_id":"SPRINT-1")"));
    CHECK_THAT(charts.body,
               ContainsSubstring(R"("velocity":[{"org_id":"SPRINT-1","title":"Sprint 1","done":0}])"));
    CHECK_THAT(charts.body, ContainsSubstring(
        R"("burnup":[],"scope":0,"per_day":[],"per_day_truncated":false,)"));
    CHECK_THAT(charts.body, ContainsSubstring(R"("by_state":[],"disagreements":[])"));

    const auto missing = r.get("/v1/main/sprint/charts?sprint=Sprint%209");
    CHECK(missing.status == domain::http_status::not_found);
    CHECK_THAT(missing.body, ContainsSubstring("unknown_sprint"));
    CHECK(r.get("/v1/nowhere/sprint/charts").status == domain::http_status::not_found);
}

TEST_CASE("sprint charts say the days stop short of a sprint longer than 366 days",
          "[serve][query]") {
    std::string why;
    auto* cluster = compass::testing::database::shared_cluster("compass.http.tests", why);
    if (cluster == nullptr)
        SKIP(why);
    corpus data;
    data.conninfo = cluster->create_database();
    db::io::connection c(data.conninfo);
    db::io::init(c, "english");
    const std::string text = page("SPRINT-L", "sprint", "Long", "",
        "This page documents a sprint.\n\n* Status\n\n| Field | Value |\n"
        "|-------+-------|\n| State | STARTED |",
        "#+created: 2026-11-01\n#+start_date: 1026-11-01\n");
    compass::org::types::tables t;
    compass::ingest::org::parse(text, t);
    const std::vector documents{db::ops::extract(compass::store::ops::blob_id_of(text), text,
                                                  compass::org::types::view(t))};
    db::types::environment e;
    e.name = "main";
    e.root = "/work/main";
    const std::vector<db::types::placement> placed{{"doc/sprint.org", documents[0].hash}};
    db::io::write_environment(c, e, documents, placed);

    reads r(data);
    const auto charts = r.get("/v1/main/sprint/charts");
    REQUIRE(charts.status == domain::http_status::ok);
    CHECK_THAT(charts.body, ContainsSubstring(R"("per_day_truncated":true,)"));
    std::size_t days = 0;
    for (auto at = charts.body.find(R"("future":)"); at != std::string::npos;
         at = charts.body.find(R"("future":)", at + 1))
        ++days;
    CHECK(days == 366);
}

TEST_CASE("the agent hands the model, and names to the caller, only sections of the "
          "caller's view",
          "[agent][serve][database]") {
    using compass::http::tests::llama_stub;
    llama_stub model(llama_stub::mode::ready, {"Colza oil [1]."});
    asking a(model.settings());
    const std::string question = "/v1/main/agent?q=What+does+the+lighthouse+lamp+burn%3F";

    const auto team = a.events_text(question, "team");
    CHECK_THAT(team, ContainsSubstring(R"("org_id":"REPAIR")"));
    CHECK_THAT(model.last_body(), ContainsSubstring("ZEPHYR-9"));
    CHECK_THAT(model.last_body(), ContainsSubstring("colza oil"));

    const auto knowledge = a.events_text(question, "knowledge");
    CHECK_THAT(knowledge, ContainsSubstring(R"("org_id":"LAMP")"));
    CHECK_THAT(knowledge, ContainsSubstring(R"("text":"Colza oil [1]."})"));
    CHECK_THAT(knowledge, ContainsSubstring(R"("cited":[1])"));
    for (const auto* hidden : {"REPAIR", "Repair the lighthouse", "ZEPHYR-9", "paraffin",
                               "repair.org"}) {
        INFO(hidden);
        CHECK(knowledge.find(hidden) == std::string::npos);
        CHECK(model.last_body().find(hidden) == std::string::npos);
    }
    CHECK_THAT(model.last_body(), ContainsSubstring("colza oil"));
}

TEST_CASE("the agent refuses an empty question, one longer than 500 characters and an "
          "environment the database does not hold",
          "[agent][serve][database]") {
    using compass::http::tests::llama_stub;
    llama_stub model(llama_stub::mode::ready, {"No."});
    asking a(model.settings());
    for (const auto* empty : {"/v1/main/agent?q=", "/v1/main/agent?q=%20%09", "/v1/main/agent"}) {
        INFO(empty);
        const auto refused = a.get(empty, "team");
        CHECK(refused.status == domain::http_status::bad_request);
        CHECK_THAT(refused.body, ContainsSubstring(R"("code":"invalid")"));
    }
    const auto too_long = a.get("/v1/main/agent?q=" + std::string(501, 'a'), "team");
    CHECK(too_long.status == domain::http_status::bad_request);
    CHECK_THAT(too_long.body, ContainsSubstring("longer than 500 characters"));
    std::string accented;
    for (int i = 0; i < 500; ++i)
        accented += "%C3%A9";
    CHECK(a.get("/v1/main/agent?q=" + accented, "team").status == domain::http_status::ok);
    CHECK(a.get("/v1/main/agent?q=" + accented + "a", "team").status ==
          domain::http_status::bad_request);

    for (const auto* question : {"lighthouse+lamp", "how+do+i"}) {
        INFO(question);
        const auto nowhere = a.get(std::string("/v1/nowhere/agent?q=") + question, "team");
        CHECK(nowhere.status == domain::http_status::not_found);
        CHECK_THAT(nowhere.body, ContainsSubstring(R"("code":"unknown_environment")"));
    }
}

TEST_CASE("the agent answers four questions at once and refuses a fifth as busy until "
          "one ends",
          "[agent][serve][database]") {
    using compass::http::tests::llama_stub;
    llama_stub model(llama_stub::mode::ready, {"No."});
    asking a(model.settings());
    const std::string question = "/v1/main/agent?q=lighthouse";
    std::vector<domain::http_response> open;
    for (int i = 0; i < 4; ++i)
        open.push_back(a.get(question, "team"));
    const auto fifth = a.get(question, "team");
    CHECK(fifth.status == domain::http_status::service_unavailable);
    CHECK_THAT(fifth.body, ContainsSubstring(R"("code":"busy")"));
    CHECK(a.get("/v1/nowhere/agent?q=lighthouse", "team").status ==
          domain::http_status::service_unavailable);
    open.pop_back();
    CHECK(a.get("/v1/nowhere/agent?q=lighthouse", "team").status ==
          domain::http_status::not_found);
    CHECK(a.get(question, "team").status == domain::http_status::ok);
}

TEST_CASE("only a caller who runs the service is told where llama-server is and how to "
          "start it",
          "[agent][serve][database]") {
    types::agent_settings nobody;
    nobody.host = "127.0.0.1";
    nobody.port = 1;
    nobody.model = "/secret/models/qwen.gguf";
    asking a(nobody);
    const auto team = a.get("/v1/agent", "team");
    CHECK_THAT(team.body, ContainsSubstring(R"("health":"not_running")"));
    CHECK_THAT(team.body, ContainsSubstring(R"("server":"127.0.0.1:1")"));
    CHECK_THAT(team.body, ContainsSubstring("llama-server --model /secret/models/qwen.gguf"));

    const auto knowledge = a.get("/v1/agent", "knowledge");
    CHECK_THAT(knowledge.body, ContainsSubstring(R"("health":"not_running")"));
    CHECK_THAT(knowledge.body, ContainsSubstring(R"("model":"qwen.gguf")"));
    CHECK_THAT(knowledge.body,
               ContainsSubstring(
                   R"("server":"","context_tokens":65536,"health":"not_running","detail":"","start":"")"));
    CHECK(knowledge.body.find("/secret") == std::string::npos);
    CHECK(knowledge.body.find("127.0.0.1") == std::string::npos);

    const auto failure = a.events_text("/v1/main/agent?q=lighthouse", "knowledge");
    CHECK_THAT(failure, ContainsSubstring("The agent's model is not running."));
    CHECK(failure.find("/secret") == std::string::npos);
    CHECK(failure.find("127.0.0.1") == std::string::npos);
    CHECK_THAT(a.events_text("/v1/main/agent?q=lighthouse", "team"),
               ContainsSubstring("Start it with: llama-server --model /secret/models/qwen.gguf"));
}
