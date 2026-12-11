#include "optpricer/application/pricing_service.hpp"
#include <stdexcept>

namespace optpricer::application {

PricingService::PricingService(std::shared_ptr<domain::IPricingEngine> engine)
    : engine_(std::move(engine)) {
    if (!engine_) throw std::invalid_argument("engine must not be null");
}

domain::PricingResult PricingService::price(const domain::OptionInput& input) const {
    return engine_->price(input);
}

}  // namespace optpricer::application
