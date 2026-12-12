# Requirements Traceability Matrix (`rtm.md`)

This document defines the **Functional Requirements (FR)** and **Non-Functional / Performance Requirements (NFR)** for `optpricer`, and traces each requirement to its architectural element, source implementation, and automated verification.

---

## 1. Functional Requirements

| ID | Requirement | Architectural Element | Implementation | Verification |
|---|---|---|---|---|
| **FR-01** | Compute analytical European Call/Put prices and first-order/second-order Greeks ($\Delta, \Gamma, \nu, \Theta, \rho$) using Black-Scholes. | Domain (`IPricingEngine` / `BlackScholesEngine`) | `include/optpricer/domain/black_scholes.hpp`, `src/domain/black_scholes.cpp` | `BlackScholes.CallKnownValue`, `BlackScholes.PutKnownValue`, `BlackScholes.PutCallParity` (`tests/test_black_scholes.cpp`) |
| **FR-02** | Validate domain inputs (`spot > 0`, `strike > 0`, `time_to_maturity > 0`, `volatility > 0`) and reject invalid inputs with `std::invalid_argument`. | Domain (`BlackScholesEngine`, `MonteCarloEngine`) | `src/domain/black_scholes.cpp`, `src/domain/monte_carlo.cpp` | `BlackScholes.InvalidInputThrows` (`tests/test_black_scholes.cpp`) |
| **FR-03** | Compute implied volatility from market price via Newton-Raphson root finding with convergence status and iteration count. | Domain (`implied_volatility_newton`) | `include/optpricer/domain/implied_vol.hpp`, `src/domain/implied_vol.cpp` | `ImpliedVol.RoundTrip` (`tests/test_implied_vol.cpp`) |
| **FR-04** | Price European options via Monte Carlo simulation with configurable path count, thread count, PRNG seed, and antithetic variates. | Domain (`MonteCarloEngine`, `ThreadPool`) | `include/optpricer/domain/monte_carlo.hpp`, `src/domain/monte_carlo.cpp`, `src/domain/thread_pool.cpp` | `MonteCarlo.ConvergesToBlackScholes`, `MonteCarlo.Reproducible`, `MonteCarlo.MultiThreadedReproducible` (`tests/test_monte_carlo.cpp`) |
| **FR-05** | Parse CSV option batches, skipping empty lines, collecting valid `OptionInput` records, and reporting per-line parse errors without aborting the batch. | Infrastructure (`CsvParser`) | `include/optpricer/infrastructure/csv_parser.hpp`, `src/infrastructure/csv_parser.cpp` | `CsvParser.ParsesValidRows`, `CsvParser.ReportsBadRows` (`tests/test_csv_parser.cpp`) |
| **FR-06** | Orchestrate batch pricing, emit JSONL records to `stdout` and diagnostics/stats to `stderr`. | Application (`BatchService`, `PricingService`) | `include/optpricer/application/batch_service.hpp`, `src/application/batch_service.cpp` | `optpricer batch --csv examples/sample_options.csv` (CLI smoke check) |
| **FR-07** | Persist pricing results to SQLite and query historical results by instrument name. | Infrastructure (`SqliteRepository`) | `include/optpricer/infrastructure/sqlite_repository.hpp`, `src/infrastructure/sqlite_repository.cpp` | `optpricer batch --persist` & `optpricer query --instrument ...` |
| **FR-08** | Provide a CLI with `price`, `batch`, `iv`, `mc`, and `query` subcommands, plus `--db` and `--version`. | CLI (`CLI11`) | `src/main.cpp` | Docker CI smoke test (`docker run --rm optpricer:ci price ...` in `.github/workflows/ci.yml`) |

---

## 2. Non-Functional & Performance Requirements

| ID | Requirement | Target / Constraint | Architectural & Code Mechanism | Verification |
|---|---|---|---|---|
| **NFR-01** | **Clean Architecture Isolation**: Domain layer must have zero external library dependencies (no SQLite, JSON, CLI11, or I/O). | Pure C++20 STL only in `include/optpricer/domain/` and `src/domain/`. | Dependency inversion via `IPricingEngine`; `CMakeLists.txt` separates domain sources. | Code inspection & `CMakeLists.txt` target structure; `docs/architecture.md` |
| **NFR-02** | **Low-Latency Analytical Pricing**: Minimize transcendental function calls on the Black-Scholes hot path. | Single `norm_cdf(d1)`, `norm_cdf(d2)`, and `norm_pdf(d1)` evaluation per `price()` call (no duplicate `std::erfc`/`std::exp`). | Cached `cdf_d1`, `cdf_d2`, `pdf_d1` in `src/domain/black_scholes.cpp`. | `BM_BlackScholes` (`benchmarks/benchmark_pricing.cpp`) |
| **NFR-03** | **Parallel Monte Carlo Scaling**: Avoid OS thread creation/destruction overhead on repeated Monte Carlo calls and reduce variance. | Persistent worker threads via `ThreadPool`; zero lock contention during path simulation; antithetic variates enabled by default. | `domain::ThreadPool` (`thread_pool.hpp`/`.cpp`), thread-local `std::mt19937_64` with deterministic per-thread seed, fast-path inline execution for `threads == 1`. | `BM_MonteCarlo_ThreadScaling` (`->Arg(1)->Arg(2)->Arg(4)`) (`benchmarks/benchmark_pricing.cpp`) |
| **NFR-04** | **Zero-Allocation Hot-Path Parsing**: Avoid locale-dependent `std::stod` and per-row `std::vector` heap allocations during CSV ingestion. | Use `std::from_chars` over `std::string_view` and reuse a pre-reserved field buffer across lines. | `split_into()` + `to_double()` (`std::from_chars`) in `src/infrastructure/csv_parser.cpp`. | `BM_CsvParser` (`benchmarks/benchmark_pricing.cpp`) |
| **NFR-05** | **High-Throughput Batch Persistence**: Avoid per-row SQLite autocommit fsyncs and SQL re-compilation. | `PRAGMA journal_mode=WAL`, `PRAGMA synchronous=NORMAL`, reused `sqlite3_stmt*` (`sqlite3_reset`), and explicit `BEGIN`/`COMMIT` transaction wrapping the batch. | `SqliteRepository` (`src/infrastructure/sqlite_repository.cpp`) + `BatchService::process_csv` (`src/application/batch_service.cpp`). | Transaction & WAL configuration in `sqlite_repository.cpp` |
| **NFR-06** | **Deterministic Reproducibility**: Repeated Monte Carlo runs with identical `MonteCarloConfig` must produce bit-identical prices across single- and multi-threaded runs. | Exact equality (`EXPECT_DOUBLE_EQ`) for identical `seed`, `paths`, `threads`, and `antithetic` settings. | Deterministic per-worker seed (`seed + t * 7919u`) and fixed reduction order over `partial[t]`. | `MonteCarlo.Reproducible`, `MonteCarlo.MultiThreadedReproducible` (`tests/test_monte_carlo.cpp`) |
