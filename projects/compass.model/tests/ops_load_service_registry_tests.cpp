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
#include <string>
#include <catch2/catch_test_macros.hpp>
#include "load_fixture.hpp"

/*
 * The expected value is what ores.codegen.core.load_model returned for the
 * same document.
 */
TEST_CASE("a service registry loads as ores.codegen loads it", "[model][service_registry]") {
    compass::model::tests::checkout c;
    c.add_modeling_documents();
    c.add("projects/modeling/service_registry.org", R"org(#+title: service_registry
#+type: ores.codegen.service_registry

* ores.demo.service
:PROPERTIES:
:psql_var:     demo_service
:replicas:     2
:enabled:      False
:depends_on:   ores.iam.service, ores.nats
:description:  The demo service.
:END:

** DML prefixes

- ores_demo_
- ores_misc_

** Select tables

- schema=public, table=ores_iam_accounts_tbl
- junk

** Extra args

- --verbose

* Not a service

Prose only.
)org");
    CHECK(c.load_json("projects/modeling/service_registry.org") == R"json({
  "service_registry": {
    "services": [
      {
        "depends_on": [
          "ores.iam.service",
          "ores.nats"
        ],
        "description": "The demo service.",
        "dml_prefixes": [
          {
            "prefix": "ores_demo_"
          },
          {
            "prefix": "ores_misc_"
          }
        ],
        "enabled": false,
        "execute_prefixes": [],
        "extra_args": [
          "--verbose"
        ],
        "name": "ores.demo.service",
        "placed_secrets": [],
        "psql_var": "demo_service",
        "publisher_keys": [],
        "replicas": 2,
        "select_prefixes": [],
        "select_tables": [
          {
            "schema": "public",
            "table": "ores_iam_accounts_tbl"
          }
        ]
      }
    ]
  }
}
)json");
}

TEST_CASE("a registry entry loads its account, vault and runtime fields, "
    "and its lists in the order written", "[model][service_registry]") {
    compass::model::tests::checkout c;
    c.add_modeling_documents();
    c.add("projects/modeling/service_registry.org", R"org(#+title: service_registry
#+type: ores.codegen.service_registry

* ores.iam.service
:PROPERTIES:
:psql_var:    iam_service
:env_key:     IAM_SERVICE
:iam_role:    IamService
:display_name: IAM Service
:summary:     Signs people in.
:email:       iam_service@system.ores
:role:        Iam
:replicas:    1
:depends_on:  ores.vault.service, ores.nats
:END:

* ores.test.provider
:PROPERTIES:
:replicas:    1
:enabled:     false
:runtime:     script
:entry_point: build/scripts/test_oidc_provider.py
:END:

** Extra args

- --port {provider_port}
- --email person@example.com

* ores.marketdata.official
:PROPERTIES:
:email:       marketdata_official@system.ores
:account_var: marketdata_official_user
:password_secret: services/marketdata_official_password
:vault_consumer: marketdata_official
:publisher_keys: banxico_api_key, bcch_user, bcch_password, riksbank_api_key
:placed_secrets: rates, , identity_providers
:replicas:    1
:depends_on:  ores.marketdata.service
:END:
)org");
    CHECK(c.load_json("projects/modeling/service_registry.org") == R"json({
  "service_registry": {
    "services": [
      {
        "depends_on": [
          "ores.vault.service",
          "ores.nats"
        ],
        "display_name": "IAM Service",
        "dml_prefixes": [],
        "email": "iam_service@system.ores",
        "enabled": true,
        "env_key": "IAM_SERVICE",
        "execute_prefixes": [],
        "extra_args": [],
        "iam_role": "IamService",
        "name": "ores.iam.service",
        "placed_secrets": [],
        "psql_var": "iam_service",
        "publisher_keys": [],
        "replicas": 1,
        "role": "Iam",
        "select_prefixes": [],
        "select_tables": [],
        "summary": "Signs people in."
      },
      {
        "depends_on": [],
        "dml_prefixes": [],
        "enabled": false,
        "entry_point": "build/scripts/test_oidc_provider.py",
        "execute_prefixes": [],
        "extra_args": [
          "--port {provider_port}",
          "--email person@example.com"
        ],
        "name": "ores.test.provider",
        "placed_secrets": [],
        "publisher_keys": [],
        "replicas": 1,
        "runtime": "script",
        "select_prefixes": [],
        "select_tables": []
      },
      {
        "account_var": "marketdata_official_user",
        "depends_on": [
          "ores.marketdata.service"
        ],
        "dml_prefixes": [],
        "email": "marketdata_official@system.ores",
        "enabled": true,
        "execute_prefixes": [],
        "extra_args": [],
        "name": "ores.marketdata.official",
        "password_secret": "services/marketdata_official_password",
        "placed_secrets": [
          "rates",
          "identity_providers"
        ],
        "publisher_keys": [
          "banxico_api_key",
          "bcch_user",
          "bcch_password",
          "riksbank_api_key"
        ],
        "replicas": 1,
        "select_prefixes": [],
        "select_tables": [],
        "vault_consumer": "marketdata_official"
      }
    ]
  }
}
)json");
}

TEST_CASE("a prefix carries the comment written directly above its bullet",
    "[model][service_registry]") {
    compass::model::tests::checkout c;
    c.add_modeling_documents();
    c.add("projects/modeling/service_registry.org", R"org(#+title: service_registry
#+type: ores.codegen.service_registry

* ores.iam.service
:PROPERTIES:
:replicas:    1
:END:

** DML prefixes

# Its own tables.
- ores_iam_

- ores_geo_

** Select prefixes

# Reads the tenant's own images,
#   then the template.
- ores_assets_
# Parted from its bullet by a blank line.

- ores_refdata_
Prose is not a comment.
- ores_dq_

** Execute prefixes

#+begin_comment
A comment block is not a comment line.
#+end_comment
- ores_assets_get_
)org");
    CHECK(c.load_json("projects/modeling/service_registry.org") == R"json({
  "service_registry": {
    "services": [
      {
        "depends_on": [],
        "dml_prefixes": [
          {
            "comment": "Its own tables.",
            "prefix": "ores_iam_"
          },
          {
            "prefix": "ores_geo_"
          }
        ],
        "enabled": true,
        "execute_prefixes": [
          {
            "prefix": "ores_assets_get_"
          }
        ],
        "extra_args": [],
        "name": "ores.iam.service",
        "placed_secrets": [],
        "publisher_keys": [],
        "replicas": 1,
        "select_prefixes": [
          {
            "comment": "Reads the tenant's own images, then the template.",
            "prefix": "ores_assets_"
          },
          {
            "prefix": "ores_refdata_"
          },
          {
            "prefix": "ores_dq_"
          }
        ],
        "select_tables": []
      }
    ]
  }
}
)json");
}
