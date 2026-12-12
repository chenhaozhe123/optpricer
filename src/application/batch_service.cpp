#include "optpricer/application/batch_service.hpp"
#include "optpricer/domain/implied_vol.hpp"
#include "optpricer/domain/thread_pool.hpp"
#include "optpricer/infrastructure/csv_parser.hpp"
#include <charconv>
#include <cstdio>
#include <future>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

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
void format_price_jsonl(std::string& buf, const domain::PricingResult& r) {
    buf.clear();
    buf += "{\"instrument\":";
    append_json_escaped(buf, r.instrument);
    buf += ",\"price\":";
    append_double(buf, r.price);
    buf += ",\"std_error\":";
    append_double(buf, r.std_error);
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

void format_iv_jsonl(std::string& buf,
                     std::string_view instrument,
                     const domain::ImpliedVolResult& r) {
    buf.clear();
    buf += "{\"instrument\":";
    append_json_escaped(buf, instrument);
    buf += ",\"implied_volatility\":";
    append_double(buf, r.volatility);
    buf += ",\"iterations\":";
    buf += std::to_string(r.iterations);
    buf += ",\"converged\":";
    buf += (r.converged ? "true" : "false");
    buf += "}\n";
}

}  // namespace

BatchService::BatchService(std::shared_ptr<PricingService> pricing,
                           std::shared_ptr<infrastructure::SqliteRepository> repo)
    : pricing_(std::move(pricing)), repo_(std::move(repo)) {}

BatchStats BatchService::process_csv(const std::string& path,
                                     bool persist,
                                     BatchMode mode,
                                     std::size_t threads) {
    infrastructure::CsvParser parser;
    BatchStats stats;
    std::string json_buf;
    json_buf.reserve(256);

    if (mode == BatchMode::Price) {
        if (persist && repo_) repo_->begin();
        try {
            parser.parse_file_stream(
                path,
                [&](const domain::OptionInput& opt) {
                    try {
                        auto result = pricing_->price(opt);
                        format_price_jsonl(json_buf, result);
                        std::cout.write(json_buf.data(),
                                        static_cast<std::streamsize>(json_buf.size()));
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

    // ImpliedVol batch mode: parse valid rows and solve in parallel across ThreadPool.
    auto parsed = parser.parse_file(path);
    stats.errors = parsed.errors.size();
    for (const auto& e : parsed.errors) {
        std::cerr << "csv line " << e.line << ": " << e.message << '\n';
    }

    const std::size_t n = parsed.options.size();
    struct IvTaskResult {
        bool ok{false};
        domain::ImpliedVolResult iv{};
        std::string err;
    };
    std::vector<IvTaskResult> results(n);

    if (threads == 0) {
        threads = std::thread::hardware_concurrency();
        if (threads == 0) threads = 1;
    }

    auto solve_range = [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            try {
                results[i].iv = domain::implied_volatility_newton(parsed.options[i]);
                results[i].ok = true;
            } catch (const std::exception& ex) {
                results[i].ok = false;
                results[i].err = ex.what();
            }
        }
    };

    if (threads == 1 || n < 64) {
        solve_range(0, n);
    } else {
        const std::size_t workers = std::min(threads, n);
        domain::ThreadPool pool(workers);
        const std::size_t chunk = (n + workers - 1) / workers;
        std::vector<std::future<void>> futs;
        futs.reserve(workers);
        for (std::size_t w = 0; w < workers; ++w) {
            const std::size_t b = w * chunk;
            if (b >= n) break;
            const std::size_t e = std::min(n, b + chunk);
            futs.push_back(pool.submit([&, b, e]() { solve_range(b, e); }));
        }
        for (auto& f : futs) f.get();
    }

    if (persist && repo_) repo_->begin();
    try {
        for (std::size_t i = 0; i < n; ++i) {
            const auto& opt = parsed.options[i];
            if (!results[i].ok) {
                std::cerr << "error: " << opt.instrument << ": " << results[i].err << '\n';
                ++stats.errors;
                continue;
            }
            format_iv_jsonl(json_buf, opt.instrument, results[i].iv);
            std::cout.write(json_buf.data(), static_cast<std::streamsize>(json_buf.size()));
            if (persist && repo_) {
                domain::OptionInput updated = opt;
                updated.volatility = results[i].iv.volatility;
                domain::PricingResult pr;
                pr.instrument = opt.instrument;
                pr.price = opt.market_price;
                pr.implied_volatility = results[i].iv.volatility;
                repo_->save_result(updated, pr);
            }
            ++stats.processed;
        }
        if (persist && repo_) repo_->commit();
    } catch (...) {
        if (persist && repo_) repo_->rollback();
        throw;
    }
    return stats;
}

}  // namespace optpricer::application
