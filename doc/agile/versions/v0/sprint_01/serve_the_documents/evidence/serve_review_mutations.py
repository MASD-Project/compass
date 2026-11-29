"""Applies each mutation alone, rebuilds the target, runs its tests, and
reports whether the tests catch it. Restores every file afterwards."""
import os
import subprocess
import sys

W = os.environ.get('W') or subprocess.run(
    ['git', 'rev-parse', '--show-toplevel'], capture_output=True, text=True).stdout.strip()
BIN = W + '/build/output/linux-clang-release-ninja/publish/bin/'
S = 'projects/compass.serve/src/'

mutations = [
    ('backlinks: the second query ignores the view', S + 'query/reads.cpp',
     '''    db::query::where_documents(s, e.id, v, {});
    s.sql += "  AND l.target_id = "''',
     '''    db::query::where_documents(s, e.id, {"true"}, {});
    s.sql += "  AND l.target_id = "''', 'compass.serve.tests', '[query]'),
    ('get_run: any environment', S + 'query/reads.cpp',
     '"WHERE r.id = $1::bigint AND ca.environment = $2\\n"',
     '"WHERE r.id = $1::bigint AND ($2 IS NOT NULL)\\n"', 'compass.serve.tests', '[query]'),
    ('list_notes: any environment', S + 'query/reads.cpp',
     '"WHERE ca.id = $1::bigint AND ca.environment = $2\\n"',
     '"WHERE ca.id = $1::bigint AND ($2 IS NOT NULL)\\n"', 'compass.serve.tests', '[query]'),
    ('document_at: resolves nothing', S + 'app/service.cpp',
     'const auto found = query::document_at(c, v, d.environment_id, std::string(path));',
     'const auto found = std::optional<std::pair<std::string, bool>>();', 'compass.serve.tests', '[query]'),
    ('document_at: every found page visible', S + 'app/service.cpp',
     'visible.emplace(found->first, found->second);',
     'visible.emplace(found->first, true);', 'compass.serve.tests', '[query]'),
    ('views: no quote doubling', S + 'ops/views.cpp',
     "            out += '\\'';\n", '', 'compass.serve.tests', '[query]'),
    ('views: no tag branch', S + 'ops/views.cpp',
     'else if (field == "tag")', 'else if (field == "tag" && false)', 'compass.serve.tests', '[query]'),
    ('views: no semicolon split', S + 'ops/views.cpp',
     "documents.find(';')", "documents.find('\\x01')", 'compass.serve.tests', '[query]'),
    ('list_environments: ignores the view', S + 'query/reads.cpp',
     '"WHERE (" + v.condition + ")\\n"\n        "GROUP BY',
     '"WHERE (true)\\n"\n        "GROUP BY', 'compass.serve.tests', '[query]'),
    ('admit: no Host check', S + 'app/service.cpp',
     'if (settings_.gateway_secret.empty() && !names_loopback(request.get_header("Host")))',
     'if (false)', 'compass.serve.tests', '[app]'),
    ('admit: secret compare ignores length', S + 'app/service.cpp',
     'unsigned diff = given.size() ^ secret.size();', 'unsigned diff = 0;', 'compass.serve.tests', '[app]'),
    ('limit: no ceiling', S + 'app/service.cpp',
     '    if (limit > max_limit)\n', '    if (false)\n', 'compass.serve.tests', '[app]'),
    ('binding: no UTF-8 check', S + 'net/binding.cpp',
     '        if (c == 0)\n            return false;\n', '', 'compass.serve.tests', '[net]'),
    ('server: repeated headers accepted', S + 'app/http_server.cpp',
     '                repeated = name;', '                static_cast<void>(name);', 'compass.serve.tests', '[http]'),
    ('server: body limit left at Beast default', S + 'app/http_server.cpp',
     '        parser.body_limit(boost::none);\n', '', 'compass.serve.tests', '[http]'),
    ('server: route looked up before admission', S + 'app/http_server.cpp',
     '''        } else if (auto refusal = s.admit(request)) {
            response = std::move(*refusal);
        } else if (!method || !(route = s.router.match(*method, path, request.path_params))) {''',
     '''        } else if (!method || !(route = s.router.match(*method, path, request.path_params))) {''',
     'compass.serve.tests', '[http]'),
    ('server: handler on the I/O thread', S + 'app/http_server.cpp',
     '''        co_return co_await asio::co_spawn(
            *s.workers,
            [&]() -> asio::awaitable<domain::http_response> {
                co_return co_await route.handler(request);
            },
            asio::use_awaitable);''',
     '        co_return co_await route.handler(request);', 'compass.serve.tests', '[http]'),
    ('server: no connection cap', S + 'app/http_server.cpp',
     'if (s.open >= s.options.max_connections) {', 'if (false) {', 'compass.serve.tests', '[http]'),
    ('server: keep-alive while stopping', S + 'app/http_server.cpp',
     'head.keep_alive() && body_read && !s.stopping', 'head.keep_alive() && body_read', 'compass.serve.tests', '[http]'),
    ('fixture: socket directory left open', 'projects/compass.testing/src/database/scoped_cluster.cpp',
     '    fs::permissions(socket_, fs::perms::owner_all, fs::perm_options::replace);\n', '',
     'compass.testing.tests', '[database]'),
    ('fixture: socket file left open', 'projects/compass.testing/src/database/scoped_cluster.cpp',
     '             << "unix_socket_permissions = 0700\\n"\n', '',
     'compass.testing.tests', '[database]'),
    ('pool: broken connection kept', S + 'app/service.cpp',
     '    if (c_->broken())\n        return;\n', '', None, None),
]

only = sys.argv[1:]
for name, path, old, new, target, tag in mutations:
    if only and not any(o in name for o in only):
        continue
    if target is None:
        continue
    full = W + '/' + path
    original = open(full).read()
    if original.count(old) != 1:
        print(f'SKIP  {name}: the text to mutate is not found once')
        continue
    try:
        open(full, 'w').write(original.replace(old, new))
        b = subprocess.run(['cmake', '--build', '--preset', 'linux-clang-release-ninja', '-j2',
                            '--target', target], cwd=W, capture_output=True, text=True)
        if b.returncode != 0:
            print(f'BUILD {name}: does not compile')
            continue
        t = subprocess.run([BIN + target, tag], capture_output=True, text=True, timeout=600)
        print(('CAUGHT  ' if t.returncode != 0 else 'SURVIVED') + f' {name}', flush=True)
    finally:
        open(full, 'w').write(original)
