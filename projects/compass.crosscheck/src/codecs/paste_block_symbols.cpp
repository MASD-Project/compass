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
#include "compass.crosscheck/codecs/paste_block_symbols.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>
#include "compass.codec/types/corpus_view.hpp"
#include "compass.codec/types/fact.hpp"
#include "compass.cpp/ops/lexer.hpp"
#include "compass.cpp/ops/paths.hpp"
#include "compass.cpp/ops/report.hpp"
#include "compass.platform/text/regex.hpp"

namespace compass::crosscheck::codecs {

namespace {

namespace ct = compass::codec::types;
namespace co = compass::cpp::ops;
namespace pt = compass::platform::text;

constexpr std::array<ct::rule, 2> rules{{
    {"unresolved_name", "Every name rooted at ores that a model's pasted "
        "C++ block spells is declared by a header of the tree.",
        {}, ct::blame_method::line},
    {"nothing_to_check", "The tree has a header, and its models a pasted "
        "block that spells a name rooted at ores."}}};

constexpr std::string_view header_tag = "h";
constexpr std::string_view model_tag = "m";

bool is_model(std::string_view path) {
    const auto parts = co::components_of(path);
    return parts.size() > 3 && parts[0] == "projects" &&
        parts[2] == "modeling" && path.ends_with(".org");
}

bool is_header(std::string_view path) {
    return path.ends_with(".hpp") &&
        std::ranges::contains(co::components_of(path), "include");
}

std::vector<std::string_view> scanned(const ct::corpus_view& v) {
    std::vector<std::string_view> out;
    for (const auto p : v.list_files("projects/", ".org")) {
        if (is_model(p))
            out.push_back(p);
    }
    for (const auto p : v.list_files("projects/", ".hpp")) {
        if (is_header(p))
            out.push_back(p);
    }
    return out;
}

bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
        c == '\v';
}

bool is_name_start(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_macro_name(std::string_view word) noexcept {
    return !word.empty() && (std::isupper(static_cast<unsigned char>(
        word.front())) || word.front() == '_') &&
        std::ranges::all_of(word, [](char c) {
            return std::isupper(static_cast<unsigned char>(c)) ||
                std::isdigit(static_cast<unsigned char>(c)) || c == '_'; });
}

/**
 * @brief True for a scope a pasted name can be rooted in: its first
 * component is ores or ores followed by lower-case letters, digits or _.
 */
bool is_rooted(const std::vector<std::string_view>& scope) noexcept {
    if (scope.empty() || !scope.front().starts_with("ores"))
        return false;
    return std::ranges::all_of(scope.front().substr(4), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

/**
 * @brief Walks the code of a header, comments and literals blanked, and
 * records each identifier with the namespace, class, struct, union or
 * enum path whose braces hold it, as check_paste_block_symbols.py's
 * declared_symbols does. Only the qualified names a pasted name could
 * spell, those of a scope rooted at ores, are kept.
 */
class scope_walker final {
public:
    explicit scope_walker(std::string_view code) : code_(code) {}

    std::set<std::string> run() {
        while (i_ < code_.size()) {
            if (namespace_head() || type_head())
                continue;
            const char c = code_[i_];
            if (c == '{') {
                scopes_.push_back(scope_);
                ++i_;
            } else if (c == '}') {
                if (!scopes_.empty())
                    scopes_.pop_back();
                scope_ = scopes_.empty() ? std::vector<std::string_view>{}
                                         : scopes_.back();
                ++i_;
            } else if (is_name_start(c)) {
                const auto word = word_at(i_);
                record(word);
                i_ += word.size();
            } else {
                ++i_;
            }
        }
        return std::move(out_);
    }

private:
    std::string_view word_at(std::size_t at) const {
        auto end = at;
        while (end < code_.size() && co::is_name_char(code_[end]))
            ++end;
        return code_.substr(at, end - at);
    }

    std::size_t skip_space(std::size_t at) const {
        while (at < code_.size() && is_space(code_[at]))
            ++at;
        return at;
    }

    void record(std::string_view identifier) {
        if (!is_rooted(scope_))
            return;
        std::string name;
        for (const auto part : scope_) {
            name += part;
            name += "::";
        }
        name += identifier;
        out_.insert(std::move(name));
    }

    /**
     * @brief namespace a::b::c {, at i_: records each part in the scope
     * before it and enters the last.
     */
    bool namespace_head() {
        if (word_at(i_) != "namespace")
            return false;
        auto at = skip_space(i_ + 9);
        if (at == i_ + 9)
            return false;
        std::vector<std::string_view> parts;
        while (at < code_.size() && is_name_start(code_[at])) {
            parts.push_back(word_at(at));
            at += parts.back().size();
            if (code_.substr(at, 2) != "::")
                break;
            at += 2;
        }
        if (parts.empty())
            return false;
        at = skip_space(at);
        if (at >= code_.size() || code_[at] != '{')
            return false;
        for (const auto part : parts) {
            record(part);
            scope_.push_back(part);
        }
        scopes_.push_back(scope_);
        i_ = at + 1;
        return true;
    }

    /**
     * @brief class, struct, union, enum or enum class, at i_, then any
     * upper-case macros, the name, and a { before any ;: records the name
     * and enters it.
     */
    bool type_head() {
        const auto key = word_at(i_);
        if (key != "class" && key != "struct" && key != "union" &&
            key != "enum")
            return false;
        auto at = skip_space(i_ + key.size());
        if (at == i_ + key.size())
            return false;
        if (key == "enum" && word_at(at) == "class") {
            const auto after = skip_space(at + 5);
            if (after != at + 5)
                at = after;
        }
        std::vector<std::string_view> words;
        while (at < code_.size() && is_name_start(code_[at])) {
            const auto word = word_at(at);
            words.push_back(word);
            const auto next = skip_space(at + word.size());
            if (next == at + word.size() || !is_macro_name(word))
                break;
            if (next >= code_.size() || !is_name_start(code_[next]))
                break;
            at = next;
        }
        if (words.empty())
            return false;
        const auto macros = static_cast<std::size_t>(std::ranges::count_if(
            words, is_macro_name));
        const auto name = words[std::min(macros, words.size() - 1)];
        const auto end = code_.find_first_of(";{",
            static_cast<std::size_t>(name.data() - code_.data()) +
                name.size());
        if (end == std::string_view::npos || code_[end] != '{')
            return false;
        record(name);
        scope_.push_back(name);
        scopes_.push_back(scope_);
        i_ = end + 1;
        return true;
    }

    std::string_view code_;
    std::size_t i_ = 0;
    std::vector<std::string_view> scope_;
    std::vector<std::vector<std::string_view>> scopes_;
    std::set<std::string> out_;
};

/**
 * @brief The fact of a header, tagged h: each qualified name it declares.
 * The fact of a model, tagged m: the number of its pasted blocks, then
 * each name rooted at ores they spell, once per block, with the offset of
 * its first use there.
 */
void map(std::string_view path, std::string_view bytes,
    const ct::option_values&, ct::file_scan& out) {
    ct::fact_writer fact(out.fact);
    if (is_header(path)) {
        fact.text(header_tag);
        const auto lexed = co::lex(bytes);
        for (const auto& name : scope_walker(lexed.code).run())
            fact.text(name);
        return;
    }
    fact.text(model_tag);
    if (bytes.find(":implements") == std::string_view::npos) {
        fact.number(0);
        return;
    }
    static const pt::regex block(
        R"(^#\+begin_src\s+cpp[^\n]*:implements[^\n]*\n(?P<body>.*?)^#\+end_src)",
        {.dotall = true, .multiline = true});
    static const pt::regex qualified(
        R"(\bores(?:[_a-z0-9]*)?(?:::[A-Za-z_]\w*)+)");
    const auto blocks = block.find_all(bytes);
    fact.number(static_cast<std::uint32_t>(blocks.size()));
    for (const auto& b : blocks) {
        const auto body = b.group("body");
        const auto base = static_cast<std::uint32_t>(b.start("body"));
        std::set<std::string_view> seen;
        for (const auto& m : qualified.find_all(body)) {
            if (seen.insert(m.group()).second)
                fact.text(m.group()).number(
                    base + static_cast<std::uint32_t>(m.start()));
        }
    }
}

/**
 * @brief Why the scan has nothing to check, or empty when it has: a
 * check over no block, no header or no name passes whatever the tree
 * holds, as check_paste_block_symbols.py refused to.
 */
std::string vacuity(std::size_t headers, std::uint64_t blocks,
    std::uint64_t names) {
    if (blocks == 0)
        return "no :implements block is found under any modeling directory";
    if (headers == 0)
        return "no header is found under an include directory of projects/";
    if (names == 0)
        return "no name rooted at ores is spelled by any of the " +
            std::to_string(blocks) + " :implements blocks";
    return {};
}

void reduce(std::span<const ct::scanned_file> files, const ct::corpus_view&,
    ct::diagnostic_table& out) {
    std::unordered_set<std::string_view> declared;
    std::size_t headers = 0;
    std::uint64_t blocks = 0;
    std::uint64_t names = 0;
    for (const auto& [path, f] : files) {
        ct::fact_reader fact(f);
        if (fact.text() == header_tag) {
            ++headers;
            while (!fact.done())
                declared.insert(fact.text());
            continue;
        }
        blocks += fact.number();
        while (!fact.done()) {
            fact.text();
            fact.number();
            ++names;
        }
    }
    if (const auto why = vacuity(headers, blocks, names); !why.empty()) {
        co::report(out, "projects", 0, 1, why,
            "Check that the models and headers are where the rule looks, "
            "or disable paste_block_symbols in a tree with no pasted "
            "blocks.");
        return;
    }
    for (const auto& [path, f] : files) {
        ct::fact_reader fact(f);
        if (fact.text() != model_tag)
            continue;
        fact.number();
        while (!fact.done()) {
            const auto name = fact.text();
            const auto offset = fact.number();
            if (declared.contains(name))
                continue;
            const auto last = name.rfind("::");
            co::report(out, path, offset, 0,
                std::string(name) + ": nothing in namespace or type " +
                    std::string(name.substr(0, last)) + " declares " +
                    std::string(name.substr(last + 2)),
                "A pasted block is compiled only when its component is "
                "regenerated, so a rename elsewhere leaves it broken in "
                "silence. Point the block at the symbol's new home, or "
                "restore the symbol.");
        }
    }
}

}

const ct::descriptor paste_block_symbols{
    .name = "paste_block_symbols",
    .version = 1,
    .summary = "Reports each name rooted at ores that a model's pasted C++ "
        "block spells and no header declares.",
    .reads = ct::inputs::of_types({}),
    .options = {},
    .rules = rules,
    .enabled_by_default = false,
    .run = ct::scan_function{scanned, map, reduce}};

}
