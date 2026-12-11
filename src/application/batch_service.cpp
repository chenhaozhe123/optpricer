#include "optpricer/application/batch_service.hpp"
#include "optpricer/infrastructure/csv_parser.hpp"
#include <nlohmann/json.hpp>
#include <iostream>

namespace optpricer::application {

BatchService::BatchService(std::shared_ptr<PricingService> pricing,
                           std::shared_ptr<infrastructure::SqliteRepository> repo)
    : pricing_(std::move(pricing)), repo_(std::move(repo)) {}

BatchStats BatchService::process_csv(const std::string& path, bool persist) {
    infrastructure::CsvParser parser;
    auto parsed = parser.parse_file(path);

    BatchStats stats;
    stats.errors = parsed.errors.size();
    for (const auto& e : parsed.errors) {
        std::cerr << "csv line " << e.line << ": " << e.message << '\n';
    }

    if (persist && repo_) repo_->begin();
    try {
        for (const auto& opt : parsed.options) {
            try {
                auto result = pricing_->price(opt);
                nlohmann::json j{
                    {"instrument", result.instrument},
                    {"price", result.price},
                    {"delta", result.greeks.delta},
                    {"gamma", result.greeks.gamma},
                    {"vega", result.greeks.vega},
                    {"theta", result.greeks.theta},
                    {"rho", result.greeks.rho}};
                std::cout << j.dump() << '\n';
                if (persist && repo_) repo_->save_result(opt, result);
                ++stats.processed;
            } catch (const std::exception& ex) {
                std::cerr << "error: " << opt.instrument << ": " << ex.what() << '\n';
                ++stats.errors;
            }
        }
        if (persist && repo_) repo_->commit();
    } catch (...) {
        if (persist && repo_) repo_->rollback();
        throw;
    }
    return stats;
}

}  // namespace optpricer::application
