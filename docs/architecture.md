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
  - When `threads > 1`, work is partitioned across workers; each worker uses a stack-local `std::mt19937_64` seeded deterministically (`seed + t * 7919u`) and accumulates into a local register before writing a single `double` to `partial[t]`, eliminating false sharing and lock contention.
  - Antithetic variates (`z` and `-z`) are enabled by default to reduce estimator variance without extra normal-distribution draws.

### 2.3 Zero-Allocation Parsing (`CsvParser`)
- **Design**: `CsvParser` parses numeric fields using `std::from_chars` over `std::string_view` (locale-independent, no heap allocations, no exceptions on bad numbers) and reuses a pre-reserved `std::vector<std::string_view>` across all rows via `split_into()`.

### 2.4 High-Throughput SQLite Persistence (`SqliteRepository`)
- **Design**:
  - `PRAGMA journal_mode=WAL;` and `PRAGMA synchronous=NORMAL;` allow concurrent reads and reduce fsync overhead.
  - `SqliteRepository::save_result` prepares `INSERT INTO pricing_results ...` once and reuses the `sqlite3_stmt*` handle via `sqlite3_reset` / `sqlite3_clear_bindings`.
  - `BatchService::process_csv` wraps the entire batch in a single explicit transaction (`BEGIN TRANSACTION;` ... `COMMIT;` / `ROLLBACK;`).

---

## 3. Roadmap (Ticker-Plant Extension)

1. **Streaming Batch Pipeline**: Process CSV lines in a streaming producer-consumer pipeline so large files do not require buffering all `OptionInput` structs in memory.
2. **SIMD / Vectorized Monte Carlo**: Replace `std::normal_distribution` + scalar `std::exp` with batched Ziggurat normal generation and SIMD-friendly `exp` loops.
3. **Lock-Free Market Data Feed Adapter**: Add an Infrastructure adapter consuming live tick updates into a SPSC ring buffer feeding `PricingService`.
4. **PostgreSQL Repository**: Implement an alternative repository targeting `sql/schema.sql` for multi-node deployments.
