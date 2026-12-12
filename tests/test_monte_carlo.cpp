#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/domain/monte_carlo.hpp"
#include <gtest/gtest.h>

using namespace optpricer::domain;

TEST(MonteCarlo, ConvergesToBlackScholes) {
    OptionInput in{"X", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    BlackScholesEngine bs;
    const double bs_price = bs.price(in).price;

    MonteCarloConfig cfg;
    cfg.paths = 200'000;
    cfg.seed = 12345;
    MonteCarloEngine mc(cfg);
    EXPECT_NEAR(mc.price(in).price, bs_price, 0.5);
}

TEST(MonteCarlo, Reproducible) {
    OptionInput in{"X", OptionType::Put, 100.0, 110.0, 1.0, 0.05, 0.3, 0.0};
    MonteCarloConfig cfg;
    cfg.paths = 10'000;
    cfg.seed = 777;
    MonteCarloEngine mc(cfg);
    EXPECT_DOUBLE_EQ(mc.price(in).price, mc.price(in).price);
}

TEST(MonteCarlo, MultiThreadedReproducible) {
    OptionInput in{"X", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    MonteCarloConfig cfg;
    cfg.paths = 50'000;
    cfg.threads = 4;
    cfg.seed = 999;
    MonteCarloEngine mc(cfg);
    const double p1 = mc.price(in).price;
    const double p2 = mc.price(in).price;
    EXPECT_DOUBLE_EQ(p1, p2);
}

TEST(MonteCarlo, ReportsPositiveStdError) {
    OptionInput in{"X", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    MonteCarloConfig cfg;
    cfg.paths = 20'000;
    cfg.threads = 2;
    cfg.seed = 42;
    MonteCarloEngine mc(cfg);
    auto res = mc.price(in);
    EXPECT_GT(res.std_error, 0.0);
    EXPECT_LT(res.std_error, 0.2);
}
