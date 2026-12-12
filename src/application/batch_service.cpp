#include "optpricer/application/batch_service.hpp"
#include "optpricer/infrastructure/csv_parser.hpp"
#include <charconv>
#include <iostream>
#include <string>
#include <string_view>

namespace optpricer::application {

namespace {

void append_json_escaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void append_double(std::string& out, double value) {
    char buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value);
    out.append(buf, res.ptr);
}

// Format PricingResult directly into a reusable string buffer to avoid per-row JSON DOM allocations.
void format_jsonl(std::string& buf, const domain::PricingResult& r) {
    buf.clear();
    buf += "{\"instrument\":";
    append_json_escaped(buf, r.instrument);
    buf += ",\"price\":";
    append_double(buf, r.price);
    buf += ",\"delta\":";
    append_double(buf, r.greeks.delta);
    buf += ",\"gamma\":";
    append_double(buf, r.greeks.gamma);
    buf += ",\"vega\":";
    append_double(buf, r.greeks.vega);
    buf += ",\"theta\":";
    append_double(buf, r.greeks.theta);
    buf += ",\"rho\":";
    append_double(buf, r.greeks.rho);
    buf += "}\n";
}

}  // namespace

BatchService::BatchService(std::shared_ptr<PricingService> pricing,
                           std::shared_ptr<infrastructure::SqliteRepository> repo)
    : pricing_(std::move(pricing)), repo_(std::move(repo)) {}

BatchStats BatchService::process_csv(const std::string& path, bool persist) {
    infrastructure::CsvParser parser;
    BatchStats stats;
    std::string json_buf;
    json_buf.reserve(256);

    if (persist && repo_) repo_->begin();
    try {
        parser.parse_file_stream(
            path,
            [&](const domain::OptionInput& opt) {
                try {
                    auto result = pricing_->price(opt);
                    format_jsonl(json_buf, result);
                    std::cout.write(json_buf.data(), static_cast<std::streamsize>(json_buf.size()));
                    if (persist && repo_) repo_->save_result(opt, result);
                    ++stats.processed;
                } catch (const std::exception& ex) {
                    std::cerr << "error: " << opt.instrument << ": " << ex.what() << '\n';
                    ++stats.errors;
                }
            },
            [&](const infrastructure::CsvParseError& e) {
                std::cerr << "csv line " << e.line << ": " << e.message << '\n';
                ++stats.errors;
            });
        if (persist && repo_) repo_->commit();
    } catch (...) {
        if (persist && repo_) repo_->rollback();
        throw;
    }
    return stats;
}

}  // namespace optpricer::application
