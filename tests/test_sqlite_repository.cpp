#include "optpricer/infrastructure/sqlite_repository.hpp"
#include <gtest/gtest.h>

using namespace optpricer;

TEST(SqliteRepository, SaveCommitAndQuery) {
    infrastructure::SqliteRepository repo(":memory:");
    repo.init_schema();

    domain::OptionInput in{"AAPL", domain::OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    domain::PricingResult res;
    res.instrument = "AAPL";
    res.price = 10.4506;
    res.greeks.delta = 0.6368;

    repo.begin();
    repo.save_result(in, res);
    repo.commit();

    auto rows = repo.query_by_instrument("AAPL");
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].instrument, "AAPL");
    EXPECT_DOUBLE_EQ(rows[0].price, 10.4506);
    EXPECT_DOUBLE_EQ(rows[0].greeks.delta, 0.6368);
}

TEST(SqliteRepository, RollbackDiscardsUncommittedRows) {
    infrastructure::SqliteRepository repo(":memory:");
    repo.init_schema();

    domain::OptionInput in{"MSFT", domain::OptionType::Put, 200.0, 210.0, 0.5, 0.03, 0.25, 0.0};
    domain::PricingResult res;
    res.instrument = "MSFT";
    res.price = 18.25;

    repo.begin();
    repo.save_result(in, res);
    repo.rollback();

    auto rows = repo.query_by_instrument("MSFT");
    EXPECT_TRUE(rows.empty());
}

TEST(SqliteRepository, OrdersMostRecentSameSecondFirst) {
    infrastructure::SqliteRepository repo(":memory:");
    repo.init_schema();

    domain::OptionInput in{"NVDA", domain::OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.2, 0.0};
    domain::PricingResult first{"NVDA", 10.0, 0.0, 0.0, {}};
    domain::PricingResult second{"NVDA", 12.5, 0.0, 0.0, {}};

    repo.begin();
    repo.save_result(in, first);
    repo.save_result(in, second);
    repo.commit();

    auto rows = repo.query_by_instrument("NVDA");
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_DOUBLE_EQ(rows[0].price, 12.5);
    EXPECT_DOUBLE_EQ(rows[1].price, 10.0);
}
