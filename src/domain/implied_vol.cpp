#include "optpricer/domain/implied_vol.hpp"
#include "optpricer/domain/black_scholes.hpp"
#include <cmath>
#include <stdexcept>

namespace optpricer::domain {

ImpliedVolResult implied_volatility_newton(const OptionInput& input,
                                           double initial_guess,
                                           double tolerance,
                                           int max_iterations) {
    if (!(input.market_price > 0.0)) {
        throw std::invalid_argument("market_price must be positive");
    }
    BlackScholesEngine engine;
    double sigma = initial_guess;
    for (int i = 0; i < max_iterations; ++i) {
        OptionInput priced = input;
        priced.volatility = sigma;
        PricingResult r = engine.price(priced);
        const double diff = r.price - input.market_price;
        if (std::abs(diff) < tolerance) return {sigma, i + 1, true};
        const double vega = r.greeks.vega;
        if (!(vega > 1e-12)) break;
        sigma = sigma - diff / vega;
        if (!(sigma > 0.0)) sigma = 0.5 * initial_guess;
    }
    return {sigma, max_iterations, false};
}

}  // namespace optpricer::domain
