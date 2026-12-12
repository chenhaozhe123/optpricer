#include "optpricer/domain/black_scholes.hpp"
#include <cmath>
#include <stdexcept>

namespace optpricer::domain {

namespace {
constexpr double kPi = 3.14159265358979323846;

double norm_cdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }
double norm_pdf(double x) { return std::exp(-0.5 * x * x) / std::sqrt(2.0 * kPi); }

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
}  // namespace

PricingResult BlackScholesEngine::price(const OptionInput& in) const {
    validate(in);
    const double S = in.spot, K = in.strike, T = in.time_to_maturity;
    const double r = in.risk_free_rate, q = in.dividend_yield, sigma = in.volatility;
    const double sqrtT = std::sqrt(T);
    const double d1 = (std::log(S / K) + (r - q + 0.5 * sigma * sigma) * T) / (sigma * sqrtT);
    const double d2 = d1 - sigma * sqrtT;
    const double df = std::exp(-r * T);
    const double df_q = std::exp(-q * T);

    // Cache normal CDF/PDF evaluations to avoid redundant transcendental calls.
    const double cdf_d1 = norm_cdf(d1);
    const double cdf_d2 = norm_cdf(d2);
    const double pdf_d1 = norm_pdf(d1);
    const double s_df_q = S * df_q;
    const double k_df = K * df;
    const double time_decay = -(s_df_q * pdf_d1 * sigma) / (2.0 * sqrtT);

    PricingResult res;
    res.instrument = in.instrument;

    if (in.type == OptionType::Call) {
        res.price = s_df_q * cdf_d1 - k_df * cdf_d2;
        res.greeks.delta = df_q * cdf_d1;
        res.greeks.rho = k_df * T * cdf_d2;
        res.greeks.theta = time_decay - r * k_df * cdf_d2 + q * s_df_q * cdf_d1;
    } else {
        const double cdf_neg_d1 = 1.0 - cdf_d1;
        const double cdf_neg_d2 = 1.0 - cdf_d2;
        res.price = k_df * cdf_neg_d2 - s_df_q * cdf_neg_d1;
        res.greeks.delta = df_q * (cdf_d1 - 1.0);
        res.greeks.rho = -k_df * T * cdf_neg_d2;
        res.greeks.theta = time_decay + r * k_df * cdf_neg_d2 - q * s_df_q * cdf_neg_d1;
    }

    res.greeks.gamma = (df_q * pdf_d1) / (S * sigma * sqrtT);
    res.greeks.vega = s_df_q * pdf_d1 * sqrtT;
    return res;
}

}  // namespace optpricer::domain
