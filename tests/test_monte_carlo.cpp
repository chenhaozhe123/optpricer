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

TEST(MonteCarlo, AsianCallCheaperThanVanillaCall) {
    OptionInput vanilla{"VAN", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0,
                        ExerciseStyle::European, PayoffStyle::Vanilla, 0.0};
    OptionInput asian = vanilla;
    asian.instrument = "ASN";
    asian.payoff = PayoffStyle::Asian;

    MonteCarloConfig cfg;
    cfg.paths = 40'000;
    cfg.steps = 64;
    cfg.threads = 2;
    cfg.seed = 101;
    MonteCarloEngine mc(cfg);

    const double v_price = mc.price(vanilla).price;
    const double a_price = mc.price(asian).price;
    EXPECT_GT(a_price, 0.0);
    EXPECT_LT(a_price, v_price);
}

TEST(MonteCarlo, BarrierInOutParity) {
    OptionInput vanilla{"VAN", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.25, 0.0,
                        ExerciseStyle::European, PayoffStyle::Vanilla, 0.0};
    OptionInput down_out = vanilla;
    down_out.payoff = PayoffStyle::DownAndOut;
    down_out.barrier = 85.0;

    OptionInput down_in = vanilla;
    down_in.payoff = PayoffStyle::DownAndIn;
    down_in.barrier = 85.0;

    MonteCarloConfig cfg;
    cfg.paths = 20'000;
    cfg.steps = 50;
    cfg.threads = 2;
    cfg.seed = 202;
    MonteCarloEngine mc(cfg);

    const double v = mc.price(vanilla).price;
    const double d_out = mc.price(down_out).price;
    const double d_in = mc.price(down_in).price;
    EXPECT_GT(d_out, 0.0);
    EXPECT_GT(d_in, 0.0);
    EXPECT_NEAR(d_out + d_in, v, 1e-9);
}

TEST(MonteCarlo, ComputesCrnGreeksCloseToBlackScholes) {
    OptionInput in{"AAPL", OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0,
                   ExerciseStyle::European, PayoffStyle::Vanilla, 0.0, 0.02};
    BlackScholesEngine bs;
    const auto bs_res = bs.price(in);

    MonteCarloConfig cfg;
    cfg.paths = 100'000;
    cfg.threads = 2;
    cfg.seed = 42;
    cfg.compute_greeks = true;
    MonteCarloEngine mc(cfg);
    const auto mc_res = mc.price(in);

    EXPECT_NEAR(mc_res.price, bs_res.price, 0.2);
    EXPECT_NEAR(mc_res.greeks.delta, bs_res.greeks.delta, 0.02);
    EXPECT_NEAR(mc_res.greeks.gamma, bs_res.greeks.gamma, 0.01);
    EXPECT_NEAR(mc_res.greeks.vega, bs_res.greeks.vega, 2.0);
}
