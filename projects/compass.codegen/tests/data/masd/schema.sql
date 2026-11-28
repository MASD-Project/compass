/* -*-  -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * Licence.
 */
/*
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_sql_schema.sql.mustache
 * To modify, update the template and regenerate.
 */

CREATE SCHEMA corpus;

CREATE TABLE corpus.heading (
    hash bytea NOT NULL,
    ord integer NOT NULL,
    parent_ord integer,
    state text NOT NULL DEFAULT 'closed' CHECK (state IN ('open', 'closed')),
    tags text[] NOT NULL,
    PRIMARY KEY (hash, ord)
);
CREATE INDEX heading_tags ON corpus.heading USING gin (tags) WHERE parent_ord > 0;

CREATE SCHEMA activity;

CREATE TABLE activity.campaign (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    story_id text NOT NULL,
    environment text NOT NULL,
    UNIQUE (environment, story_id)
);

-- activity.run is retained: its rows exist nowhere else, so a change
-- to it needs a migration.
CREATE TABLE activity.run (
    id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    campaign bigint NOT NULL REFERENCES activity.campaign,
    started_at timestamptz NOT NULL DEFAULT now(),
    outcome text CHECK (outcome IN ('passed', 'failed'))
);
CREATE INDEX run_campaign ON activity.run (campaign);

CREATE TABLE activity.attached (
    run bigint NOT NULL REFERENCES activity.run ON DELETE CASCADE
);

CREATE FUNCTION activity.f() RETURNS int LANGUAGE sql AS $$ SELECT 1 $$;
