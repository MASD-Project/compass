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
#include "compass.db/ops/migrations.hpp"

#include <array>

namespace compass::db::ops {

namespace {

constexpr std::string_view bookkeeping = R"sql(
CREATE SCHEMA IF NOT EXISTS compass;
CREATE TABLE IF NOT EXISTS compass.migration (
    version integer PRIMARY KEY,
    name text NOT NULL,
    applied_at timestamptz NOT NULL DEFAULT now()
);
CREATE TABLE IF NOT EXISTS compass.setting (
    key text PRIMARY KEY,
    value text NOT NULL
);
)sql";

constexpr std::string_view create_schemas = R"sql(
CREATE SCHEMA corpus;

CREATE TABLE corpus.document (
    hash bytea PRIMARY KEY,
    org_id text,
    title text,
    description text,
    type text,
    level text,
    audience text,
    created text,
    updated text,
    tags text[] NOT NULL DEFAULT '{}',
    keywords jsonb NOT NULL DEFAULT '{}',
    properties jsonb NOT NULL DEFAULT '{}',
    source text NOT NULL,
    loaded_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX document_org_id ON corpus.document (org_id);
CREATE INDEX document_type ON corpus.document (type);
CREATE INDEX document_level ON corpus.document (level);
CREATE INDEX document_audience ON corpus.document (audience);
CREATE INDEX document_tags ON corpus.document USING gin (tags);
CREATE INDEX document_keywords ON corpus.document
    USING gin (keywords jsonb_path_ops);
CREATE INDEX document_properties ON corpus.document
    USING gin (properties jsonb_path_ops);

CREATE TABLE corpus.heading (
    hash bytea NOT NULL REFERENCES corpus.document ON DELETE CASCADE,
    ord integer NOT NULL,
    level integer NOT NULL,
    title text NOT NULL,
    path text[] NOT NULL,
    anchor text NOT NULL,
    org_id text,
    todo text,
    priority text,
    tags text[] NOT NULL DEFAULT '{}',
    properties jsonb NOT NULL DEFAULT '{}',
    PRIMARY KEY (hash, ord)
);
CREATE INDEX heading_org_id ON corpus.heading (org_id)
    WHERE org_id IS NOT NULL;

CREATE TABLE corpus.section (
    hash bytea NOT NULL REFERENCES corpus.document ON DELETE CASCADE,
    ord integer NOT NULL,
    heading_ord integer,
    text text NOT NULL,
    tsv tsvector NOT NULL,
    PRIMARY KEY (hash, ord)
);
CREATE INDEX section_tsv ON corpus.section USING gin (tsv);

CREATE TABLE corpus.link (
    hash bytea NOT NULL REFERENCES corpus.document ON DELETE CASCADE,
    ord integer NOT NULL,
    heading_ord integer,
    type text NOT NULL,
    path text NOT NULL,
    target_id text,
    text text NOT NULL,
    PRIMARY KEY (hash, ord)
);
CREATE INDEX link_target_id ON corpus.link (target_id)
    WHERE target_id IS NOT NULL;

CREATE TABLE corpus.environment (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    name text NOT NULL UNIQUE,
    kind text NOT NULL CHECK (kind IN ('worktree', 'branch', 'release')),
    root text,
    head text,
    synced_at timestamptz
);

CREATE TABLE corpus.placement (
    environment bigint NOT NULL
        REFERENCES corpus.environment ON DELETE CASCADE,
    path text NOT NULL,
    hash bytea NOT NULL REFERENCES corpus.document,
    PRIMARY KEY (environment, path)
);
CREATE INDEX placement_hash ON corpus.placement (hash);

CREATE SCHEMA test;

CREATE TABLE test.scenario (
    hash bytea PRIMARY KEY REFERENCES corpus.document ON DELETE CASCADE,
    org_id text,
    title text,
    task_id text,
    story_id text,
    target text,
    environment text,
    definition bytea NOT NULL
);
CREATE INDEX scenario_org_id ON test.scenario (org_id);
CREATE INDEX scenario_story_id ON test.scenario (story_id);

CREATE TABLE test.step (
    hash bytea NOT NULL REFERENCES test.scenario ON DELETE CASCADE,
    ord integer NOT NULL,
    title text NOT NULL,
    body text NOT NULL,
    PRIMARY KEY (hash, ord)
);

CREATE SCHEMA activity;

CREATE TABLE activity.campaign (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    environment text NOT NULL,
    story_id text NOT NULL,
    sprint_id text,
    opened_at timestamptz NOT NULL DEFAULT now(),
    exported_at timestamptz,
    UNIQUE (environment, story_id)
);

CREATE TABLE activity.run (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    campaign bigint NOT NULL REFERENCES activity.campaign,
    scenario_id text NOT NULL,
    definition bytea NOT NULL,
    scenario_hash bytea NOT NULL,
    tester text NOT NULL,
    started_at timestamptz NOT NULL DEFAULT now(),
    finished_at timestamptz,
    outcome text CHECK (outcome IN ('passed', 'failed', 'blocked'))
);
CREATE INDEX run_scenario_hash ON activity.run (scenario_hash);
CREATE INDEX run_scenario_id ON activity.run (scenario_id);

CREATE TABLE activity.step_result (
    run bigint NOT NULL REFERENCES activity.run ON DELETE CASCADE,
    step_ord integer NOT NULL,
    outcome text NOT NULL
        CHECK (outcome IN ('pass', 'fail', 'blocked', 'skipped')),
    notes text,
    PRIMARY KEY (run, step_ord)
);

CREATE TABLE activity.note (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    campaign bigint NOT NULL REFERENCES activity.campaign,
    scenario_id text,
    step_ord integer,
    kind text NOT NULL,
    text text NOT NULL,
    author text NOT NULL,
    created_at timestamptz NOT NULL DEFAULT now(),
    state text NOT NULL DEFAULT 'open'
        CHECK (state IN ('open', 'addressed')),
    reply text,
    addressed_by text,
    addressed_at timestamptz
);

CREATE TABLE activity.attachment (
    hash bytea PRIMARY KEY,
    media_type text NOT NULL,
    bytes bytea NOT NULL
);

CREATE TABLE activity.attached (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    attachment bytea NOT NULL REFERENCES activity.attachment,
    run bigint REFERENCES activity.run ON DELETE CASCADE,
    note bigint REFERENCES activity.note ON DELETE CASCADE,
    step_ord integer,
    caption text,
    CHECK ((run IS NULL) <> (note IS NULL))
);
)sql";

/*
 * A document's state is the State row of its Status table, the first table
 * row that names one. A sprint's members follow the id: links of preambles,
 * the sentence that names a page's parent: a sprint page is in itself, a
 * story or scenario names its sprint, a task names its story. The links are
 * followed backwards from the sprint, through link_target_id, so a sprint
 * costs a few index scans rather than one probe per document.
 */
constexpr std::string_view search_columns = R"sql(
ALTER TABLE corpus.document ADD COLUMN state text GENERATED ALWAYS AS (
    substring(source from '(?n)^[ \t]*\|[ \t]*State[ \t]*\|[ \t]*([^|[:space:]]+)')
) STORED;
CREATE INDEX document_state ON corpus.document (state);

CREATE FUNCTION corpus.sprint_members(environment bigint, sprint text)
RETURNS SETOF bytea LANGUAGE sql STABLE AS $$
    WITH page AS (
        SELECT d.hash FROM corpus.document d
        JOIN corpus.placement p ON p.hash = d.hash
            AND p.environment = sprint_members.environment
        WHERE d.org_id = sprint AND d.type = 'sprint'
    ),
    child AS (
        SELECT l.hash FROM corpus.link l
        WHERE l.target_id = sprint AND l.heading_ord IS NULL
          AND EXISTS (SELECT 1 FROM page)
    ),
    story AS (
        SELECT d.org_id FROM child c
        JOIN corpus.document d ON d.hash = c.hash AND d.type = 'story'
        JOIN corpus.placement p ON p.hash = d.hash
            AND p.environment = sprint_members.environment
        WHERE d.org_id IS NOT NULL
    )
    SELECT hash FROM page
    UNION
    SELECT hash FROM child
    UNION
    SELECT l.hash FROM story s
    JOIN corpus.link l ON l.target_id = s.org_id AND l.heading_ord IS NULL
$$;
)sql";

