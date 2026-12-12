#pragma once
#include "optpricer/domain/i_pricing_engine.hpp"
#include "optpricer/domain/thread_pool.hpp"
#include <cstddef>
#include <memory>

namespace optpricer::domain {

struct MonteCarloConfig {
    std::size_t paths{100'000};
    std::size_t steps{1};    // >1 required for Asian and Barrier path-dependent payoffs
    std::size_t threads{0};  // 0 = hardware_concurrency
    unsigned int seed{42};
    bool antithetic{true};
    bool compute_greeks{false};  // Enable CRN finite-difference Delta, Gamma, Vega
};

class MonteCarloEngine final : public IPricingEngine {
public:
    explicit MonteCarloEngine(MonteCarloConfig config);
    PricingResult price(const OptionInput& input) const override;
    const char* name() const override { return "monte-carlo"; }

private:
    MonteCarloConfig config_;
    // Reusable worker pool to avoid OS thread creation overhead across pricing calls.
    std::shared_ptr<ThreadPool> pool_;
};

}  // namespace optpricer::domain
