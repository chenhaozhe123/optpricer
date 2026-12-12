#pragma once
#include <string>

namespace optpricer::domain {

struct Greeks {
    double delta{0.0};
    double gamma{0.0};
    double vega{0.0};
    double theta{0.0};
    double rho{0.0};
};

struct PricingResult {
    std::string instrument;
    double price{0.0};
    double std_error{0.0};
    double implied_volatility{0.0};
    Greeks greeks{};
};

}  // namespace optpricer::domain