/*
 * One row per write of the service, a campaign write or a sync: the
 * subject it was made as, the agent that acted for the subject, and what
 * it touched. No write before this migration recorded who made it, so the
 * table starts empty.
 */
constexpr std::string_view action_table = R"sql(
CREATE TABLE activity.action (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    at timestamptz NOT NULL DEFAULT now(),
    operation text NOT NULL CHECK (operation IN ('start_run',
        'record_step_result', 'attach_screenshot', 'add_note',
        'address_note', 'finish_run', 'sync_environment')),
    subject text NOT NULL,
    actor text,
    run bigint REFERENCES activity.run,
    note bigint REFERENCES activity.note,
    step_ord integer,
    attachment bytea REFERENCES activity.attachment,
    environment text
);
CREATE INDEX action_run ON activity.action (run) WHERE run IS NOT NULL;
CREATE INDEX action_note ON activity.action (note) WHERE note IS NOT NULL;
)sql";

/*
 * The distinct words of a section's text. Search's short-section penalty
 * reads it for every matched section, so the database splits the text once,
 * when the row is written, not on each query. Adding the column fills the
 * rows already there.
 */
constexpr std::string_view section_words = R"sql(
ALTER TABLE corpus.section ADD COLUMN words integer GENERATED ALWAYS AS (
    length(to_tsvector('simple'::regconfig, text))
) STORED NOT NULL;
)sql";

