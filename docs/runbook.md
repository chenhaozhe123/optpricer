# Operational Runbook (`runbook.md`)

This runbook covers building, testing, running, benchmarking, and troubleshooting `optpricer` in local and CI/containerized environments.

---

## 1. Prerequisites

- **C++20 compiler**: GCC 11+, Clang 14+, or MSVC 19.30+
- **CMake**: `>= 3.20`
- **System dependency**: `libsqlite3-dev` (runtime: `libsqlite3-0`)
- **Network access on first configure** (for CMake `FetchContent`: `CLI11 v2.4.1`, `nlohmann/json v3.11.3`, `Google Benchmark v1.8.3`, `GoogleTest v1.14.0`)
- **Optional**: Docker (`24.0+`) and Doxygen

On Ubuntu/Debian:
```bash
sudo apt-get update && sudo apt-get install -y build-essential cmake git libsqlite3-dev
```

---

## 2. Build & Verification

### Release Build (Required for Performance)
Always build with `-DCMAKE_BUILD_TYPE=Release` so the compiler enables `-O3` optimizations (add `-DOPTPRICER_NATIVE_ARCH=ON -DOPTPRICER_ENABLE_LTO=ON` for local machine-specific tuning):
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

### Run Unit Tests
```bash
ctest --test-dir build --output-on-failure
```

### Run Performance Benchmarks
```bash
./build/optpricer_bench
```
To filter a specific benchmark (e.g., thread scaling):
```bash
./build/optpricer_bench --benchmark_filter=BM_MonteCarlo_ThreadScaling
```

### Build & Smoke-Test Docker Image
```bash
docker build -t optpricer:local .
docker run --rm optpricer:local price --spot 100 --strike 100 --ttm 1 --rate 0.05 --vol 0.2
```

---

## 3. CLI Operations Guide

Global options:
- `--db <path>`: Path to SQLite database (default: `optpricer.db`)
- `--json`: Emit JSONL output to `stdout` on `price`, `iv`, `mc`, and `query` (`batch` always emits JSONL)
- `--version`: Print version (`0.1.0`)

### 3.1 Single Option Pricing (`price`)
```bash
./build/optpricer price --instrument AAPL --type C --spot 100 --strike 100 --ttm 1.0 --rate 0.05 --vol 0.2
```
American Put via CRR Binomial Tree:
```bash
./build/optpricer price --engine binomial --style american --steps 300 --type P --spot 90 --strike 100 --ttm 1.0 --rate 0.08 --vol 0.2
```

### 3.2 Batch CSV Pricing (`batch`)
`stdout` receives one JSONL record per priced option; `stderr` receives per-line CSV errors and final summary (`processed=... errors=...`).
```bash
./build/optpricer batch --csv examples/sample_options.csv
```
With SQLite persistence enabled:
```bash
./build/optpricer --db optpricer.db batch --csv examples/sample_options.csv --persist
```
Using Monte Carlo engine for batch pricing:
```bash
./build/optpricer batch --csv examples/sample_options.csv --engine mc --paths 100000 --threads 4
```
Parallel batch implied volatility calculation:
```bash
./build/optpricer batch --csv examples/sample_options.csv --mode iv --threads 4
```

### 3.3 Implied Volatility (`iv`)
```bash
./build/optpricer iv --type C --spot 100 --strike 100 --ttm 1.0 --rate 0.05 --market-price 10.4506
```

### 3.4 Monte Carlo Pricing (`mc`)
`--threads 0` automatically uses `std::thread::hardware_concurrency()`.
```bash
./build/optpricer mc --type C --spot 100 --strike 100 --ttm 1.0 --rate 0.05 --vol 0.2 --paths 200000 --threads 4
```
Multi-step Asian & Barrier options (with `--greeks` and `--dividend`):
```bash
./build/optpricer mc --payoff asian --steps 64 --type C --spot 100 --strike 100 --ttm 1.0 --rate 0.05 --vol 0.2 --dividend 0.02 --paths 100000 --greeks
./build/optpricer mc --payoff down-out --barrier 85 --steps 50 --type C --spot 100 --strike 100 --ttm 1.0 --rate 0.05 --vol 0.25 --paths 100000
```

### 3.5 Query Persisted Results (`query`)
Returns up to 100 most recent rows for the specified instrument:
```bash
./build/optpricer --db optpricer.db query --instrument AAPL
```

---

## 4. Performance Tuning

- **Compiler optimization**: Never benchmark a `Debug` build; `Release` enables `-O3` and inlines `norm_cdf`/`norm_pdf` and payoff lambdas.
- **Monte Carlo threads**: Match `--threads` to physical CPU cores (`--threads 0` auto-detects). For small path counts (`< 10,000`), `--threads 1` avoids thread-pool dispatch overhead.
- **Batch persistence**: Always use `--persist` with a single `batch` invocation rather than calling `price` in a shell loop; `BatchService` wraps the entire CSV in a single SQLite transaction (`BEGIN`/`COMMIT`) with `WAL` mode and a reused prepared statement.

---

## 5. Troubleshooting

| Symptom | Likely Cause | Resolution |
|---|---|---|
| `CMake Error: Could NOT find SQLite3` | `libsqlite3-dev` not installed | Install `libsqlite3-dev` (Ubuntu/Debian) or `sqlite3` dev headers. |
| `sqlite: database is locked` | Concurrent writer or stale WAL lock | Ensure only one writer accesses the `.db` file at a time; keep `.db-wal` and `.db-shm` alongside `.db`. |
| `error: spot and strike must be positive` | Invalid domain parameter (`<= 0`) | Check input flags or CSV columns (`spot`, `strike`, `ttm`, `volatility` must all be `> 0`). |
| `converged=false` in `iv` subcommand | Market price outside arbitrage bounds or near-zero vega | Verify `market_price` is strictly above intrinsic value and below spot (for calls). |
| `csv line N: numeric parse failure` | Non-numeric field or whitespace around numbers | `std::from_chars` does not skip leading spaces; ensure clean comma-separated values. |
