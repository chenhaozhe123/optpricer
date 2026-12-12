#pragma once
#include "optpricer/domain/option_input.hpp"
#include <functional>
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

    // Stream rows without buffering the entire file in memory.
    void parse_stream(std::istream& input,
                      const std::function<void(const domain::OptionInput&)>& on_option,
                      const std::function<void(const CsvParseError&)>& on_error) const;
    void parse_file_stream(const std::string& path,
                           const std::function<void(const domain::OptionInput&)>& on_option,
                           const std::function<void(const CsvParseError&)>& on_error) const;
};

}  // namespace optpricer::infrastructure
