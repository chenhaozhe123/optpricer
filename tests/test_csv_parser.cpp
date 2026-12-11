#include "optpricer/infrastructure/csv_parser.hpp"
#include <gtest/gtest.h>
#include <sstream>

using namespace optpricer;

TEST(CsvParser, ParsesValidRows) {
    std::istringstream input(
        "instrument,type,spot,strike,ttm,rate,volatility,market_price\n"
        "AAPL,C,100,100,1,0.05,0.2,10\n"
        "SPY,P,400,410,0.5,0.03,0.15,5\n");
    infrastructure::CsvParser parser;
    auto res = parser.parse(input);
    ASSERT_EQ(res.options.size(), 2u);
    EXPECT_EQ(res.options[0].instrument, "AAPL");
    EXPECT_EQ(res.options[1].type, domain::OptionType::Put);
    EXPECT_EQ(res.errors.size(), 0u);
}

TEST(CsvParser, ReportsBadRows) {
    std::istringstream input(
        "instrument,type,spot,strike,ttm,rate,volatility,market_price\n"
        "AAPL,C,not_a_number,100,1,0.05,0.2,10\n"
        "AAPL,X,100,100,1,0.05,0.2,10\n");
    infrastructure::CsvParser parser;
    auto res = parser.parse(input);
    EXPECT_EQ(res.options.size(), 0u);
    EXPECT_EQ(res.errors.size(), 2u);
}
