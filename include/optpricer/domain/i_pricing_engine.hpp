#pragma once
#include "optpricer/domain/option_input.hpp"
#include "optpricer/domain/pricing_result.hpp"

namespace optpricer::domain {

// Dependency-inversion boundary for all pricing engines.
class IPricingEngine {
public:
    virtual ~IPricingEngine() = default;
    virtual PricingResult price(const OptionInput& input) const = 0;
    virtual const char* name() const = 0;
};

}  // namespace optpricer::domain
