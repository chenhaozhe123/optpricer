#pragma once
#include "optpricer/domain/option_input.hpp"
#include <istream>
#include <string>
#include <vector>

namespace optpricer::infrastructure {

struct CsvParseError {
    std::size_t line{0};
    std::string message;
};

struct CsvParseResult {
    std::vector<domain::OptionInput> options;
    std::vector<CsvParseError> errors;
};

class CsvParser {
public:
    CsvParseResult parse(std::istream& input) const;
    CsvParseResult parse_file(const std::string& path) const;
};

}  // namespace optpricer::infrastructure
