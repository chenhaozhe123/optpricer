-- =============================================================================
-- optpricer — PostgreSQL reference schema
--
-- The SQLite persistence layer auto-creates its own table via
-- SqliteRepository::init_schema(). This file is the canonical PostgreSQL
-- reference schema used for:
--   * architecture documentation,
--   * future production storage backend,
--   * EXPLAIN ANALYZE evidence in the benchmark report.
--
-- Conventions:
--   * schema-per-domain: `pricing` for pricing outputs,
--   * every table has a surrogate primary key,
--   * every numeric column has an explicit CHECK constraint,
--   * every query path has a supporting index.
-- =============================================================================

CREATE SCHEMA IF NOT EXISTS pricing;

-- -----------------------------------------------------------------------------
-- pricing.pricing_results
-- One row per (instrument, option inputs, engine output) tuple.
-- -----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS pricing.pricing_results (
    id                BIGSERIAL        PRIMARY KEY,
    instrument        TEXT             NOT NULL CHECK (length(instrument) > 0),
    option_type       TEXT             NOT NULL CHECK (option_type IN ('C', 'P')),

    -- Inputs echoed back so a row is self-describing and reproducible.
    spot              DOUBLE PRECISION NOT NULL CHECK (spot > 0),
    strike            DOUBLE PRECISION NOT NULL CHECK (strike > 0),
    time_to_maturity  DOUBLE PRECISION NOT NULL CHECK (time_to_maturity > 0),
    risk_free_rate    DOUBLE PRECISION NOT NULL,
    volatility        DOUBLE PRECISION NOT NULL CHECK (volatility > 0),

    -- Engine outputs.
    price             DOUBLE PRECISION NOT NULL,
    delta             DOUBLE PRECISION NOT NULL,
    gamma             DOUBLE PRECISION NOT NULL,
    vega              DOUBLE PRECISION NOT NULL,
    theta             DOUBLE PRECISION NOT NULL,
    rho               DOUBLE PRECISION NOT NULL,

    -- Engine metadata for audit and benchmark attribution.
    engine            TEXT             NOT NULL DEFAULT 'black-scholes'
                                       CHECK (engine IN ('black-scholes', 'monte-carlo')),
    paths             BIGINT           NOT NULL DEFAULT 0 CHECK (paths >= 0),
    threads           INTEGER          NOT NULL DEFAULT 0 CHECK (threads >= 0),

    -- Timestamps: created_at is set by the database, not by the client,
    -- so clock skew on the producer does not corrupt audit trails.
    created_at        TIMESTAMPTZ      NOT NULL DEFAULT NOW()
);

-- Hot query path: `query --instrument AAPL` scans by instrument + recency.
CREATE INDEX IF NOT EXISTS idx_pricing_instrument_created_at
    ON pricing.pricing_results (instrument, created_at DESC);

-- Time-range queries for data-quality sweeps and replay.
CREATE INDEX IF NOT EXISTS idx_pricing_created_at
    ON pricing.pricing_results (created_at DESC);

-- Engine attribution queries for the benchmark report.
CREATE INDEX IF NOT EXISTS idx_pricing_engine
    ON pricing.pricing_results (engine);

-- -----------------------------------------------------------------------------
-- pricing.data_quality_incidents
-- One row per detected data-quality violation. Used by `validate-data`
-- and by the fault-injection report.
-- -----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS pricing.data_quality_incidents (
    id           BIGSERIAL        PRIMARY KEY,
    detected_at  TIMESTAMPTZ      NOT NULL DEFAULT NOW(),
    category     TEXT             NOT NULL
                 CHECK (category IN ('completeness', 'format', 'uniqueness',
                                     'logic', 'timeliness', 'accuracy')),
    severity     TEXT             NOT NULL
                 CHECK (severity IN ('info', 'warning', 'error', 'critical')),
    instrument   TEXT,
    detail       TEXT             NOT NULL,
    raw_payload  TEXT
);

CREATE INDEX IF NOT EXISTS idx_dq_incidents_category_detected_at
    ON pricing.data_quality_incidents (category, detected_at DESC);

CREATE INDEX IF NOT EXISTS idx_dq_incidents_severity
    ON pricing.data_quality_incidents (severity);

-- -----------------------------------------------------------------------------
-- pricing.schema_migrations
-- Simple migration ledger. Future migrations append one row each.
-- -----------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS pricing.schema_migrations (
    version     TEXT        PRIMARY KEY,
    applied_at  TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    description TEXT        NOT NULL
);

INSERT INTO pricing.schema_migrations (version, description)
VALUES ('0001_initial', 'Initial pricing_results and data_quality_incidents tables')
ON CONFLICT (version) DO NOTHING;

-- -----------------------------------------------------------------------------
-- Example read-only view used by `query --summary`.
-- -----------------------------------------------------------------------------
CREATE OR REPLACE VIEW pricing.v_latest_by_instrument AS
SELECT DISTINCT ON (instrument)
    instrument,
    option_type,
    spot,
    strike,
    time_to_maturity,
    risk_free_rate,
    volatility,
    price,
    delta,
    gamma,
    vega,
    theta,
    rho,
    engine,
    created_at
FROM pricing.pricing_results
ORDER BY instrument, created_at DESC;
