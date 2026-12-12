#pragma once
#include "optpricer/domain/i_pricing_engine.hpp"
#include <cstddef>

namespace optpricer::domain {

struct BinomialConfig {
    std::size_t steps{200};
};

// Cox-Ross-Rubinstein (CRR) binomial tree engine supporting European and American options.
class BinomialTreeEngine final : public IPricingEngine {
public:
    explicit BinomialTreeEngine(BinomialConfig config = {});
    PricingResult price(const OptionInput& input) const override;
    const char* name() const override { return "binomial-crr"; }

private:
    BinomialConfig config_;
};

}  // namespace optpricer::domain
