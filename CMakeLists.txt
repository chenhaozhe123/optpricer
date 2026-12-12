cmake_minimum_required(VERSION 3.20)
project(optpricer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPTPRICER_BUILD_TESTS "Build unit tests" ON)
option(OPTPRICER_NATIVE_ARCH "Enable -march=native for Release builds" OFF)
option(OPTPRICER_ENABLE_LTO "Enable Link-Time Optimization (LTO)" OFF)

include(FetchContent)

# CLI11 (header-only)
FetchContent_Declare(cli11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG v2.4.1)
FetchContent_MakeAvailable(cli11)

# nlohmann/json (header-only)
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3)
FetchContent_MakeAvailable(nlohmann_json)

# Google Benchmark
FetchContent_Declare(
  benchmark
  GIT_REPOSITORY https://github.com/google/benchmark.git
  GIT_TAG v1.8.3
)
set(BENCHMARK_ENABLE_TESTING OFF)
FetchContent_MakeAvailable(benchmark)

find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)

add_library(optpricer_core
  src/domain/binomial_tree.cpp
  src/domain/black_scholes.cpp
  src/domain/implied_vol.cpp
  src/domain/monte_carlo.cpp
  src/domain/thread_pool.cpp
  src/application/pricing_service.cpp
  src/application/batch_service.cpp
  src/infrastructure/csv_parser.cpp
  src/infrastructure/sqlite_repository.cpp)
target_include_directories(optpricer_core PUBLIC include)
target_link_libraries(optpricer_core PUBLIC
  nlohmann_json::nlohmann_json
  SQLite::SQLite3
  Threads::Threads)
target_compile_options(optpricer_core PRIVATE -Wall -Wextra -Wpedantic)
if(OPTPRICER_NATIVE_ARCH AND CMAKE_BUILD_TYPE STREQUAL "Release")
  target_compile_options(optpricer_core PRIVATE -march=native)
endif()
if(OPTPRICER_ENABLE_LTO)
  set_property(TARGET optpricer_core PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

add_executable(optpricer src/main.cpp)
target_link_libraries(optpricer PRIVATE optpricer_core CLI11::CLI11)

if(OPTPRICER_BUILD_TESTS)
  enable_testing()
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0)
  FetchContent_MakeAvailable(googletest)

  add_executable(optpricer_tests
    tests/test_binomial_tree.cpp
    tests/test_black_scholes.cpp
    tests/test_implied_vol.cpp
    tests/test_monte_carlo.cpp
    tests/test_csv_parser.cpp
    tests/test_sqlite_repository.cpp
    tests/test_batch_service.cpp)
  target_link_libraries(optpricer_tests PRIVATE optpricer_core GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(optpricer_tests)

# Benchmarks
add_executable(optpricer_bench benchmarks/benchmark_pricing.cpp)
target_link_libraries(optpricer_bench PRIVATE optpricer_core benchmark::benchmark)

endif()
