# AI Agent Guidelines

## Project Purpose
optpricer is a high-performance C++20 option pricing and Monte Carlo simulation engine. It follows Clean Architecture.

## Project Structure
- `include/optpricer/`: Public headers.
  - `domain/`: Pure C++ math and interfaces.
  - `application/`: Service orchestration.
  - `infrastructure/`: CSV and SQLite adapters.
- `src/`: Implementation files.
- `tests/`: GoogleTest unit tests.
- `benchmarks/`: Google Benchmark performance tests.
- `docs/`: Doxygen and architecture documentation.

## Build Commands
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
