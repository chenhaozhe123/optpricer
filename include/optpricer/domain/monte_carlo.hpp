#pragma once
#include "optpricer/domain/i_pricing_engine.hpp"
#include <cstddef>

namespace optpricer::domain {

struct MonteCarloConfig {
    std::size_t paths{100'000};
    std::size_t threads{0};  // 0 = hardware_concurrency
    unsigned int seed{42};
    bool antithetic{true};
};

class MonteCarloEngine final : public IPricingEngine {
public:
    explicit MonteCarloEngine(MonteCarloConfig config);
    PricingResult price(const OptionInput& input) const override;
    const char* name() const override { return "monte-carlo"; }

private:
    MonteCarloConfig config_;
};

}  // namespace optpricer::domain
