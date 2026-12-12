#include "optpricer/domain/black_scholes.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <limits>

using namespace optpricer::domain;

TEST(BlackScholes, CallKnownValue) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine engine;
    EXPECT_NEAR(engine.price(in).price, 10.4506, 1e-3);
}

TEST(BlackScholes, PutKnownValue) {
    OptionInput in{"AAPL", OptionType::Put, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine engine;
    EXPECT_NEAR(engine.price(in).price, 5.5735, 1e-3);
}

TEST(BlackScholes, PutCallParity) {
    const double S = 100, K = 100, T = 1, r = 0.05, sigma = 0.2;
    OptionInput call_in{"C", OptionType::Call, S, K, T, r, sigma, 0.0};
    OptionInput put_in{"P", OptionType::Put, S, K, T, r, sigma, 0.0};
    BlackScholesEngine engine;
    const double call = engine.price(call_in).price;
    const double put = engine.price(put_in).price;
    EXPECT_NEAR(call - put, S - K * std::exp(-r * T), 1e-9);
}

TEST(BlackScholes, InvalidInputThrows) {
    OptionInput bad{"X", OptionType::Call, -1.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine engine;
    EXPECT_THROW(engine.price(bad), std::invalid_argument);
}

TEST(BlackScholes, NonFiniteInputThrows) {
    BlackScholesEngine engine;
    OptionInput inf_spot{"X", OptionType::Call, std::numeric_limits<double>::infinity(),
                         100.0, 1.0, 0.05, 0.2, 0.0};
    EXPECT_THROW(engine.price(inf_spot), std::invalid_argument);

    OptionInput nan_rate{"X", OptionType::Call, 100.0, 100.0, 1.0,
                         std::numeric_limits<double>::quiet_NaN(), 0.2, 0.0};
    EXPECT_THROW(engine.price(nan_rate), std::invalid_argument);
}

TEST(BlackScholes, DividendYieldPutCallParity) {
    const double S = 100.0, K = 100.0, T = 1.0, r = 0.05, q = 0.03, sigma = 0.2;
    OptionInput call_in{"C", OptionType::Call, S, K, T, r, sigma, 0.0,
                        ExerciseStyle::European, PayoffStyle::Vanilla, 0.0, q};
    OptionInput put_in{"P", OptionType::Put, S, K, T, r, sigma, 0.0,
                       ExerciseStyle::European, PayoffStyle::Vanilla, 0.0, q};
    BlackScholesEngine engine;
    const double call = engine.price(call_in).price;
    const double put = engine.price(put_in).price;
    EXPECT_NEAR(call - put, S * std::exp(-q * T) - K * std::exp(-r * T), 1e-9);
}
