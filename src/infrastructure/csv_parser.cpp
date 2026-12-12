#include "optpricer/infrastructure/csv_parser.hpp"
#include <charconv>
#include <fstream>
#include <optional>
#include <string_view>

namespace optpricer::infrastructure {

namespace {

// Split line into pre-allocated view vector to avoid per-row heap allocations.
void split_into(std::string_view line, char delim, std::vector<std::string_view>& out) {
    out.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t end = line.find(delim, start);
        if (end == std::string_view::npos) { out.push_back(line.substr(start)); break; }
        out.push_back(line.substr(start, end - start));
        start = end + 1;
    }
}

std::optional<double> to_double(std::string_view s) {
    double v = 0.0;
    const auto res = std::from_chars(s.data(), s.data() + s.size(), v);
    if (res.ec != std::errc{} || res.ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

}  // namespace

CsvParseResult CsvParser::parse(std::istream& input) const {
    CsvParseResult result;
    std::string line;
    std::size_t line_number = 0;
    if (!std::getline(input, line)) return result;  // skip header
    ++line_number;

    std::vector<std::string_view> f;
    f.reserve(8);
    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty()) continue;
        split_into(line, ',', f);
        if (f.size() < 8) {
            result.errors.push_back({line_number, "expected 8 fields"});
            continue;
        }
        try {
            domain::OptionInput o;
            o.instrument = std::string(f[0]);
            const auto& t = f[1];
            if (t == "C" || t == "Call" || t == "call") o.type = domain::OptionType::Call;
            else if (t == "P" || t == "Put" || t == "put") o.type = domain::OptionType::Put;
            else { result.errors.push_back({line_number, "invalid option type"}); continue; }

            const auto spot = to_double(f[2]);
            const auto strike = to_double(f[3]);
            const auto ttm = to_double(f[4]);
            const auto rate = to_double(f[5]);
            const auto vol = to_double(f[6]);
            const auto mp = to_double(f[7]);
            if (!spot || !strike || !ttm || !rate || !vol || !mp) {
                result.errors.push_back({line_number, "numeric parse failure"});
                continue;
            }
            o.spot = *spot; o.strike = *strike; o.time_to_maturity = *ttm;
            o.risk_free_rate = *rate; o.volatility = *vol; o.market_price = *mp;
            result.options.push_back(std::move(o));
        } catch (const std::exception& e) {
            result.errors.push_back({line_number, e.what()});
        }
    }
    return result;
}

CsvParseResult CsvParser::parse_file(const std::string& path) const {
    std::ifstream f(path);
    if (!f) {
        CsvParseResult r;
        r.errors.push_back({0, "cannot open file: " + path});
        return r;
    }
    return parse(f);
}

}  // namespace optpricer::infrastructure
