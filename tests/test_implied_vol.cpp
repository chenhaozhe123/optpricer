#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/domain/implied_vol.hpp"
#include <gtest/gtest.h>

using namespace optpricer::domain;

TEST(ImpliedVol, RoundTrip) {
    const double true_sigma = 0.25;
    OptionInput in{"X", OptionType::Call, 100.0, 100.0, 1.0, 0.05, true_sigma, 0.0};
    BlackScholesEngine engine;
    in.market_price = engine.price(in).price;
    in.volatility = 0.2;
    auto res = implied_volatility_newton(in);
    EXPECT_TRUE(res.converged);
    EXPECT_NEAR(res.volatility, true_sigma, 1e-5);
}

TEST(ImpliedVol, DeepItmConvergesWithBisectionFallback) {
    const double true_sigma = 0.35;
    OptionInput in{"X", OptionType::Put, 50.0, 120.0, 0.5, 0.02, true_sigma, 0.0};
    BlackScholesEngine engine;
    in.market_price = engine.price(in).price;
    auto res = implied_volatility_newton(in, 0.05);
    EXPECT_TRUE(res.converged);
    EXPECT_NEAR(res.volatility, true_sigma, 1e-5);
}

TEST(ImpliedVol, OutOfArbitrageBoundsReturnsNotConverged) {
    OptionInput in{"X", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 105.0};
    auto res = implied_volatility_newton(in);
    EXPECT_FALSE(res.converged);
}
