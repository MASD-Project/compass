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
#include "compass.cli/io/report.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <sstream>
#include <string>
#include <vector>
#include "compass.cli/ops/attribution.hpp"
#include "compass.cli/ops/blame.hpp"
#include "compass.store/ops/blob_hash.hpp"

namespace compass::cli::io {

namespace {

void write_lines(std::ostream& err, std::string_view prefix,
    const std::vector<std::string>& lines) {
    for (const auto& line : lines)
        err << std::format("compass: {}{}\n", prefix, line);
}

std::string corpus_note(const types::run_summary& s, double ms) {
    std::string units;
    for (std::size_t c = 0; c < s.codecs.size(); ++c)
        units += std::format("{}{} {}", c == 0 ? "" : ", ", s.codecs[c],
            s.ran[c]);
    return std::format("{} documents, {} from the store, {} parsed; "
                       "units run: {}; {:.1f} ms", s.documents, s.loaded,
        s.parsed, units.empty() ? "none" : units, ms);
}

/**
 * @brief " in n passes" when the codecs ran @p passes times, more than
 * once, or nothing.
 */
std::string passes_note(std::uint32_t passes) {
    return passes < 2 ? std::string() : std::format(" in {} passes", passes);
}

std::string excused_note(std::size_t excused) {
    return excused == 0 ? std::string() : std::format(", {} excused by "
        "exception{}", excused, excused == 1 ? "" : "s");
}

void write_findings(std::ostream& out,
    const std::vector<types::finding>& findings) {
    for (const auto& f : findings)
        out << std::format("{}:{}:{}: {}{}: {} (fix: {})\n", f.path, f.line,
            f.column, f.level == codec::types::severity::warning
                ? "warning: " : "", f.rule, f.message, f.fix);
}

/**
 * @brief ", n warnings" for the warnings of @p findings, or nothing when
 * there are none.
 */
std::string warnings_note(const std::vector<types::finding>& findings) {
    const auto n = std::ranges::count(findings,
        codec::types::severity::warning, &types::finding::level);
    return n == 0 ? std::string() : std::format(", {} warning{}", n,
        n == 1 ? "" : "s");
}

/**
 * @brief @p text as a JSON string, quotes included.
 */
std::string json_string(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20)
                out += std::format("\\u{:04x}",
                    static_cast<unsigned>(static_cast<unsigned char>(c)));
            else
                out.push_back(c);
        }
    }
    out.push_back('"');
    return out;
}

using codec::types::blame_method;

std::string commit_line(const types::culprit& c) {
    if (c.id.empty())
        return "a change not yet committed";
    auto line = std::format("commit {} '{}'", c.id.substr(0, 10), c.subject);
    line += c.pull_request ? std::format(" in PR #{}", *c.pull_request)
                           : std::string(" in no pull request compass found");
    if (!c.author.empty())
        line += ", by " + c.author;
    for (const auto& t : c.trailers) {
        if (t.value.empty()) {
            line += std::format(", {} not stated", t.key);
            continue;
        }
        line += std::format(", {} {}", t.key, t.title.empty() ? t.value
            : t.value.substr(0, 8));
        if (!t.title.empty())
            line += " '" + t.title + "'";
    }
    if (!c.inputs.empty()) {
        constexpr std::size_t shown_inputs = 5;
        line += "; inputs it changed: ";
        for (std::size_t i = 0; i < c.inputs.size() && i < shown_inputs; ++i)
            line += (i == 0 ? "" : ", ") + c.inputs[i];
        if (c.inputs.size() > shown_inputs)
            line += std::format(" and {} more", c.inputs.size() -
                shown_inputs);
    }
    return line;
}

