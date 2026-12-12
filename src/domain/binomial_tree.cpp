#include "optpricer/domain/binomial_tree.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace optpricer::domain {

namespace {
void validate(const OptionInput& in) {
    if (!std::isfinite(in.spot) || !(in.spot > 0.0) ||
        !std::isfinite(in.strike) || !(in.strike > 0.0)) {
        throw std::invalid_argument("spot and strike must be finite and positive");
    }
    if (!std::isfinite(in.time_to_maturity) || !(in.time_to_maturity > 0.0)) {
        throw std::invalid_argument("time_to_maturity must be finite and positive");
    }
    if (!std::isfinite(in.risk_free_rate)) {
        throw std::invalid_argument("risk_free_rate must be finite");
    }
    if (!std::isfinite(in.dividend_yield)) {
        throw std::invalid_argument("dividend_yield must be finite");
    }
    if (!std::isfinite(in.volatility) || !(in.volatility > 0.0)) {
        throw std::invalid_argument("volatility must be finite and positive");
    }
}

inline double intrinsic_value(OptionType type, double spot, double strike) noexcept {
    return type == OptionType::Call ? std::max(spot - strike, 0.0)
                                    : std::max(strike - spot, 0.0);
}
}  // namespace

BinomialTreeEngine::BinomialTreeEngine(BinomialConfig config) : config_(config) {
    if (config_.steps < 2) {
        throw std::invalid_argument("binomial tree requires at least 2 steps");
    }
}

PricingResult BinomialTreeEngine::price(const OptionInput& in) const {
    validate(in);
    const std::size_t N = config_.steps;
    const double S = in.spot;
    const double K = in.strike;
    const double T = in.time_to_maturity;
    const double r = in.risk_free_rate;
    const double q_div = in.dividend_yield;
    const double sigma = in.volatility;

    const double dt = T / static_cast<double>(N);
    const double u = std::exp(sigma * std::sqrt(dt));
    const double d = 1.0 / u;
    const double growth = std::exp((r - q_div) * dt);
    const double df = std::exp(-r * dt);
    const double p = (growth - d) / (u - d);
    if (!(p > 0.0 && p < 1.0)) {
        throw std::invalid_argument("CRR risk-neutral probability out of (0, 1); increase steps");
    }
    const double q = 1.0 - p;

    // 1D rolling buffer of option values across tree levels.
    std::vector<double> values(N + 1);
    const double u2 = u * u;
    double spot_j = S * std::pow(d, static_cast<double>(N));
    for (std::size_t j = 0; j <= N; ++j) {
        values[j] = intrinsic_value(in.type, spot_j, K);
        spot_j *= u2;
    }

    double f20 = 0.0, f21 = 0.0, f22 = 0.0;
    double f10 = 0.0, f11 = 0.0;

    for (std::size_t step = N; step > 0; --step) {
        const std::size_t lvl = step - 1;
        double s_node = S * std::pow(d, static_cast<double>(lvl));
        for (std::size_t j = 0; j <= lvl; ++j) {
            double v = df * (p * values[j + 1] + q * values[j]);
            if (in.style == ExerciseStyle::American) {
                v = std::max(v, intrinsic_value(in.type, s_node, K));
            }
            values[j] = v;
            s_node *= u2;
        }
        if (lvl == 2) {
            f20 = values[0];
            f21 = values[1];
            f22 = values[2];
        } else if (lvl == 1) {
            f10 = values[0];
            f11 = values[1];
        }
    }

    PricingResult res;
    res.instrument = in.instrument;
    res.price = values[0];

    // Standard CRR finite-difference Greeks from levels 0, 1, and 2.
    const double s_u = S * u;
    const double s_d = S * d;
    res.greeks.delta = (f11 - f10) / (s_u - s_d);

    const double s_uu = S * u2;
    const double s_dd = S * d * d;
    const double delta_u = (f22 - f21) / (s_uu - S);
    const double delta_d = (f21 - f20) / (S - s_dd);
    res.greeks.gamma = (delta_u - delta_d) / (0.5 * (s_uu - s_dd));
    res.greeks.theta = (f21 - values[0]) / (2.0 * dt);
    return res;
}

}  // namespace optpricer::domain
