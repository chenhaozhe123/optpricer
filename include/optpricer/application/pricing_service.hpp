#pragma once
#include "optpricer/domain/i_pricing_engine.hpp"
#include <memory>

namespace optpricer::application {

class PricingService {
public:
    explicit PricingService(std::shared_ptr<domain::IPricingEngine> engine);
    domain::PricingResult price(const domain::OptionInput& input) const;
    const domain::IPricingEngine& engine() const { return *engine_; }

private:
    std::shared_ptr<domain::IPricingEngine> engine_;
};

}  // namespace optpricer::application