constexpr std::string_view clear_step_result = R"sql(
ALTER TABLE activity.action DROP CONSTRAINT action_operation_check;
ALTER TABLE activity.action ADD CONSTRAINT action_operation_check
    CHECK (operation IN ('start_run', 'record_step_result',
        'clear_step_result', 'attach_screenshot', 'add_note',
        'address_note', 'finish_run', 'sync_environment'));
)sql";

// The tables start empty: the next sync of an environment lays it out.
constexpr std::string_view link_graph_layout = R"sql(
CREATE TABLE corpus.layout (
    environment bigint PRIMARY KEY
        REFERENCES corpus.environment ON DELETE CASCADE,
    fingerprint bytea NOT NULL,
    iterations integer NOT NULL,
    settled boolean NOT NULL,
    laid_out_at timestamptz NOT NULL DEFAULT now()
);
CREATE TABLE corpus.position (
    environment bigint NOT NULL
        REFERENCES corpus.environment ON DELETE CASCADE,
    org_id text NOT NULL,
    x double precision NOT NULL,
    y double precision NOT NULL,
    PRIMARY KEY (environment, org_id)
);
)sql";

// The conversations with the agent and their turns, in a schema apart from
// the test campaigns: a transcript is kept for its own sake, not as activity
// that tested the product, and a session outlives its environment.
constexpr std::string_view agent_sessions = R"sql(
CREATE SCHEMA agent;

CREATE TABLE agent.agent_session (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    environment text NOT NULL,
    subject text NOT NULL,
    actor text,
    view_name text NOT NULL,
    title text,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now()
);
CREATE INDEX agent_session_owner ON agent.agent_session (environment, subject, view_name, updated_at);

CREATE TABLE agent.agent_turn (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    session_id bigint NOT NULL REFERENCES agent.agent_session ON DELETE CASCADE,
    ord integer NOT NULL,
    question text NOT NULL,
    asked_at timestamptz NOT NULL,
    retrieval jsonb NOT NULL,
    answer text NOT NULL DEFAULT '',
    thought text NOT NULL DEFAULT '',
    status text NOT NULL DEFAULT 'streaming' CHECK (status IN ('streaming', 'done', 'failed', 'stopped', 'cut')),
    done jsonb,
    failure jsonb,
    model text NOT NULL,
    actor text,
    created_at timestamptz NOT NULL DEFAULT now(),
    updated_at timestamptz NOT NULL DEFAULT now(),
    UNIQUE (session_id, ord)
);
CREATE INDEX agent_turn_streaming ON agent.agent_turn (session_id) WHERE status = 'streaming';
)sql";

// A database that applied migration 7 before it kept the model's reasoning
// gains the column; a fresh one has it already, so this changes nothing
// there. The conversations already recorded stay as they are.
constexpr std::string_view agent_sessions_thought = R"sql(
ALTER TABLE agent.agent_turn ADD COLUMN IF NOT EXISTS thought text NOT NULL DEFAULT '';
)sql";

constexpr std::array all{
    migration{1, "the corpus, test and activity schemas", create_schemas},
    migration{2, "the document state and sprint for search", search_columns},
    migration{3, "who made each write", action_table},
    migration{4, "the word count of each section for search", section_words},
    migration{5, "the clearing of a step's outcome", clear_step_result},
    migration{6, "the layout of the link graph", link_graph_layout},
    migration{7, "the agent's conversations and their turns", agent_sessions},
    migration{8, "the agent turn's thought, for a database that applied the "
        "earlier shape of migration 7", agent_sessions_thought},
};

}

std::span<const migration> migrations() noexcept { return all; }

std::uint32_t known_version() noexcept { return all.back().version; }

std::string_view bookkeeping_sql() noexcept { return bookkeeping; }

}
