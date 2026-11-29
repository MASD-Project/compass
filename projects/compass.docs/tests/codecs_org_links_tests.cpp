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
#include "compass.docs/codecs/org_links.hpp"

#include <catch2/catch_test_macros.hpp>
#include "test_tree.hpp"

namespace {

using namespace compass::docs;
using tests::files;
using place = std::pair<std::string, std::uint32_t>;
using places = std::vector<place>;

}

TEST_CASE("a link whose raw target begins with a colon is reported on its "
    "line, as Emacs parses it", "[codecs][org_links]") {
    const files t{
        {"doc/a.org",
         "* Shell\n"
         "Run =grep '[[:space:]]*= on it.\n"
         "A [[id:ABC][fine link]] and [[file:x.org]] and [[*Shell]].\n"
         "Text [[:alpha:]] again.\n"
         "=[[:verbatim:]]= stays verbatim.\n"
         "#+begin_src sh\ngrep '[[:digit:]]'\n#+end_src\n"
         "Use =grep -E '^[[:space:]]*$'= and =x= [[:upper:]]\n"
         "Close =a [[:lower:]]=b= early.\n"
         "- item ~x [[:cntrl:]]~ fine\n"},
        {"build/b.org", "[[:space:]]\n"},
        {"doc/tmp/c.org", "[[:space:]]\n"},
        {"doc/d.txt", "[[:space:]]\n"}};
    const auto r = tests::run(codecs::org_links, t);
    CHECK(tests::places(r) == places{{"doc/a.org", 4}, {"doc/a.org", 9}});
    CHECK(tests::messages(r).front() == "link org cannot resolve: [[:alpha:]]");
}

TEST_CASE("a fuzzy or custom-id link its document does not resolve is "
    "reported on its line", "[codecs][org_links]") {
    const files t{
        {"doc/a.org",
         "* TODO Clean the platform :tag:\n"
         ":PROPERTIES:\n:CUSTOM_ID: platform\n:END:\n"
         "See [[Clean the platform]], [[*Clean   the\nplatform]] and "
         "[[#platform]].\n"
         "#+name: results\n| a |\n"
         "A <<anchor point>> and <<<radio>>>, then [[results]] and "
         "[[anchor point]].\n"
         "Mark it `[[nodiscard]]` in C++.\n"
         "Quoted ~[[nodiscard]]~ is no link.\n"
         "Run [[1]], [[#nowhere]] and [[*anchor point]].\n"
         "Typed [[id:ABC]], [[file:x.org]] and [[https://x.org][x]].\n"
         "Lines [[file:a.py::943][a.py:943]], [[file:a.py::main]].\n"},
        {"build/b.org", "[[nodiscard]]\n"}};
    const auto r = tests::run(codecs::org_links, t);
    CHECK(tests::places(r) == places{{"doc/a.org", 10}, {"doc/a.org", 12},
        {"doc/a.org", 12}, {"doc/a.org", 12}, {"doc/a.org", 14}});
    CHECK(tests::messages(r) == std::vector<std::string>{
        "link org export cannot resolve: [[nodiscard]]",
        "link org export cannot resolve: [[1]]",
        "link org export cannot resolve: [[#nowhere]]",
        "link org export cannot resolve: [[*anchor point]]",
        "link org export cannot resolve: [[file:a.py::943]]"});
}

TEST_CASE("a link resolves as org export folds it: a heading or target in "
    "any case, a name as written or in upper case, a heading without its "
    "statistics cookies, and no radio target", "[codecs][org_links]") {
    const files t{
        {"doc/a.org",
         "* Hello World\n"
         "* Sprint tasks [2/3]\n"
         "* Half [50%] done\n"
         "* a]b\n"
         "#+name: Tbl\n| a |\n\n"
         "#+name: TBL2\n| b |\n\n"
         "#+name: tbl3\n| c |\n\n"
         "<<Anchor Point>> and <<<radio>>>.\n"
         "[[hello world]] [[*HELLO world]] [[Sprint tasks]] [[*Half done]]\n"
         "[[a\\]b]] [[anchor point]] [[Tbl]] [[tbl2]]\n"
         "[[tbl]] [[radio]] [[TBL3]]\n"}};
    const auto r = tests::run(codecs::org_links, t);
    CHECK(tests::places(r) == places{{"doc/a.org", 17}, {"doc/a.org", 17},
        {"doc/a.org", 17}});
    CHECK(tests::messages(r) == std::vector<std::string>{
        "link org export cannot resolve: [[tbl]]",
        "link org export cannot resolve: [[radio]]",
        "link org export cannot resolve: [[TBL3]]"});
}

TEST_CASE("a link in a subtree export prunes is not read, and nothing in "
    "such a subtree resolves a link", "[codecs][org_links]") {
    const files t{
        {"doc/a.org",
         ":PROPERTIES:\n:CUSTOM_ID: top\n:END:\n"
         "* COMMENT Draft\n"
         "<<draft target>> [[nowhere]]\n"
         "** Inner draft\n"
         "[[nowhere either]]\n"
         "* Hidden :noexport:\n"
         ":PROPERTIES:\n:CUSTOM_ID: hidden\n:END:\n"
         "** Inner hidden\n"
         "[[nowhere at all]]\n"
         "* COMMENTARY\n"
         "[[draft target]] [[Inner draft]] [[Hidden]] [[Inner hidden]]\n"
         "[[#hidden]] [[#top]] [[COMMENTARY]]\n"}};
    const auto r = tests::run(codecs::org_links, t);
    CHECK(tests::places(r) == places{{"doc/a.org", 15}, {"doc/a.org", 15},
        {"doc/a.org", 15}, {"doc/a.org", 15}, {"doc/a.org", 16},
        {"doc/a.org", 16}});
    CHECK(tests::messages(r) == std::vector<std::string>{
        "link org export cannot resolve: [[draft target]]",
        "link org export cannot resolve: [[Inner draft]]",
        "link org export cannot resolve: [[Hidden]]",
        "link org export cannot resolve: [[Inner hidden]]",
        "link org export cannot resolve: [[#hidden]]",
        "link org export cannot resolve: [[#top]]"});
}

TEST_CASE("a document that includes another is not held to resolve its "
    "fuzzy links, which the included text may", "[codecs][org_links]") {
    const files t{
        {"doc/a.org",
         "#+include: \"b.org\" :minlevel 2\n"
         "[[in b]] [[file:a.py::943]]\n"},
        {"doc/b.org", "<<in b>>\n"}};
    const auto r = tests::run(codecs::org_links, t);
    CHECK(tests::places(r) == places{{"doc/a.org", 2}});
    CHECK(tests::messages(r) == std::vector<std::string>{
        "link org export cannot resolve: [[file:a.py::943]]"});
}
