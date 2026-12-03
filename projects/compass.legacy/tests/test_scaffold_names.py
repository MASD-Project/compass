"""The names a scaffold states, and the templates that read them.

A scaffold that leaves the C++ name properties empty renders empty
interpolations, which is a compile error in the generated code. These tests
render both templates with the scaffold's own variables and check that every
name and the loop variable come out non-empty.

Run with: python -m pytest projects/compass.legacy/tests/test_scaffold_names.py -v
"""

import sys
from pathlib import Path

import pystache

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "src"))

import pytest  # noqa: E402

from doc_generate import main, pluralize, scaffold_names_for  # noqa: E402

TEMPLATES = ROOT / "library" / "templates"

NAMES = scaffold_names_for("entity_org", "widget_tag", "widget_tags")


def render(template_name, names):
    text = (TEMPLATES / template_name).read_text(encoding="utf-8")
    return pystache.Renderer(escape=lambda v: v).render(text, {"slug": "widget_tag", **names})


def properties(rendered, keys):
    found = {}
    for line in rendered.splitlines():
        for key in keys:
            if line.startswith(f":{key}:"):
                found[key] = line.split(":", 2)[2].strip()
    return found


def test_names_come_from_the_slug():
    assert NAMES == {
        "singular_short": "widget_tag",
        "plural_short": "widget_tags",
        "singular_words": "widget tag",
        "plural_words": "widget tags",
        "iterator_var": "wt",
    }


def test_a_single_word_slug_keeps_a_one_letter_iterator():
    assert scaffold_names_for("junction", "licence", "licences")["iterator_var"] == "l"


def test_the_entity_scaffold_states_every_repository_name():
    rendered = render("doc_entity_org.org.mustache", NAMES)
    values = properties(rendered, [
        "entity_singular_short", "entity_plural_short",
        "entity_singular_words", "entity_plural_words",
    ])
    assert values == {
        "entity_singular_short": "widget_tag",
        "entity_plural_short": "widget_tags",
        "entity_singular_words": "widget tag",
        "entity_plural_words": "widget tags",
    }


def test_the_junction_scaffold_states_every_repository_name():
    rendered = render("doc_junction.org.mustache", NAMES)
    values = properties(rendered, [
        "name_singular_short", "name_short",
        "name_singular_words", "name_words",
    ])
    assert values == {
        "name_singular_short": "widget_tag",
        "name_short": "widget_tags",
        "name_singular_words": "widget tag",
        "name_words": "widget tags",
    }


def test_both_scaffolds_state_a_loop_variable():
    for template in ("doc_entity_org.org.mustache", "doc_junction.org.mustache"):
        values = properties(render(template, NAMES), ["iterator_var"])
        assert values == {"iterator_var": "wt"}


def test_plurals_inflect_the_last_word():
    assert pluralize("widget_tag") == "widget_tags"
    assert pluralize("licence") == "licences"
    assert pluralize("policy") == "policies"
    assert pluralize("box") == "boxes"
    assert pluralize("class") == "classes"
    assert pluralize("status") == "statuses"


def test_an_invalid_slug_is_refused_with_the_fix():
    with pytest.raises(SystemExit) as exit_info:
        main(["--type", "entity_org", "--slug", "2fa_widget", "--component", "demo",
              "--parent-dir", "/tmp", "--title", "Probe",
              "--description", "Probe."])
    assert "lower_snake_case" in str(exit_info.value)


def write(tmp_path, kind, slug):
    assert main(["--type", kind, "--slug", slug, "--component", "demo",
                 "--parent-dir", str(tmp_path), "--title", slug,
                 "--description", "Probe."]) == 0
    return next(tmp_path.glob(f"*{slug}*.org")).read_text()


def test_the_generator_wires_the_entity_names_end_to_end(tmp_path):
    rendered = write(tmp_path, "entity_org", "widget_tag")
    assert "\n:entity_singular_short: widget_tag\n" in rendered
    assert "\n:entity_plural_short:   widget_tags\n" in rendered


def test_the_generator_wires_the_junction_names_end_to_end(tmp_path):
    rendered = write(tmp_path, "junction", "widget_tag")
    assert "\n#+name_singular_words: widget tag\n" in rendered
    assert "\n:name_singular_short: widget_tag\n" in rendered
    assert "\n:iterator_var: wt\n" in rendered