std::string found_by(const types::blamed_finding& b) {
    std::string how;
    switch (b.method) {
    case blame_method::line:
        how = "line blame: the last commit to change the line";
        break;
    case blame_method::added:
        how = b.found.subject_text.empty()
            ? "added blame, likely: the commit that added " + b.subject
            : "added blame, likely: the last commit to change '" +
                b.found.subject_text + "' in " + b.subject + ", else the "
                "one that added it";
        break;
    case blame_method::drift:
        how = "drift blame, likely: the last commit to change lines " +
            b.subject + " of the generated file, and the first to change an "
            "input since the file last changed";
        break;
    case blame_method::bisect:
        how = "bisect, likely: the first commit of main's merges with the "
              "finding";
        break;
    }
    if (!b.note.empty())
        how += " (" + b.note + ")";
    return how;
}

void write_item(std::ostream& out, const types::blamed_finding& b) {
    const auto& f = b.found;
    out << std::format("- {} at {}:{}: {}\n", f.rule, f.path, f.line,
        f.message);
    for (const auto& c : b.culprits)
        out << std::format("  - {}{}\n", c.label.empty() ? "" : c.label +
            ": ", commit_line(c));
    out << std::format("  - found by: {}\n", found_by(b));
    out << std::format("  - fix: {}\n", f.fix);
}

std::string source_of(const types::origin& o,
    const std::filesystem::path& file) {
    switch (o.kind) {
    case types::origin_kind::defaults: return "default";
    case types::origin_kind::file:
        return std::format("{}:{}", file.filename().string(), o.line);
    case types::origin_kind::command_line: return "command line";
    }
    return "";
}

std::string shown(const std::filesystem::path& p,
    const std::filesystem::path& checkout) {
    const auto relative = p.lexically_relative(checkout);
    return relative.empty() || *relative.begin() == ".."
        ? p.generic_string() : relative.generic_string();
}

}

void write_hook(std::ostream& out, std::ostream& err,
    const types::hook_result& r) {
    write_problems(err, r.run);
    if (!r.note.empty()) {
        out << std::format("{{\"hookSpecificOutput\": {{\"hookEventName\": "
            "\"PostToolUse\", \"additionalContext\": {}}}}}\n",
            json_string("compass hook: " + r.note));
        return;
    }
    const auto old = r.old == 0 ? std::string() : std::format("{} finding{} "
        "the last check recorded on {} {} not shown; compass check lists "
        "them", r.old, r.old == 1 ? "" : "s", r.path,
        r.old == 1 ? "is" : "are");
    if (r.findings.empty()) {
        if (!old.empty())
            out << std::format("{{\"hookSpecificOutput\": {{\"hookEventName\": "
                "\"PostToolUse\", \"additionalContext\": {}}}}}\n",
                json_string("compass hook: no new findings; " + old));
        return;
    }
    std::ostringstream lines;
    write_findings(lines, r.findings);
    const auto count = r.findings.size();
    const auto reason = std::format("compass found {} finding{}{} on or "
        "caused by the edit to {}{}{}:\n{}", count, count == 1 ? "" : "s",
        warnings_note(r.findings), r.path, excused_note(r.excused), old.empty() ? "" : "; " + old,
        lines.str());
    if (types::fails(r.findings))
        out << std::format("{{\"decision\": \"block\", \"reason\": {}}}\n",
            json_string(reason));
    else
        out << std::format("{{\"hookSpecificOutput\": {{\"hookEventName\": "
            "\"PostToolUse\", \"additionalContext\": {}}}}}\n",
            json_string("compass hook: " + reason));
}

