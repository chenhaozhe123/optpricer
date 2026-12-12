# optpricer — C++ Option Pricing & Monte Carlo Engine

A high-performance option pricing and Monte Carlo simulation engine built with C++20.
The project follows Clean Architecture: the domain layer is pure C++ with no external
dependencies, the CLI writes JSONL to stdout (`batch` by default, or via `--json` on all subcommands) and diagnostics to stderr, and persistence
uses SQLite with WAL mode, prepared statements, and an explicit enclosing transaction.

All third-party libraries (CLI11, GoogleTest, Google Benchmark, nlohmann/json) are pulled
automatically through CMake `FetchContent`, so **no manual installation is required**
beyond the system `libsqlite3-dev` package.

📖 **[View Full API Documentation](https://chenhaozhe123.github.io/optpricer/)** *(Generated via Doxygen and GitHub Pages)*

---

## Directory Structure

```text
optpricer/
├── CMakeLists.txt                      # Root build script (FetchContent for CLI11 / GTest / Benchmark / json)
├── Dockerfile                          # Multi-stage build (build -> runtime)
├── Doxyfile                            # Doxygen configuration for API documentation
├── README.md                           # This file
├── AGENTS.md                           # Instructions for AI coding agents
├── CLAUDE.md                           # Claude Code specific instruction (imports AGENTS.md)
├── .clang-format                       # Code formatting rules
├── .clang-tidy                         # Static analysis configuration
├── .gitignore                          # Ignore build artifacts and local DB files
│
├── .github/
│   └── workflows/
│       └── ci.yml                      # CI: build -> test -> benchmark -> docker build -> deploy docs
│
├── include/
│   └── optpricer/                      # Public headers (dependency-inversion boundaries)
│       ├── domain/                     # Pure domain layer (no I/O, no SQL, no CLI)
│       │   ├── option_input.hpp
│       │   ├── pricing_result.hpp
│       │   ├── i_pricing_engine.hpp
│       │   ├── black_scholes.hpp
│       │   ├── binomial_tree.hpp
│       │   ├── implied_vol.hpp
│       │   ├── monte_carlo.hpp
│       │   └── thread_pool.hpp
│       ├── application/                # Orchestration services
│       │   ├── pricing_service.hpp
│       │   └── batch_service.hpp
│       └── infrastructure/             # Concrete adapters (CSV, SQLite)
│           ├── csv_parser.hpp
│           └── sqlite_repository.hpp
│
├── src/                                # Implementations
│   ├── domain/
│   ├── application/
│   ├── infrastructure/
│   └── main.cpp                        # CLI wiring via CLI11
│
├── tests/                              # GoogleTest unit tests (ctest-discoverable)
│   ├── test_binomial_tree.cpp
│   ├── test_black_scholes.cpp
│   ├── test_implied_vol.cpp
│   ├── test_monte_carlo.cpp
│   ├── test_csv_parser.cpp
│   ├── test_sqlite_repository.cpp
│   └── test_batch_service.cpp
│
├── benchmarks/                         # Google Benchmark performance tests
│   └── benchmark_pricing.cpp
│
├── examples/
│   └── sample_options.csv              # Sample batch input
│
├── sql/
│   └── schema.sql                      # PostgreSQL reference schema
│
└── docs/
    ├── architecture.md                 # Layering, dependency rule, performance notes, roadmap
    ├── rtm.md                          # Requirements Traceability Matrix
    ├── runbook.md                      # Operational runbook
    └── html/                           # Doxygen output (auto-generated in CI)
```

---

## Features

- **Analytical Black-Scholes (`price`)**: European Call/Put prices and all five Greeks ($\Delta, \Gamma, \nu, \Theta, \rho$) with continuous dividend yield (`--dividend`).
- **CRR Binomial Tree (`price --engine binomial`)**: European and American exercise styles (`--style american`) with tree-derived $\Delta, \Gamma, \Theta$.
- **Monte Carlo Engine (`mc`)**: Vanilla, Arithmetic Asian, and Barrier (`up-out`, `down-out`, `up-in`, `down-in`) payoffs, antithetic variates, standard error, and CRN finite-difference Greeks (`--greeks`).
- **Implied Volatility (`iv` & `batch --mode iv`)**: Hybrid Newton-Raphson + Bisection solver with no-arbitrage bounds check and parallel `ThreadPool` batch solving.
- **SQLite Persistence (`--persist` & `query`)**: WAL mode, prepared statement reuse, and single-transaction batch commits.

---

## Performance & Documentation

- **Domain Hot-Path**: `BlackScholesEngine` caches normal CDF/PDF evaluations to minimize transcendental calls; `MonteCarloEngine` uses antithetic variates, a reusable `ThreadPool`, and stack-local `Xoshiro256Plus` PRNGs in 64-path SIMD-friendly batches to eliminate per-call thread creation overhead.
- **Zero-Allocation Streaming & Serialization**: `CsvParser` streams rows with `std::from_chars` over `std::string_view` and reuses field buffers; `BatchService` formats JSONL directly into a reusable `std::string` buffer via `std::to_chars` without per-row JSON DOM allocations.
- **SQLite Persistence**: `SqliteRepository` enables `WAL` mode, `synchronous=NORMAL`, composite indexing `(instrument, created_at DESC, id DESC)`, prepared statement reuse (`sqlite3_reset`), and single-transaction batching.

See:
- [Architecture](docs/architecture.md) — layering, performance design decisions, and roadmap
- [Requirements Traceability Matrix](docs/rtm.md) — functional & non-functional requirements mapped to code and tests
- [Operational Runbook](docs/runbook.md) — build, CLI usage, benchmarking, and troubleshooting
