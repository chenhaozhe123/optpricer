#include "optpricer/domain/binomial_tree.hpp"
#include "optpricer/domain/black_scholes.hpp"
#include <gtest/gtest.h>

using namespace optpricer::domain;

TEST(BinomialTree, EuropeanConvergesToBlackScholes) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0,
                   ExerciseStyle::European};
    BlackScholesEngine bs;
    BinomialTreeEngine crr({400});
    const auto bs_res = bs.price(in);
    const auto crr_res = crr.price(in);
    EXPECT_NEAR(crr_res.price, bs_res.price, 0.02);
    EXPECT_NEAR(crr_res.greeks.delta, bs_res.greeks.delta, 0.01);
    EXPECT_NEAR(crr_res.greeks.gamma, bs_res.greeks.gamma, 0.005);
}

TEST(BinomialTree, AmericanPutExceedsEuropeanPut) {
    OptionInput euro{"P_EU", OptionType::Put, 90.0, 100.0, 1.0, 0.08, 0.2, 0.0,
                     ExerciseStyle::European};
    OptionInput amer = euro;
    amer.instrument = "P_US";
    amer.style = ExerciseStyle::American;

    BinomialTreeEngine crr({300});
    const double euro_p = crr.price(euro).price;
    const double amer_p = crr.price(amer).price;
    EXPECT_GT(amer_p, euro_p);
}

TEST(BinomialTree, AmericanCallEqualsEuropeanCallWithoutDividends) {
    OptionInput euro{"C_EU", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0,
                     ExerciseStyle::European};
    OptionInput amer = euro;
    amer.instrument = "C_US";
    amer.style = ExerciseStyle::American;

    BinomialTreeEngine crr({200});
    EXPECT_NEAR(crr.price(amer).price, crr.price(euro).price, 1e-9);
}

TEST(BinomialTree, AmericanCallWithDividendExceedsEuropean) {
    OptionInput euro{"C_EU_DIV", OptionType::Call, 120.0, 100.0, 1.0, 0.03, 0.2, 0.0,
                     ExerciseStyle::European, PayoffStyle::Vanilla, 0.0, 0.08};
    OptionInput amer = euro;
    amer.instrument = "C_US_DIV";
    amer.style = ExerciseStyle::American;

    BinomialTreeEngine crr({300});
    EXPECT_GT(crr.price(amer).price, crr.price(euro).price);
}