namespace {

/**
 * @brief How many files a section of the attribution lists one by one
 * before it counts them by what produced them instead.
 */
constexpr std::size_t listed_files = 20;

std::string_view action_word(codec::io::output_action a) {
    using codec::io::output_action;
    switch (a) {
    case output_action::write: return "write";
    case output_action::restore: return "restore";
    case output_action::remove: return "remove";
    case output_action::unchanged:
    case output_action::keep: break;
    }
    return "keep";
}

/**
 * @brief Writes the files of @p a whose cause is @p cause under
 * @p heading, one line each, or one line per group of what produced them
 * when there are more than listed_files and not @p all.
 */
void write_section(std::ostream& out, const types::attribution& a,
    types::change_cause cause, std::string_view heading, bool all) {
    const auto n = std::ranges::count(a.files, cause,
        &types::attributed_file::cause);
    if (n == 0)
        return;
    out << std::format("{}: {} file{}\n", heading, n, n == 1 ? "" : "s");
    if (all || static_cast<std::size_t>(n) <= listed_files) {
        for (const auto& f : a.files) {
            if (f.cause != cause)
                continue;
            out << std::format("  {} {} ({})\n", action_word(f.action),
                f.path, ops::producer_label(f));
            for (const auto& c : f.culprits)
                out << std::format("      {}{}\n",
                    c.label.empty() ? "" : c.label + ": ", commit_line(c));
        }
        return;
    }
    for (const auto& [label, files] : ops::groups_of(a.files, cause,
             listed_files))
        out << std::format("  {} file{}: {}\n", files.size(),
            files.size() == 1 ? "" : "s", label);
    out << "  (--files lists each file)\n";
}

/**
 * @brief Writes what produced each file of @p a and why it changes, after
 * the summary of generate, or of diff when not @p generated.
 */
void write_attribution(std::ostream& out, const types::attribution& a,
    bool generated, bool all) {
    if (a.files.empty())
        return;
    if (!a.scope.empty()) {
        std::string paths;
        for (const auto& s : a.scope)
            paths += (paths.empty() ? "" : ", ") + s;
        out << std::format("scope: the outputs of {} and what they feed\n",
            paths);
    }
    if (!a.note.empty())
        out << std::format("note: {}\n", a.note);
    write_section(out, a, types::change_cause::yours, "from your change", all);
    std::string_view advice;
    if (a.skip_stale)
        advice = generated
            ? "left unwritten (--skip-stale); leave them for their owners, "
              "or commit them on their own"
            : "generate --skip-stale leaves them unwritten; leave them for "
              "their owners, or commit them on their own";
    else
        advice = generated
            ? "generate wrote them; commit them on their own, apart from "
              "your change, or restore them with git checkout to leave them "
              "for their owners"
            : "generate writes them too; commit them on their own, apart "
              "from your change, or pass --skip-stale to leave them for "
              "their owners; --blame names the commits that made them";
    write_section(out, a, types::change_cause::stale, std::format(
        "already stale at HEAD, as nothing changed since HEAD caused them; "
        "{}", advice), all);
    write_section(out, a, types::change_cause::untracked, "not tracked by "
        "git, as git ignores them or they lie outside the checkout", all);
    write_section(out, a, types::change_cause::unknown, "changed", all);
}

}

void write_problems(std::ostream& err, const types::run_summary& s) {
    write_lines(err, "", s.errors);
    write_lines(err, "codec registry: ", s.problems);
    if (!s.collection_problem.empty())
        err << std::format("compass: warning: the store was not collected: "
                           "{}\n", s.collection_problem);
    if (s.collection && !s.collection->skipped) {
        const auto& c = *s.collection;
        const auto& stored = c.plan.stored;
        err << std::format("compass: collected the store: removed {} "
                           "entries and files, {} bytes; kept {} bytes ({:.1f} "
                           "ms)\n", c.removed.objects, c.removed.bytes,
            stored.bytes + c.superseded.bytes - c.removed.bytes,
            c.worktrees_ms + c.live_ms + c.list_ms + c.plan_ms +
                c.remove_ms);
    }
}

void write_generate(std::ostream& out, std::ostream& err,
    const types::generate_result& r, bool all) {
    write_problems(err, r.run);
    write_lines(err, "output: ", r.sink.problems);
    write_findings(err, r.refusals);
    for (const auto& h : r.hand_edits)
        err << std::format("compass: warning: {}:{}: generate deleted {} "
                           "line{} its output lacks, from \"{}\"; if they "
                           "were written by hand, restore them from git "
                           "and move them into a template or a hand-written "
                           "file\n", h.path, h.block.line, h.block.lines,
            h.block.lines == 1 ? "" : "s", h.block.first);
    const auto& s = r.sink;
    out << std::format("{} written, {} unchanged, {} restored, {} removed, "
                       "{} kept under {}{} ({})\n", s.written, s.unchanged,
        s.restored, s.removed, s.kept, r.root.generic_string(),
        passes_note(r.passes), corpus_note(r.run, r.ms));
    write_attribution(out, r.changes, true, all);
}

