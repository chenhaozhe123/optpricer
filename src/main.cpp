#include "optpricer/application/batch_service.hpp"
#include "optpricer/application/pricing_service.hpp"
#include "optpricer/domain/black_scholes.hpp"
#include "optpricer/domain/implied_vol.hpp"
#include "optpricer/domain/monte_carlo.hpp"
#include "optpricer/infrastructure/sqlite_repository.hpp"
#include <CLI/CLI.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <memory>
#include <string>

int main(int argc, char** argv) {
    CLI::App app{"optpricer - C++ option pricing engine"};
    app.set_version_flag("--version", "0.1.0");

    std::string db_path = "optpricer.db";
    bool json_output = false;
    app.add_option("--db", db_path, "Path to SQLite database");
    app.add_flag("--json", json_output, "Emit JSONL output to stdout");

    // price
    auto* price_cmd = app.add_subcommand("price", "Price a single option");
    std::string instrument = "DEFAULT";
    std::string type_str = "C";
    double spot = 100.0, strike = 100.0, ttm = 1.0, rate = 0.05, vol = 0.2;
    price_cmd->add_option("--instrument", instrument);
    price_cmd->add_option("--type", type_str)->check(CLI::IsMember({"C", "P", "Call", "Put"}));
    price_cmd->add_option("--spot", spot)->required();
    price_cmd->add_option("--strike", strike)->required();
    price_cmd->add_option("--ttm", ttm)->required();
    price_cmd->add_option("--rate", rate)->required();
    price_cmd->add_option("--vol", vol)->required();

    // batch
    auto* batch_cmd = app.add_subcommand("batch", "Batch price from CSV");
    std::string csv_path;
    std::string batch_engine = "bs";
    std::size_t paths = 100'000, threads = 0;
    bool persist = false;
    batch_cmd->add_option("--csv", csv_path)->required();
    batch_cmd->add_option("--engine", batch_engine, "Pricing engine: bs or mc")
        ->check(CLI::IsMember({"bs", "mc"}));
    batch_cmd->add_option("--paths", paths, "Monte Carlo paths (when --engine mc)");
    batch_cmd->add_option("--threads", threads, "Monte Carlo threads (when --engine mc)");
    batch_cmd->add_flag("--persist", persist, "Persist results to SQLite");

    // iv
    auto* iv_cmd = app.add_subcommand("iv", "Compute implied volatility");
    double market_price = 0.0;
    iv_cmd->add_option("--spot", spot)->required();
    iv_cmd->add_option("--strike", strike)->required();
    iv_cmd->add_option("--ttm", ttm)->required();
    iv_cmd->add_option("--rate", rate)->required();
    iv_cmd->add_option("--type", type_str)->check(CLI::IsMember({"C", "P"}));
    iv_cmd->add_option("--market-price", market_price)->required();

    // mc
    auto* mc_cmd = app.add_subcommand("mc", "Monte Carlo pricing");
    mc_cmd->add_option("--instrument", instrument);
    mc_cmd->add_option("--spot", spot)->required();
    mc_cmd->add_option("--strike", strike)->required();
    mc_cmd->add_option("--ttm", ttm)->required();
    mc_cmd->add_option("--rate", rate)->required();
    mc_cmd->add_option("--vol", vol)->required();
    mc_cmd->add_option("--type", type_str)->check(CLI::IsMember({"C", "P"}));
    mc_cmd->add_option("--paths", paths);
    mc_cmd->add_option("--threads", threads);

    // query
    auto* query_cmd = app.add_subcommand("query", "Query persisted results");
    std::string query_instrument;
    query_cmd->add_option("--instrument", query_instrument)->required();

    CLI11_PARSE(app, argc, argv);

    try {
        auto to_type = [&](const std::string& s) {
            return (s == "P" || s == "Put") ? optpricer::domain::OptionType::Put
                                            : optpricer::domain::OptionType::Call;
        };

        if (*price_cmd) {
            auto engine = std::make_shared<optpricer::domain::BlackScholesEngine>();
            optpricer::application::PricingService svc(engine);
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, vol, 0.0};
            auto r = svc.price(in);
            if (json_output) {
                nlohmann::json j{
                    {"instrument", r.instrument},
                    {"price", r.price},
                    {"delta", r.greeks.delta},
                    {"gamma", r.greeks.gamma},
                    {"vega", r.greeks.vega},
                    {"theta", r.greeks.theta},
                    {"rho", r.greeks.rho}};
                std::cout << j.dump() << '\n';
            } else {
                std::cout << "price=" << r.price << " delta=" << r.greeks.delta
                          << " gamma=" << r.greeks.gamma << " vega=" << r.greeks.vega
                          << " theta=" << r.greeks.theta << " rho=" << r.greeks.rho << '\n';
            }
        } else if (*batch_cmd) {
            std::shared_ptr<optpricer::domain::IPricingEngine> engine;
            if (batch_engine == "mc") {
                optpricer::domain::MonteCarloConfig cfg;
                cfg.paths = paths;
                cfg.threads = threads;
                engine = std::make_shared<optpricer::domain::MonteCarloEngine>(cfg);
            } else {
                engine = std::make_shared<optpricer::domain::BlackScholesEngine>();
            }
            auto svc = std::make_shared<optpricer::application::PricingService>(engine);
            std::shared_ptr<optpricer::infrastructure::SqliteRepository> repo;
            if (persist) {
                repo = std::make_shared<optpricer::infrastructure::SqliteRepository>(db_path);
                repo->init_schema();
            }
            optpricer::application::BatchService batch(svc, repo);
            auto stats = batch.process_csv(csv_path, persist);
            std::cerr << "processed=" << stats.processed
                      << " errors=" << stats.errors << '\n';
        } else if (*iv_cmd) {
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, 0.2, market_price};
            auto r = optpricer::domain::implied_volatility_newton(in);
            if (json_output) {
                nlohmann::json j{
                    {"implied_volatility", r.volatility},
                    {"iterations", r.iterations},
                    {"converged", r.converged}};
                std::cout << j.dump() << '\n';
            } else {
                std::cout << "implied_volatility=" << r.volatility
                          << " iterations=" << r.iterations
                          << " converged=" << (r.converged ? "true" : "false") << '\n';
            }
        } else if (*mc_cmd) {
            optpricer::domain::MonteCarloConfig cfg;
            cfg.paths = paths;
            cfg.threads = threads;
            auto engine = std::make_shared<optpricer::domain::MonteCarloEngine>(cfg);
            optpricer::application::PricingService svc(engine);
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, vol, 0.0};
            auto r = svc.price(in);
            if (json_output) {
                nlohmann::json j{
                    {"instrument", r.instrument},
                    {"mc_price", r.price},
                    {"std_error", r.std_error}};
                std::cout << j.dump() << '\n';
            } else {
                std::cout << "mc_price=" << r.price
                          << " std_error=" << r.std_error << '\n';
            }
        } else if (*query_cmd) {
            optpricer::infrastructure::SqliteRepository repo(db_path);
            repo.init_schema();
            auto results = repo.query_by_instrument(query_instrument);
            for (const auto& r : results) {
                if (json_output) {
                    nlohmann::json j{
                        {"instrument", r.instrument},
                        {"price", r.price},
                        {"delta", r.greeks.delta},
                        {"gamma", r.greeks.gamma},
                        {"vega", r.greeks.vega},
                        {"theta", r.greeks.theta},
                        {"rho", r.greeks.rho}};
                    std::cout << j.dump() << '\n';
                } else {
                    std::cout << r.instrument << " price=" << r.price << '\n';
                }
            }
        } else {
            std::cerr << app.help() << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
