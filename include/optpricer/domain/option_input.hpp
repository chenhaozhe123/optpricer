#pragma once
#include <string>

namespace optpricer::domain {

enum class OptionType { Call, Put };

struct OptionInput {
    std::string instrument;
    OptionType type{OptionType::Call};
    double spot{0.0};
    double strike{0.0};
    double time_to_maturity{0.0};
    double risk_free_rate{0.0};
    double volatility{0.0};
    double market_price{0.0};
};

}  // namespace optpricer::domain