void write_diff(std::ostream& out, std::ostream& err,
    const types::diff_result& r, bool all) {
    out << r.diff;
    write_problems(err, r.run);
    write_lines(err, "output: ", r.planned.problems);
    const auto& p = r.planned;
    err << std::format("{} to write, {} unchanged, {} to restore, {} to "
                       "remove, {} to keep under {}{} ({})\n", p.written,
        p.unchanged, p.restored, p.removed, p.kept, r.root.generic_string(),
        passes_note(r.passes), corpus_note(r.run, r.ms));
    write_attribution(err, r.changes, false, all);
}

void write_check(std::ostream& out, std::ostream& err,
    const types::check_result& r) {
    write_problems(err, r.run);
    write_findings(out, r.findings);
    write_blame(out, r.blame);
    write_open_reports_brief(out, r.open);
    out << std::format("{} diagnostic{}{}{} ({})\n", r.findings.size(),
        r.findings.size() == 1 ? "" : "s", warnings_note(r.findings),
        excused_note(r.excused),
        corpus_note(r.run, r.ms));
}

void write_ratchet(std::ostream& out, std::ostream& err,
    const types::ratchet_result& r) {
    write_problems(err, r.current.run);
    write_lines(err, "merge base: ", r.previous.run.errors);
    write_lines(err, "merge base: codec registry: ", r.previous.run.problems);
    write_findings(out, r.split.fresh);
    for (const auto& c : r.not_run_at_base)
        out << std::format("{} did not run at the merge base ({}), so its "
                           "findings at HEAD are new\n", c.codec, c.why);
    write_provenance(out, r.provenance);
    write_blame(out, r.blame);
    write_open_reports_brief(out, r.current.open);
    const auto n = r.split.fresh.size();
    out << std::format("{} new diagnostic{}{}{}, {} excused as present at "
                       "{}, the merge base of HEAD and {}; {} renamed file{} "
                       "followed ({}; {:.1f} ms in all)\n", n,
        n == 1 ? "" : "s", warnings_note(r.split.fresh),
        excused_note(r.current.excused), r.split.excused,
        store::ops::to_hex(r.merge_base).substr(0, 12), r.base,
        r.renames.size(), r.renames.size() == 1 ? "" : "s",
        corpus_note(r.current.run, r.current.ms), r.ms);
}

namespace {

/**
 * @brief How many open reports the brief listing names one by one before
 * it only counts them.
 */
constexpr std::size_t brief_limit = 10;

std::string owners_text(const types::open_report& r) {
    if (r.owners.empty())
        return "-";
    std::string out;
    for (const auto& o : r.owners)
        out += (out.empty() ? "" : ",") + o;
    return out;
}

std::string age_text(const types::open_report& r) {
    return r.age ? std::format("{}d", *r.age) : std::string("?");
}

std::string plural(std::size_t n, std::string_view one,
    std::string_view many) {
    return std::format("{} {}", n, n == 1 ? one : many);
}

}

void write_open_reports(std::ostream& out, const types::open_reports& r) {
    if (!r.configured) {
        out << "open reports: .compass.org names no kind of report to keep "
            "open, so there is nothing to list; to list some, add a * Open "
            "reports table: | type | owner | open | surface |\n";
        return;
    }
    if (r.reports.empty()) {
        out << "open reports: none is open\n";
        return;
    }
    const auto owned = static_cast<std::size_t>(std::ranges::count(
        r.reports, true, &types::open_report::owned));
    out << std::format("open reports: {}; {} owned by {}, this "
        "environment{}\n",
        plural(r.reports.size(), "open report", "open reports"),
        owned == 0 ? std::string("none") : std::to_string(owned),
        r.environment, owned == 0 ? "" : ", marked *");
    for (const auto& o : r.reports)
        out << std::format("{} {} {} {} {}: {}\n", o.owned ? '*' : ' ',
            o.state, owners_text(o), age_text(o), o.path, o.title);
    if (owned == 0)
        out << "open reports: next: nothing here is yours; the owners "
            "named answer their own\n";
    else
        out << "open reports: next: read each report marked *, answer it "
            "as its type's contract says, and close it\n";
}

