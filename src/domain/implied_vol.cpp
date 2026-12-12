#include "optpricer/domain/implied_vol.hpp"
#include "optpricer/domain/black_scholes.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace optpricer::domain {

ImpliedVolResult implied_volatility_newton(const OptionInput& input,
                                           double initial_guess,
                                           double tolerance,
                                           int max_iterations) {
    if (!std::isfinite(input.spot) || !(input.spot > 0.0) ||
        !std::isfinite(input.strike) || !(input.strike > 0.0) ||
        !std::isfinite(input.time_to_maturity) || !(input.time_to_maturity > 0.0)) {
        throw std::invalid_argument("spot, strike, and time_to_maturity must be finite and positive");
    }
    if (!std::isfinite(input.risk_free_rate)) {
        throw std::invalid_argument("risk_free_rate must be finite");
    }
    if (!std::isfinite(input.dividend_yield)) {
        throw std::invalid_argument("dividend_yield must be finite");
    }
    if (!std::isfinite(input.market_price) || !(input.market_price > 0.0)) {
        throw std::invalid_argument("market_price must be finite and positive");
    }

    // Check strict European no-arbitrage bounds (with continuous dividend yield) before root finding.
    const double df = std::exp(-input.risk_free_rate * input.time_to_maturity);
    const double df_q = std::exp(-input.dividend_yield * input.time_to_maturity);
    const double discounted_spot = input.spot * df_q;
    const double discounted_strike = input.strike * df;
    const double lower_bound = (input.type == OptionType::Call)
                                   ? std::max(discounted_spot - discounted_strike, 0.0)
                                   : std::max(discounted_strike - discounted_spot, 0.0);
    const double upper_bound =
        (input.type == OptionType::Call) ? discounted_spot : discounted_strike;
    if (input.market_price <= lower_bound || input.market_price >= upper_bound) {
        return {0.0, 0, false};
    }

    BlackScholesEngine engine;
    double low = 1e-6;
    double high = 5.0;

    OptionInput priced = input;
    // Expand upper bracket if market_price exceeds price at initial high volatility.
    while (high < 20.0) {
        priced.volatility = high;
        if (engine.price(priced).price >= input.market_price) break;
        high *= 2.0;
    }

    double sigma = std::clamp(initial_guess, low, high);
    for (int i = 0; i < max_iterations; ++i) {
        priced.volatility = sigma;
        const PricingResult r = engine.price(priced);
        const double diff = r.price - input.market_price;
        const double vega = r.greeks.vega;
        if (std::abs(diff) < tolerance && (vega >= 1.0 || (high - low) < tolerance)) {
            return {sigma, i + 1, true};
        }

        // Tighten bracket based on monotonicity of option price wrt volatility.
        if (diff < 0.0) {
            low = sigma;
        } else {
            high = sigma;
        }

        double next_sigma = sigma;
        if (vega > 1e-12) {
            next_sigma = sigma - diff / vega;
        }

        // Fall back to bisection when Newton step leaves the safe bracket or vega is flat.
        if (!(vega > 1e-12) || !(next_sigma > low && next_sigma < high)) {
            sigma = 0.5 * (low + high);
        } else {
            sigma = next_sigma;
        }
    }
    return {sigma, max_iterations, false};
}

}  // namespace optpricer::domain
