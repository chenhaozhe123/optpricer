#include "optpricer/application/batch_service.hpp"
#include "optpricer/application/pricing_service.hpp"
#include "optpricer/domain/binomial_tree.hpp"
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
    std::string price_engine = "bs";
    std::string style_str = "european";
    std::size_t tree_steps = 200;
    double spot = 100.0, strike = 100.0, ttm = 1.0, rate = 0.05, vol = 0.2, div_yield = 0.0;
    price_cmd->add_option("--instrument", instrument);
    price_cmd->add_option("--type", type_str)->check(CLI::IsMember({"C", "P", "Call", "Put"}));
    price_cmd->add_option("--engine", price_engine, "Pricing engine: bs or binomial")
        ->check(CLI::IsMember({"bs", "binomial"}));
    price_cmd->add_option("--style", style_str, "Exercise style: european or american")
        ->check(CLI::IsMember({"european", "american"}));
    price_cmd->add_option("--steps", tree_steps, "Binomial tree steps");
    price_cmd->add_option("--spot", spot)->required();
    price_cmd->add_option("--strike", strike)->required();
    price_cmd->add_option("--ttm", ttm)->required();
    price_cmd->add_option("--rate", rate)->required();
    price_cmd->add_option("--vol", vol)->required();
    price_cmd->add_option("--dividend", div_yield, "Continuous dividend yield");

    // batch
    auto* batch_cmd = app.add_subcommand("batch", "Batch price or compute IV from CSV");
    std::string csv_path;
    std::string batch_mode = "price";
    std::string batch_engine = "bs";
    std::size_t paths = 100'000, threads = 0;
    bool persist = false;
    batch_cmd->add_option("--csv", csv_path)->required();
    batch_cmd->add_option("--mode", batch_mode, "Batch mode: price or iv")
        ->check(CLI::IsMember({"price", "iv"}));
    batch_cmd->add_option("--engine", batch_engine, "Pricing engine: bs, mc, or binomial")
        ->check(CLI::IsMember({"bs", "mc", "binomial"}));
    batch_cmd->add_option("--steps", tree_steps, "Steps for binomial or multi-step MC");
    batch_cmd->add_option("--paths", paths, "Monte Carlo paths (when --engine mc)");
    batch_cmd->add_option("--threads", threads, "Worker threads (MC or parallel IV batch)");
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
    iv_cmd->add_option("--dividend", div_yield, "Continuous dividend yield");

    // mc
    auto* mc_cmd = app.add_subcommand("mc", "Monte Carlo pricing (vanilla, Asian, or barrier)");
    std::string payoff_str = "vanilla";
    double barrier = 0.0;
    std::size_t mc_steps = 1;
    bool mc_greeks = false;
    mc_cmd->add_option("--instrument", instrument);
    mc_cmd->add_option("--spot", spot)->required();
    mc_cmd->add_option("--strike", strike)->required();
    mc_cmd->add_option("--ttm", ttm)->required();
    mc_cmd->add_option("--rate", rate)->required();
    mc_cmd->add_option("--vol", vol)->required();
    mc_cmd->add_option("--dividend", div_yield, "Continuous dividend yield");
    mc_cmd->add_option("--type", type_str)->check(CLI::IsMember({"C", "P"}));
    mc_cmd->add_option("--payoff", payoff_str,
                       "Payoff: vanilla, asian, up-out, down-out, up-in, down-in")
        ->check(CLI::IsMember({"vanilla", "asian", "up-out", "down-out", "up-in", "down-in"}));
    mc_cmd->add_option("--barrier", barrier, "Barrier level for barrier payoffs");
    mc_cmd->add_option("--steps", mc_steps, "Time steps per path (default 1 for vanilla)");
    mc_cmd->add_option("--paths", paths);
    mc_cmd->add_option("--threads", threads);
    mc_cmd->add_flag("--greeks", mc_greeks, "Compute CRN finite-difference Delta, Gamma, Vega");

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
        auto to_style = [&](const std::string& s) {
            return (s == "american") ? optpricer::domain::ExerciseStyle::American
                                     : optpricer::domain::ExerciseStyle::European;
        };
        auto to_payoff = [&](const std::string& s) {
            using optpricer::domain::PayoffStyle;
            if (s == "asian") return PayoffStyle::Asian;
            if (s == "up-out") return PayoffStyle::UpAndOut;
            if (s == "down-out") return PayoffStyle::DownAndOut;
            if (s == "up-in") return PayoffStyle::UpAndIn;
            if (s == "down-in") return PayoffStyle::DownAndIn;
            return PayoffStyle::Vanilla;
        };

        if (*price_cmd) {
            std::shared_ptr<optpricer::domain::IPricingEngine> engine;
            if (price_engine == "binomial") {
                engine = std::make_shared<optpricer::domain::BinomialTreeEngine>(
                    optpricer::domain::BinomialConfig{tree_steps});
            } else {
                engine = std::make_shared<optpricer::domain::BlackScholesEngine>();
            }
            optpricer::application::PricingService svc(engine);
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, vol, 0.0,
                                             to_style(style_str),
                                             optpricer::domain::PayoffStyle::Vanilla,
                                             0.0, div_yield};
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
                cfg.steps = mc_steps;
                cfg.threads = threads;
                engine = std::make_shared<optpricer::domain::MonteCarloEngine>(cfg);
            } else if (batch_engine == "binomial") {
                engine = std::make_shared<optpricer::domain::BinomialTreeEngine>(
                    optpricer::domain::BinomialConfig{tree_steps});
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
            const auto mode = (batch_mode == "iv")
                                  ? optpricer::application::BatchMode::ImpliedVol
                                  : optpricer::application::BatchMode::Price;
            auto stats = batch.process_csv(csv_path, persist, mode, threads);
            std::cerr << "processed=" << stats.processed
                      << " errors=" << stats.errors << '\n';
        } else if (*iv_cmd) {
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, 0.2, market_price,
                                             optpricer::domain::ExerciseStyle::European,
                                             optpricer::domain::PayoffStyle::Vanilla,
                                             0.0, div_yield};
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
            cfg.steps = mc_steps;
            cfg.threads = threads;
            cfg.compute_greeks = mc_greeks;
            auto engine = std::make_shared<optpricer::domain::MonteCarloEngine>(cfg);
            optpricer::application::PricingService svc(engine);
            optpricer::domain::OptionInput in{instrument, to_type(type_str),
                                             spot, strike, ttm, rate, vol, 0.0,
                                             optpricer::domain::ExerciseStyle::European,
                                             to_payoff(payoff_str), barrier, div_yield};
            auto r = svc.price(in);
            if (json_output) {
                nlohmann::json j{
                    {"instrument", r.instrument},
                    {"mc_price", r.price},
                    {"std_error", r.std_error},
                    {"delta", r.greeks.delta},
                    {"gamma", r.greeks.gamma},
                    {"vega", r.greeks.vega}};
                std::cout << j.dump() << '\n';
            } else {
                std::cout << "mc_price=" << r.price
                          << " std_error=" << r.std_error;
                if (mc_greeks) {
                    std::cout << " delta=" << r.greeks.delta
                              << " gamma=" << r.greeks.gamma
                              << " vega=" << r.greeks.vega;
                }
                std::cout << '\n';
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
