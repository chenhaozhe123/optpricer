#pragma once
#include "optpricer/domain/i_pricing_engine.hpp"

namespace optpricer::domain {

class BlackScholesEngine final : public IPricingEngine {
public:
    PricingResult price(const OptionInput& input) const override;
    const char* name() const override { return "black-scholes"; }
};

}  // namespace optpricer::domain
