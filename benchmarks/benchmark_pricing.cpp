#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/domain/monte_carlo.hpp"
#include <benchmark/benchmark.h>

using namespace optpricer::domain;

static void BM_BlackScholes(benchmark::State& state) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine engine;
    for (auto _ : state) {
        benchmark::DoNotOptimize(engine.price(in));
    }
}
BENCHMARK(BM_BlackScholes);

static void BM_MonteCarlo(benchmark::State& state) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    MonteCarloConfig cfg;
    cfg.paths = 100000;
    cfg.threads = 4;
    MonteCarloEngine engine(cfg);
    for (auto _ : state) {
        benchmark::DoNotOptimize(engine.price(in));
    }
}
BENCHMARK(BM_MonteCarlo);

BENCHMARK_MAIN();
