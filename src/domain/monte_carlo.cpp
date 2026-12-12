#include "optpricer/domain/monte_carlo.hpp"
#include <algorithm>
#include <cmath>
#include <future>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace optpricer::domain {

namespace {
void validate(const OptionInput& in) {
    if (!(in.spot > 0.0) || !(in.strike > 0.0)) {
        throw std::invalid_argument("spot and strike must be positive");
    }
    if (!(in.time_to_maturity > 0.0)) {
        throw std::invalid_argument("time_to_maturity must be positive");
    }
    if (!(in.volatility > 0.0)) {
        throw std::invalid_argument("volatility must be positive");
    }
}

double simulate_chunk(std::size_t n,
                      unsigned int seed,
                      OptionType type,
                      double S,
                      double K,
                      double drift,
                      double vol_sqrtT,
                      bool antithetic) {
    // Thread-local PRNG instance with deterministic per-chunk seed.
    std::mt19937_64 rng(seed);
    std::normal_distribution<double> normal(0.0, 1.0);
    double acc = 0.0;

    auto payoff = [type, S, K](double log_terminal) -> double {
        const double ST = S * std::exp(log_terminal);
        return type == OptionType::Call ? std::max(ST - K, 0.0)
                                        : std::max(K - ST, 0.0);
    };

    if (antithetic) {
        const std::size_t pairs = n / 2;
        for (std::size_t i = 0; i < pairs; ++i) {
            const double z = normal(rng);
            acc += payoff(drift + vol_sqrtT * z)
                 + payoff(drift - vol_sqrtT * z);
        }
        if (n % 2 == 1) {
            acc += payoff(drift + vol_sqrtT * normal(rng));
        }
    } else {
        for (std::size_t i = 0; i < n; ++i) {
            acc += payoff(drift + vol_sqrtT * normal(rng));
        }
    }
    return acc;
}
}  // namespace

MonteCarloEngine::MonteCarloEngine(MonteCarloConfig config) : config_(config) {
    if (config_.paths == 0) throw std::invalid_argument("paths must be > 0");
    if (config_.threads == 0) {
        config_.threads = std::thread::hardware_concurrency();
        if (config_.threads == 0) config_.threads = 1;
    }
    if (config_.threads > 1) {
        pool_ = std::make_shared<ThreadPool>(config_.threads);
    }
}

PricingResult MonteCarloEngine::price(const OptionInput& in) const {
    validate(in);
    const double S = in.spot, K = in.strike, T = in.time_to_maturity;
    const double r = in.risk_free_rate, sigma = in.volatility;
    const double drift = (r - 0.5 * sigma * sigma) * T;
    const double vol_sqrtT = sigma * std::sqrt(T);
    const double df = std::exp(-r * T);

    const std::size_t n_threads = config_.threads;
    double total = 0.0;

    if (n_threads == 1 || !pool_) {
        // Fast path: execute directly on caller thread without synchronization overhead.
        total = simulate_chunk(config_.paths, config_.seed, in.type, S, K,
                               drift, vol_sqrtT, config_.antithetic);
    } else {
        const std::size_t per_thread = config_.paths / n_threads;
        const std::size_t remainder = config_.paths % n_threads;

        std::vector<double> partial(n_threads, 0.0);
        std::vector<std::future<void>> futures;
        futures.reserve(n_threads);

        for (std::size_t t = 0; t < n_threads; ++t) {
            const std::size_t n = per_thread + (t < remainder ? 1 : 0);
            const unsigned int seed = config_.seed + static_cast<unsigned int>(t) * 7919u;
            futures.push_back(pool_->submit([&, t, n, seed]() {
                partial[t] = simulate_chunk(n, seed, in.type, S, K,
                                            drift, vol_sqrtT, config_.antithetic);
            }));
        }
        for (auto& f : futures) f.get();
        for (double v : partial) total += v;
    }

    PricingResult res;
    res.instrument = in.instrument;
    res.price = df * (total / static_cast<double>(config_.paths));
    return res;
}

}  // namespace optpricer::domain