void write_open_reports_brief(std::ostream& out,
    const types::open_reports& r) {
    std::vector<const types::open_report*> shown;
    std::size_t total = 0;
    for (const auto& o : r.reports) {
        if (!o.surface)
            continue;
        ++total;
        if (o.owned)
            shown.push_back(&o);
    }
    if (total == 0)
        return;
    if (shown.empty()) {
        out << std::format("open reports: {} open, none owned by {}, this "
            "environment; compass blames lists them\n",
            plural(total, "report", "reports"), r.environment);
        return;
    }
    out << std::format("open reports: {} of the {} open {} owned by {}, this "
        "environment:\n", shown.size(), total,
        shown.size() == 1 ? "is" : "are", r.environment);
    for (std::size_t i = 0; i < shown.size() && i < brief_limit; ++i) {
        const auto& o = *shown[i];
        out << std::format("* {} {} {}: {}\n", o.state, age_text(o), o.path,
            o.title);
    }
    if (shown.size() > brief_limit)
        out << std::format("open reports: and {} more owned by {}\n",
            shown.size() - brief_limit, r.environment);
    out << "open reports: next: read each one marked *, answer it, and close "
        "it; compass blames lists all of them\n";
}

void write_provenance(std::ostream& out, const types::provenance_result& r) {
    if (!r.checked) {
        if (!r.note.empty())
            out << std::format("commit provenance: {}\n", r.note);
        return;
    }
    out << std::format("commit provenance: {} commit{} checked, {} merge{} "
                       "skipped; ", r.commits, r.commits == 1 ? "" : "s",
        r.merges, r.merges == 1 ? "" : "s");
    if (r.pull_request)
        out << std::format("pull request #{} checked\n", *r.pull_request);
    else
        out << std::format("no pull request checked: {}\n", r.note);
}

void write_blame(std::ostream& out, const types::blame_report& r,
    bool all) {
    if (!r.not_run.empty()) {
        out << std::format("compass blame: not run: {}\n", r.not_run);
        return;
    }
    if (r.findings.empty())
        return;
    const auto notices = ops::notices_of(r);
    std::vector<const types::blamed_finding*> own;
    std::vector<const types::blamed_finding*> untraced;
    std::size_t on_main = 0;
    for (const auto& b : r.findings) {
        if (b.culprits.empty())
            untraced.push_back(&b);
        else if (!b.culprits.front().on_main)
            own.push_back(&b);
        else
            ++on_main;
    }
    const auto plural = [](std::size_t n) { return n == 1 ? "" : "s"; };
    std::size_t named = 0;
    for (const auto& n : notices)
        named += n.environment.empty() ? 0 : 1;
    out << std::format("compass blame: {} finding{} already on main, traced "
                       "to {} environment{}; {} from commits main does not "
                       "hold yet; {} not traced ({:.1f} ms", on_main,
        plural(on_main), named, plural(named), own.size(), untraced.size(),
        r.ms);
    if (r.probes != 0)
        out << std::format(", bisect ran {} check{}", r.probes,
            plural(r.probes));
    out << ")\n";
    for (const auto& n : notices) {
        const bool guess = std::ranges::any_of(n.findings, [](const auto* b) {
            return b->method != blame_method::line; });
        const auto verb = guess ? "likely broke" : "broke";
        if (!n.environment.empty())
            out << std::format("These findings were already on main. Tell "
                "environment {} that it {} them, with these details:\n",
                n.environment, verb);
        else if (r.notify.empty())
            out << std::format("These findings were already on main, and no "
                "check document names the trailer that states an "
                "environment. Tell the author of each commit, through its "
                "pull request, that it {} them, with these details:\n", verb);
        else
            out << std::format("These findings were already on main, and the "
                "commits that {} them state no {} trailer. Tell the author of "
                "each commit, through its pull request, with these "
                "details:\n", verb, r.notify);
        for (const auto* b : n.findings)
            write_item(out, *b);
    }
    if (all && !own.empty()) {
        out << "These findings come from commits main does not hold yet; "
               "they are this branch's own to fix:\n";
        for (const auto* b : own)
            write_item(out, *b);
    }
    if (!untraced.empty()) {
        out << "Not traced:\n";
        for (const auto* b : untraced)
            out << std::format("- {} at {}:{}: {}\n", b->found.rule,
                b->found.path, b->found.line, found_by(*b));
    }
}

