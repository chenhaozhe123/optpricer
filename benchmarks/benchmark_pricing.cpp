#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/domain/implied_vol.hpp"
#include "optpricer/domain/monte_carlo.hpp"
#include "optpricer/infrastructure/csv_parser.hpp"
#include <benchmark/benchmark.h>
#include <sstream>
#include <string>

using namespace optpricer::domain;
using namespace optpricer::infrastructure;

static void BM_BlackScholes(benchmark::State& state) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine engine;
    for (auto _ : state) {
        benchmark::DoNotOptimize(engine.price(in));
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_BlackScholes);

static void BM_ImpliedVol(benchmark::State& state) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 10.450583572185565};
    for (auto _ : state) {
        benchmark::DoNotOptimize(implied_volatility_newton(in));
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_ImpliedVol);

static void BM_MonteCarlo_ThreadScaling(benchmark::State& state) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    MonteCarloConfig cfg;
    cfg.paths = 100000;
    cfg.threads = static_cast<std::size_t>(state.range(0));
    MonteCarloEngine engine(cfg);
    for (auto _ : state) {
        benchmark::DoNotOptimize(engine.price(in));
    }
    state.SetItemsProcessed(state.iterations() * static_cast<int64_t>(cfg.paths));
}
BENCHMARK(BM_MonteCarlo_ThreadScaling)->Arg(1)->Arg(2)->Arg(4)->UseRealTime();

static void BM_CsvParser(benchmark::State& state) {
    std::string payload = "instrument,type,spot,strike,ttm,rate,volatility,market_price\n";
    for (int i = 0; i < 1000; ++i) {
        payload += "AAPL,C,100.0,100.0,1.0,0.05,0.2,10.45\n";
    }
    CsvParser parser;
    for (auto _ : state) {
        std::istringstream iss(payload);
        benchmark::DoNotOptimize(parser.parse(iss));
    }
    state.SetItemsProcessed(state.iterations() * 1000);
}
BENCHMARK(BM_CsvParser);

BENCHMARK_MAIN();
