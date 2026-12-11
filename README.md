# optpricer — C++ Option Pricing & Monte Carlo Engine

A high-performance option pricing and Monte Carlo simulation engine built with C++20.
The project follows Clean Architecture: the domain layer is pure C++ with no external
dependencies, the CLI writes JSONL to stdout and diagnostics to stderr, and persistence
uses SQLite with WAL mode, prepared statements, and an explicit enclosing transaction.

All third-party libraries (CLI11, GoogleTest, nlohmann/json) are pulled automatically
through CMake `FetchContent`, so **no manual installation is required** beyond the
system `libsqlite3-dev` package (preinstalled on the GitHub Actions Ubuntu image).

---

## Directory Structure

```text
optpricer/
├── CMakeLists.txt                      # Root build script (FetchContent for CLI11 / GTest / json)
├── Dockerfile                          # Multi-stage build (build -> runtime)
├── README.md                           # This file
├── .clang-format                       # Code formatting rules
├── .clang-tidy                         # Static analysis configuration
├── .gitignore                          # Ignore build artifacts and local DB files
│
├── .github/
│   └── workflows/
│       └── ci.yml                      # CI: build -> test -> docker build -> smoke test
│
├── include/
│   └── optpricer/                      # Public headers (dependency-inversion boundaries)
│       ├── domain/                     # Pure domain layer (no I/O, no SQL, no CLI)
│       │   ├── option_input.hpp
│       │   ├── pricing_result.hpp
│       │   ├── i_pricing_engine.hpp
│       │   ├── black_scholes.hpp
│       │   ├── implied_vol.hpp
│       │   └── monte_carlo.hpp
│       ├── application/                # Orchestration services
│       │   ├── pricing_service.hpp
│       │   └── batch_service.hpp
│       └── infrastructure/             # Concrete adapters (CSV, SQLite)
│           ├── csv_parser.hpp
│           └── sqlite_repository.hpp
│
├── src/                                # Implementations
│   ├── domain/
│   │   ├── black_scholes.cpp
│   │   ├── implied_vol.cpp
│   │   └── monte_carlo.cpp
│   ├── application/
│   │   ├── pricing_service.cpp
│   │   └── batch_service.cpp
│   ├── infrastructure/
│   │   ├── csv_parser.cpp
│   │   └── sqlite_repository.cpp
│   └── main.cpp                        # CLI wiring via CLI11
│
├── tests/                              # GoogleTest unit tests (ctest-discoverable)
│   ├── test_black_scholes.cpp
│   ├── test_implied_vol.cpp
│   ├── test_monte_carlo.cpp
│   └── test_csv_parser.cpp
│
├── examples/
│   └── sample_options.csv              # Sample batch input (3 instruments)
│
├── sql/
│   └── schema.sql                      # PostgreSQL reference schema (SQLite auto-creates)
│
└── docs/
    └── architecture.md                 # Layering, dependency rule, performance notes, roadmap
