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
        if (end == std::string_view::npos) {
            out.push_back(line.substr(start));
            break;
        }
        out.push_back(line.substr(start, end - start));
        start = end + 1;
    }
}

std::optional<double> to_double(std::string_view s) {
    // Strip trailing '\r' if CRLF input is encountered on Linux.
    if (!s.empty() && s.back() == '\r') s.remove_suffix(1);
    double v = 0.0;
    const auto res = std::from_chars(s.data(), s.data() + s.size(), v);
    if (res.ec != std::errc{} || res.ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

}  // namespace

void CsvParser::parse_stream(
    std::istream& input,
    const std::function<void(const domain::OptionInput&)>& on_option,
    const std::function<void(const CsvParseError&)>& on_error) const {
    std::string line;
    std::size_t line_number = 0;
    if (!std::getline(input, line)) return;  // skip header
    ++line_number;

    std::vector<std::string_view> f;
    f.reserve(8);
    domain::OptionInput o;

    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty() || (line.size() == 1 && line[0] == '\r')) continue;
        split_into(line, ',', f);
        if (f.size() < 8) {
            on_error({line_number, "expected 8 fields"});
            continue;
        }
        try {
            o.instrument.assign(f[0].data(), f[0].size());
            const auto& t = f[1];
            if (t == "C" || t == "Call" || t == "call") {
                o.type = domain::OptionType::Call;
            } else if (t == "P" || t == "Put" || t == "put") {
                o.type = domain::OptionType::Put;
            } else {
                on_error({line_number, "invalid option type"});
                continue;
            }

            const auto spot = to_double(f[2]);
            const auto strike = to_double(f[3]);
            const auto ttm = to_double(f[4]);
            const auto rate = to_double(f[5]);
            const auto vol = to_double(f[6]);
            const auto mp = to_double(f[7]);
            if (!spot || !strike || !ttm || !rate || !vol || !mp) {
                on_error({line_number, "numeric parse failure"});
                continue;
            }
            o.spot = *spot;
            o.strike = *strike;
            o.time_to_maturity = *ttm;
            o.risk_free_rate = *rate;
            o.volatility = *vol;
            o.market_price = *mp;
            on_option(o);
        } catch (const std::exception& e) {
            on_error({line_number, e.what()});
        }
    }
}

void CsvParser::parse_file_stream(
    const std::string& path,
    const std::function<void(const domain::OptionInput&)>& on_option,
    const std::function<void(const CsvParseError&)>& on_error) const {
    std::ifstream f(path);
    if (!f) {
        on_error({0, "cannot open file: " + path});
        return;
    }
    parse_stream(f, on_option, on_error);
}

CsvParseResult CsvParser::parse(std::istream& input) const {
    CsvParseResult result;
    parse_stream(
        input,
        [&](const domain::OptionInput& opt) { result.options.push_back(opt); },
        [&](const CsvParseError& err) { result.errors.push_back(err); });
    return result;
}

CsvParseResult CsvParser::parse_file(const std::string& path) const {
    CsvParseResult result;
    parse_file_stream(
        path,
        [&](const domain::OptionInput& opt) { result.options.push_back(opt); },
        [&](const CsvParseError& err) { result.errors.push_back(err); });
    return result;
}

}  // namespace optpricer::infrastructure
