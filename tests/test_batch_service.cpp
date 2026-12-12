#include "optpricer/application/batch_service.hpp"
#include "optpricer/application/pricing_service.hpp"
#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/infrastructure/sqlite_repository.hpp"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <memory>

using namespace optpricer;

TEST(BatchService, ProcessesCsvAndPersistsTransactionally) {
    const auto tmp_csv = std::filesystem::temp_directory_path() / "optpricer_test_batch.csv";
    {
        std::ofstream ofs(tmp_csv);
        ofs << "instrument,type,spot,strike,ttm,rate,volatility,market_price\n";
        ofs << "AAPL,C,100,100,1,0.05,0.2,0\n";
        ofs << "SPY,P,400,410,0.5,0.03,0.15,0\n";
        ofs << "BAD,C,-10,100,1,0.05,0.2,0\n";
    }

    auto engine = std::make_shared<domain::BlackScholesEngine>();
    auto pricing = std::make_shared<application::PricingService>(engine);
    auto repo = std::make_shared<infrastructure::SqliteRepository>(":memory:");
    repo->init_schema();

    application::BatchService batch(pricing, repo);
    const auto stats = batch.process_csv(tmp_csv.string(), true);
    std::filesystem::remove(tmp_csv);

    EXPECT_EQ(stats.processed, 2u);
    EXPECT_EQ(stats.errors, 1u);
    EXPECT_EQ(repo->query_by_instrument("AAPL").size(), 1u);
    EXPECT_EQ(repo->query_by_instrument("SPY").size(), 1u);
    EXPECT_TRUE(repo->query_by_instrument("BAD").empty());
}

TEST(BatchService, SolvesImpliedVolatilityBatch) {
    const auto tmp_csv = std::filesystem::temp_directory_path() / "optpricer_test_iv_batch.csv";
    {
        std::ofstream ofs(tmp_csv);
        ofs << "instrument,type,spot,strike,ttm,rate,volatility,market_price\n";
        ofs << "AAPL,C,100,100,1,0.05,0.2,10.450583572185565\n";
        ofs << "MSFT,P,100,100,1,0.05,0.2,5.573526022256971\n";
    }

    auto engine = std::make_shared<domain::BlackScholesEngine>();
    auto pricing = std::make_shared<application::PricingService>(engine);
    auto repo = std::make_shared<infrastructure::SqliteRepository>(":memory:");
    repo->init_schema();

    application::BatchService batch(pricing, repo);
    const auto stats = batch.process_csv(tmp_csv.string(), true,
                                         application::BatchMode::ImpliedVol, 2);
    std::filesystem::remove(tmp_csv);

    EXPECT_EQ(stats.processed, 2u);
    EXPECT_EQ(stats.errors, 0u);
    EXPECT_EQ(repo->query_by_instrument("AAPL").size(), 1u);
    EXPECT_EQ(repo->query_by_instrument("MSFT").size(), 1u);
}
