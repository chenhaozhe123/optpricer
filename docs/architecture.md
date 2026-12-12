# Architecture

This document describes the layering, dependency rules, performance architecture,
key design decisions, and the roadmap for the ticker-plant extension.

---

## 1. Layering

The project follows Clean Architecture with four layers:

| Layer | Directory | Responsibility | Allowed dependencies |
|---|---|---|---|
| Domain | `include/optpricer/domain/`, `src/domain/` | Pure math, `IPricingEngine`, `ThreadPool`, `OptionInput`, `PricingResult` | C++ standard library only |
| Application | `include/optpricer/application/`, `src/application/` | `PricingService`, `BatchService` orchestration | Domain, Infrastructure interfaces |
| Infrastructure | `include/optpricer/infrastructure/`, `src/infrastructure/` | CSV parser, SQLite repository | Domain, system libs (`sqlite3`) |
| CLI | `src/main.cpp` | CLI11 wiring, stdout/stderr routing | Application, Infrastructure |

### Dependency rule

Dependencies point inward only:

```text
CLI  ──►  Application  ──►  Domain
                │
                ▼
         Infrastructure
```

---

## 2. Performance Architecture & Design Decisions

`optpricer` targets high-throughput analytical and Monte Carlo pricing without introducing heavy third-party runtime frameworks into the Domain layer.

### 2.1 Domain Hot-Path Optimization (`BlackScholesEngine`)
- **Problem**: Naive Black-Scholes + Greeks formulas evaluate `norm_cdf(d1)` twice, `norm_cdf(d2)` up to three times, and `norm_pdf(d1)` three times per option.
- **Design**: `BlackScholesEngine::price` computes `cdf_d1`, `cdf_d2`, and `pdf_d1` once and reuses them across price and all five Greeks ($\Delta, \Gamma, \nu, \Theta, \rho$), using `1.0 - cdf` symmetry for Put options.

### 2.2 Parallel Monte Carlo with Reusable `ThreadPool` (`MonteCarloEngine`)
- **Problem**: Spawning and joining `std::thread` inside `price()` incurs OS thread creation overhead on every pricing call, dominating latency for repeated or batched evaluations.
- **Design**:
  - `domain::ThreadPool` (`include/optpricer/domain/thread_pool.hpp`) maintains a persistent pool of worker threads using only C++20 standard library primitives (`std::thread`, `std::mutex`, `std::condition_variable`, `std::packaged_task`).
  - When `threads == 1`, `MonteCarloEngine::price` takes a lock-free inline fast path on the caller thread.
  - When `threads > 1`, work is partitioned across workers; each worker uses a stack-local `Xoshiro256Plus` PRNG seeded deterministically via SplitMix64 (`seed + t * 7919u`) and processes paths in `kBatchSize = 64` stack batches so `std::exp` and payoff loops are SIMD-friendly, accumulating into a local register before writing a single `double` to `partial[t]`.
  - Antithetic variates (`z` and `-z`) are enabled by default to reduce estimator variance without extra normal-distribution draws.

### 2.3 Streaming Parsing & Zero-DOM JSONL Serialization (`CsvParser`, `BatchService`)
- **Design**: `CsvParser::parse_stream()` streams CSV files line-by-line without buffering the whole file in memory, parsing numeric fields with `std::from_chars` over `std::string_view` and reusing a pre-reserved `std::vector<std::string_view>` via `split_into()`. `BatchService::process_csv()` formats JSONL directly into a single reusable `std::string` buffer via `std::to_chars`, eliminating per-row `nlohmann::json` DOM heap allocations.

### 2.4 High-Throughput SQLite Persistence (`SqliteRepository`)
- **Design**:
  - `PRAGMA journal_mode=WAL;` and `PRAGMA synchronous=NORMAL;` allow concurrent reads and reduce fsync overhead.
  - Composite index `(instrument, created_at DESC, id DESC)` supports `query_by_instrument` without extra sorting and breaks ties within the same second deterministically.
  - `SqliteRepository::save_result` prepares `INSERT INTO pricing_results ...` once and reuses the `sqlite3_stmt*` handle via `sqlite3_reset` / `sqlite3_clear_bindings`.
  - `BatchService::process_csv` wraps the entire batch in a single explicit transaction (`BEGIN TRANSACTION;` ... `COMMIT;` / `ROLLBACK;`).

### 2.5 Measured CI Baseline (`optpricer_bench`, Ubuntu 24.04 Release)
Observed on GitHub Actions (`4 x 3.29 GHz` runner, `-DCMAKE_BUILD_TYPE=Release`):
- `BM_BlackScholes`: **43.6 ns/op** (~23.0M options/s)
- `BM_ImpliedVol`: **141 ns/op** (~7.1M solves/s)
- `BM_MonteCarlo_ThreadScaling/1` (100k paths): **1.45 ms** (~68.9M paths/s)
- `BM_MonteCarlo_ThreadScaling/2` (100k paths): **0.76 ms** (1.90x wall-time speedup)
- `BM_MonteCarlo_ThreadScaling/4` (100k paths): **0.66 ms** (2.19x wall-time speedup)
- `BM_CsvParser` (1000 rows): **180.5 µs** (~5.54M rows/s)

---

## 3. Roadmap (Ticker-Plant Extension)

1. **Streaming Batch Pipeline**: Process CSV lines in a streaming producer-consumer pipeline so large files do not require buffering all `OptionInput` structs in memory.
2. **SIMD / Vectorized Monte Carlo**: Replace `std::normal_distribution` + scalar `std::exp` with batched Ziggurat normal generation and SIMD-friendly `exp` loops.
3. **Lock-Free Market Data Feed Adapter**: Add an Infrastructure adapter consuming live tick updates into a SPSC ring buffer feeding `PricingService`.
4. **PostgreSQL Repository**: Implement an alternative repository targeting `sql/schema.sql` for multi-node deployments.
