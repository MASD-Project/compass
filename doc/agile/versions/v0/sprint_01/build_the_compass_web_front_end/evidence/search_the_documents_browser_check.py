#!/usr/bin/env python3
"""Drives compass.web's search page in Chrome against a running compass serve.

Searches the environment compass serve opens first, as a person types, in the
dark and light themes, in Portuguese and at a phone's width; opens the first
result at the section that matched; and saves a screenshot of each under
search_the_documents/. Prints what it saw, one fact a line, and exits 1 on
the first that does not hold.

  search_the_documents_browser_check.py [--base http://127.0.0.1:8462]
      [--chrome /opt/google/chrome/chrome] [--query zettelkasten]
"""

import argparse
import pathlib
import sys

from playwright.sync_api import expect, sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
SHOTS = HERE / "search_the_documents"


def check(fact, holds):
    print(f"{'ok  ' if holds else 'FAIL'} {fact}")
    if not holds:
        sys.exit(1)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="http://127.0.0.1:8462")
    parser.add_argument("--chrome", default="/opt/google/chrome/chrome")
    parser.add_argument("--query", default="zettelkasten")
    args = parser.parse_args()
    SHOTS.mkdir(exist_ok=True)

    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=args.chrome)
        context = browser.new_context(viewport={"width": 1280, "height": 860}, locale="en-GB",
                                      color_scheme="dark")
        page = context.new_page()
        page.goto(args.base + "/")
        expect(page.get_by_test_id("search-home")).to_be_visible()
        environment = page.url.split("/")[3]
        check(f"/ opens the search of {environment}, in the system's dark theme",
              page.locator("html").get_attribute("data-theme") == "dark")
        page.screenshot(path=SHOTS / "home_dark.png")

        box = page.get_by_role("searchbox", name="Search the documents")
        box.press_sequentially(args.query, delay=40)
        expect(page.get_by_test_id("result").first).to_be_visible()
        expect(page).to_have_url(f"{args.base}/{environment}/search?q={args.query}")
        results = page.get_by_test_id("result")
        first = results.first
        title = first.get_by_role("heading").inner_text()
        kinds = [results.nth(i).get_attribute("data-kind") for i in range(results.count())]
        print(f"     {page.get_by_test_id('result-count').inner_text()}")
        print(f"     first: {title} ({first.get_by_test_id('result-kind').inner_text()})")
        print(f"     kinds, in order: {' '.join(kinds)}")
        check("the address holds the query as it was typed", f"q={args.query}" in page.url)
        page.screenshot(path=SHOTS / "results_dark.png", full_page=False)

        link = first.get_by_role("link").first
        href = link.get_attribute("href")
        link.click()
        expect(page.get_by_role("heading", level=1)).to_have_text(title)
        check(f"the first result opens its document at the section: {href}",
              page.url.endswith(href))
        page.screenshot(path=SHOTS / "document_dark.png")
        page.go_back()
        expect(page.get_by_role("searchbox")).to_have_value(args.query)

        page.get_by_role("button", name="Switch to the light theme").click()
        check("the toggle puts the light theme on the page",
              page.locator("html").get_attribute("data-theme") == "light")
        page.screenshot(path=SHOTS / "results_light.png")

        page.get_by_role("button", name="Language").click()
        page.screenshot(path=SHOTS / "language_menu.png")
        page.get_by_role("menuitemradio", name="Português").click()
        expect(page.get_by_role("searchbox", name="Pesquisar os documentos")).to_be_visible()
        check("Português speaks the page in Portuguese and states it on the document",
              page.locator("html").get_attribute("lang") == "pt")
        print(f"     {page.get_by_test_id('result-count').inner_text()}")
        page.screenshot(path=SHOTS / "results_portuguese_light.png")

        page.reload()
        expect(page.get_by_role("searchbox", name="Pesquisar os documentos")).to_be_visible()
        check("the language and the theme survive a reload",
              page.locator("html").get_attribute("data-theme") == "light")

        page.get_by_role("combobox", name="Tipo").select_option(index=1)
        expect(page).to_have_url(f"{args.base}/{environment}/search?q={args.query}&type="
                                 f"{page.get_by_role('combobox', name='Tipo').input_value()}")
        check(f"the type filter narrows the search and the address holds it: "
              f"{page.url.split('?', 1)[1]}", page.get_by_test_id("result").count() > 0)
        page.screenshot(path=SHOTS / "filtered_portuguese_light.png")

        phone = browser.new_context(viewport={"width": 375, "height": 760}, locale="en-GB",
                                    color_scheme="dark", is_mobile=True)
        small = phone.new_page()
        small.goto(f"{args.base}/{environment}/search?q={args.query}")
        expect(small.get_by_test_id("result").first).to_be_visible()
        width = small.evaluate("document.documentElement.scrollWidth")
        check(f"at 375px wide the page is {width}px wide, with no sideways scroll", width == 375)
        small.screenshot(path=SHOTS / "results_phone.png")
        browser.close()


if __name__ == "__main__":
    main()
