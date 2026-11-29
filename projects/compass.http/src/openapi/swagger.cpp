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
#include "compass.http/openapi/document.hpp"

#include <span>
#include <string>

namespace compass::http::openapi {

namespace {

// The build writes each vendored file's bytes, from vendor/swagger_ui/, as
// the initialiser of an array, so the page needs no file beside the binary.
constexpr unsigned char bundle_js[] = {
#include "swagger-ui-bundle.js.inc"
};

constexpr unsigned char ui_css[] = {
#include "swagger-ui.css.inc"
};

constexpr unsigned char bundle_notices[] = {
#include "swagger-ui-bundle.js.LICENSE.txt.inc"
};

constexpr unsigned char licence[] = {
#include "LICENSE.inc"
};

constexpr unsigned char notice[] = {
#include "NOTICE.inc"
};

std::string_view text_of(std::span<const unsigned char> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

}

std::optional<swagger_file> swagger_asset(std::string_view name) {
    if (name == "swagger-ui-bundle.js")
        return swagger_file{"text/javascript; charset=utf-8", text_of(bundle_js)};
    if (name == "swagger-ui.css")
        return swagger_file{"text/css; charset=utf-8", text_of(ui_css)};
    if (name == "swagger-ui-bundle.js.LICENSE.txt")
        return swagger_file{"text/plain; charset=utf-8", text_of(bundle_notices)};
    if (name == "LICENSE")
        return swagger_file{"text/plain; charset=utf-8", text_of(licence)};
    if (name == "NOTICE")
        return swagger_file{"text/plain; charset=utf-8", text_of(notice)};
    return std::nullopt;
}

std::string swagger_page(std::string_view title, std::string_view spec_url) {
    std::string out = R"(<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>)";
    out += title;
    out += R"( - API Documentation</title>
    <link rel="stylesheet" href="swagger/swagger-ui.css">
    <style>
        body { margin: 0; padding: 0; }

        /*
         * The page may be framed by a screen with a palette of its own, so the
         * palette travels in the query and is written on the root here. The
         * light palette is Swagger UI's own; the dark one is stated over it.
         */
        :root[data-theme='dark'] {
            color-scheme: dark;
            --page: #0e1014;
            --panel: #151a21;
            --panel-2: #11161c;
            --line: #2b333d;
            --ink: #dfe3e8;
            --ink-strong: #f0f3f6;
            --ink-muted: #aab4bf;
            --accent: #6cb6ff;
            --code: #0b0e12;
        }
        :root[data-theme='dark'] body,
        :root[data-theme='dark'] .swagger-ui { background: var(--page); color: var(--ink); }
        :root[data-theme='dark'] .swagger-ui .info .title,
        :root[data-theme='dark'] .swagger-ui .info h1,
        :root[data-theme='dark'] .swagger-ui .info h2,
        :root[data-theme='dark'] .swagger-ui .info h3,
        :root[data-theme='dark'] .swagger-ui .info h4,
        :root[data-theme='dark'] .swagger-ui .opblock-tag,
        :root[data-theme='dark'] .swagger-ui .model-title,
        :root[data-theme='dark'] .swagger-ui label,
        :root[data-theme='dark'] .swagger-ui .tab li { color: var(--ink-strong); }
        :root[data-theme='dark'] .swagger-ui .info .title small { background: var(--panel); color: var(--ink-muted); }
        :root[data-theme='dark'] .swagger-ui a,
        :root[data-theme='dark'] .swagger-ui .info a,
        :root[data-theme='dark'] .swagger-ui .opblock-summary-path a { color: var(--accent); }
        :root[data-theme='dark'] .swagger-ui .scheme-container { background: var(--page); box-shadow: none; border-bottom: 1px solid var(--line); }
        :root[data-theme='dark'] .swagger-ui .opblock-tag { border-bottom: 1px solid var(--line); }
        :root[data-theme='dark'] .swagger-ui .opblock { background: var(--panel); border-color: var(--line); box-shadow: none; }
        :root[data-theme='dark'] .swagger-ui .opblock .opblock-summary { border-color: var(--line); }
        :root[data-theme='dark'] .swagger-ui .opblock .opblock-summary-description,
        :root[data-theme='dark'] .swagger-ui .opblock-description-wrapper p,
        :root[data-theme='dark'] .swagger-ui .parameter__name,
        :root[data-theme='dark'] .swagger-ui .parameter__type,
        :root[data-theme='dark'] .swagger-ui .response-col_status,
        :root[data-theme='dark'] .swagger-ui .response-col_description,
        :root[data-theme='dark'] .swagger-ui table thead tr td,
        :root[data-theme='dark'] .swagger-ui table thead tr th,
        :root[data-theme='dark'] .swagger-ui .markdown p,
        :root[data-theme='dark'] .swagger-ui .renderedMarkdown p { color: var(--ink-muted); }
        :root[data-theme='dark'] .swagger-ui .opblock-body,
        :root[data-theme='dark'] .swagger-ui .opblock-section,
        :root[data-theme='dark'] .swagger-ui .opblock-section-header { background: var(--panel-2); box-shadow: none; }
        :root[data-theme='dark'] .swagger-ui .opblock-body pre.microlight,
        :root[data-theme='dark'] .swagger-ui .highlight-code,
        :root[data-theme='dark'] .swagger-ui .microlight,
        :root[data-theme='dark'] .swagger-ui .model-example .tab { background: var(--code) !important; color: var(--ink); }
        :root[data-theme='dark'] .swagger-ui .model-box,
        :root[data-theme='dark'] .swagger-ui section.models,
        :root[data-theme='dark'] .swagger-ui section.models .model-container { background: var(--panel); border-color: var(--line); }
        :root[data-theme='dark'] .swagger-ui input[type='text'],
        :root[data-theme='dark'] .swagger-ui textarea,
        :root[data-theme='dark'] .swagger-ui select { background: var(--code); color: var(--ink); border-color: var(--line); }
        :root[data-theme='dark'] .swagger-ui .btn { background: transparent; color: var(--ink); border-color: var(--line); }
        :root[data-theme='dark'] .swagger-ui .filter .operation-filter-input { background: var(--code); color: var(--ink); border-color: var(--line); }
        :root[data-theme='dark'] .swagger-ui .copy-to-clipboard { background: var(--panel); }
    </style>
</head>
<body>
    <script>
        /*
         * The palette the framing screen asked for, or the one the machine
         * prefers, set before the page draws so it never flashes white.
         */
        (function () {
            var asked = new URLSearchParams(window.location.search).get('theme');
            var dark = asked === 'dark' ||
                (asked !== 'light' && window.matchMedia('(prefers-color-scheme: dark)').matches);
            document.documentElement.setAttribute('data-theme', dark ? 'dark' : 'light');
        })();
    </script>
    <div id="swagger-ui"></div>
    <script src="swagger/swagger-ui-bundle.js"></script>
    <script>
        window.onload = function () {
            SwaggerUIBundle({
                url: ")";
    out += spec_url;
    out += R"(",
                dom_id: '#swagger-ui',
                presets: [SwaggerUIBundle.presets.apis],
                layout: 'BaseLayout',
                deepLinking: true,
                showExtensions: true,
                showCommonExtensions: true,
                docExpansion: 'none',
                filter: true,
                tagsSorter: 'none',
                operationsSorter: 'method',
                // BaseLayout draws no validator badge; null keeps any layout
                // from asking validator.swagger.io for one.
                validatorUrl: null
            });
        };
    </script>
</body>
</html>
)";
    return out;
}

}