void write_configuration(std::ostream& out, const types::configuration& c,
    const std::filesystem::path& checkout) {
    const auto line = [&](std::string_view key, std::string_view value,
                          const types::origin& from) {
        out << std::format("{} = {} ({})\n", key, value,
            source_of(from, c.file));
    };
    line("output", shown(c.output.value, checkout), c.output.from);
    line("meta", shown(c.meta.value, checkout), c.meta.from);
    for (const auto& codec : c.codecs) {
        line(codec.name + ".enabled", codec.enabled.value,
            codec.enabled.from);
        for (std::size_t i = 0; i < codec.keys.size(); ++i)
            line(codec.name + "." + codec.keys[i], codec.options[i].value,
                codec.options[i].from);
    }
}

void write_timings(std::ostream& err, const types::run_summary& s) {
    for (const auto& [step, ms] : s.steps)
        err << std::format("compass: step {} {:.1f} ms\n", step, ms);
    for (std::size_t c = 0; c < s.codecs.size(); ++c) {
        err << std::format("compass: codec {}: {} run, {} from the record, "
                           "{} from the cache", s.codecs[c], s.ran[c],
            s.skipped[c], s.cached[c]);
        if (const auto& f = s.formats[c]) {
            err << std::format("; format {} stored, {} formatted, {} "
                               "unformatted, {} processes, {:.1f} ms",
                f->hits, f->formatted, f->unformatted, f->runs,
                f->format_ms);
        }
        if (s.ran[c] != 0)
            err << std::format("; {:.1f} ms running", s.codec_ms[c]);
        err << "\n";
    }
}

void write_gc(std::ostream& out, const types::gc_result& r) {
    const auto& c = r.collection;
    const auto& plan = c.plan;
    const auto ms = c.worktrees_ms + c.live_ms + c.list_ms + c.plan_ms +
        c.remove_ms;
    const auto dropped = plan.victims.objects + c.superseded.objects;
    const auto dropped_bytes = plan.victims.bytes + c.superseded.bytes;
    if (r.options.dry_run) {
        out << std::format("would remove {} entries and files, {} bytes; "
                           "store {} bytes in {} entries, {} packs",
            dropped, dropped_bytes, plan.stored.bytes + c.superseded.bytes,
            plan.stored.objects + c.superseded.objects, c.packs);
        if (c.legacy.objects != 0)
            out << std::format("; would remove the old layout, {} files, {} "
                               "bytes", c.legacy.objects, c.legacy.bytes);
        out << std::format(" ({:.1f} ms)\n", ms);
        return;
    }
    out << std::format("removed {} entries and files, {} bytes; store {} "
                       "bytes in {} entries, {} packs (was {})",
        c.removed.objects, c.removed.bytes,
        plan.stored.bytes + c.superseded.bytes - c.removed.bytes,
        plan.stored.objects + c.superseded.objects - c.removed.objects,
        c.packs_after, c.packs);
    if (c.legacy.objects != 0)
        out << std::format("; removed the old layout, {} files, {} bytes",
            c.legacy.objects, c.legacy.bytes);
    out << std::format(" ({:.1f} ms)\n", ms);
}

}
