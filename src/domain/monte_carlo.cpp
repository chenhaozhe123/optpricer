#include "optpricer/domain/monte_carlo.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <future>
#include <stdexcept>
#include <thread>
#include <vector>

namespace optpricer::domain {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
constexpr std::size_t kBatchSize = 64;

void validate(const OptionInput& in) {
    if (!std::isfinite(in.spot) || !(in.spot > 0.0) ||
        !std::isfinite(in.strike) || !(in.strike > 0.0)) {
        throw std::invalid_argument("spot and strike must be finite and positive");
    }
    if (!std::isfinite(in.time_to_maturity) || !(in.time_to_maturity > 0.0)) {
        throw std::invalid_argument("time_to_maturity must be finite and positive");
    }
    if (!std::isfinite(in.risk_free_rate)) {
        throw std::invalid_argument("risk_free_rate must be finite");
    }
    if (!std::isfinite(in.dividend_yield)) {
        throw std::invalid_argument("dividend_yield must be finite");
    }
    if (!std::isfinite(in.volatility) || !(in.volatility > 0.0)) {
        throw std::invalid_argument("volatility must be finite and positive");
    }
    if (in.payoff != PayoffStyle::Vanilla && in.payoff != PayoffStyle::Asian) {
        if (!std::isfinite(in.barrier) || !(in.barrier > 0.0)) {
            throw std::invalid_argument("barrier must be finite and positive for barrier options");
        }
    }
}

// Fast 256-bit PRNG (xoshiro256+) seeded deterministically via SplitMix64.
class Xoshiro256Plus {
public:
    explicit Xoshiro256Plus(std::uint64_t seed) {
        std::uint64_t z = seed + 0x9e3779b97f4a7c15ULL;
        for (auto& s : state_) {
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
            s = z ^ (z >> 31);
        }
    }

    std::uint64_t next_u64() noexcept {
        const std::uint64_t result = state_[0] + state_[3];
        const std::uint64_t t = state_[1] << 17;
        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];
        state_[2] ^= t;
        state_[3] = (state_[3] << 45) | (state_[3] >> 19);
        return result;
    }

    // Uniform double in (0, 1].
    double next_uniform_open0() noexcept {
        constexpr double kScale = 1.0 / 9007199254740992.0;  // 2^-53
        const std::uint64_t u = (next_u64() >> 11) | 1ULL;
        return static_cast<double>(u) * kScale;
    }

private:
    std::array<std::uint64_t, 4> state_{};
};

// Generate two standard normal variates via Box-Muller transform.
inline void box_muller_pair(Xoshiro256Plus& rng, double& z0, double& z1) noexcept {
    const double u1 = rng.next_uniform_open0();
    const double u2 = rng.next_uniform_open0();
    const double r = std::sqrt(-2.0 * std::log(u1));
    const double theta = kTwoPi * u2;
    z0 = r * std::cos(theta);
    z1 = r * std::sin(theta);
}

struct ChunkStats {
    double sum{0.0};
    double sample_sum{0.0};
    double sample_sum_sq{0.0};
    std::size_t sample_count{0};
};

ChunkStats simulate_chunk(std::size_t n,
                          unsigned int seed,
                          OptionType type,
                          double S,
                          double K,
                          double drift,
                          double vol_sqrtT,
                          bool antithetic) {
    Xoshiro256Plus rng(static_cast<std::uint64_t>(seed));
    ChunkStats stats;

    std::array<double, kBatchSize> z_buf{};
    std::array<double, kBatchSize> st_pos{};
    std::array<double, kBatchSize> st_neg{};

    if (antithetic) {
        const std::size_t pairs = n / 2;
        std::size_t done = 0;
        while (done < pairs) {
            const std::size_t chunk = std::min(kBatchSize, pairs - done);
            for (std::size_t i = 0; i + 1 < chunk; i += 2) {
                box_muller_pair(rng, z_buf[i], z_buf[i + 1]);
            }
            if (chunk % 2 == 1) {
                double unused = 0.0;
                box_muller_pair(rng, z_buf[chunk - 1], unused);
            }
            for (std::size_t i = 0; i < chunk; ++i) {
                const double vz = vol_sqrtT * z_buf[i];
                st_pos[i] = S * std::exp(drift + vz);
                st_neg[i] = S * std::exp(drift - vz);
            }
            if (type == OptionType::Call) {
                for (std::size_t i = 0; i < chunk; ++i) {
                    const double p1 = std::max(st_pos[i] - K, 0.0);
                    const double p2 = std::max(st_neg[i] - K, 0.0);
                    const double avg = 0.5 * (p1 + p2);
                    stats.sum += p1 + p2;
                    stats.sample_sum += avg;
                    stats.sample_sum_sq += avg * avg;
                }
            } else {
                for (std::size_t i = 0; i < chunk; ++i) {
                    const double p1 = std::max(K - st_pos[i], 0.0);
                    const double p2 = std::max(K - st_neg[i], 0.0);
                    const double avg = 0.5 * (p1 + p2);
                    stats.sum += p1 + p2;
                    stats.sample_sum += avg;
                    stats.sample_sum_sq += avg * avg;
                }
            }
            stats.sample_count += chunk;
            done += chunk;
        }
        if (n % 2 == 1) {
            double z0 = 0.0, unused = 0.0;
            box_muller_pair(rng, z0, unused);
            const double st = S * std::exp(drift + vol_sqrtT * z0);
            const double p = (type == OptionType::Call) ? std::max(st - K, 0.0) : std::max(K - st, 0.0);
            stats.sum += p;
            stats.sample_sum += p;
            stats.sample_sum_sq += p * p;
            stats.sample_count += 1;
        }
    } else {
        std::size_t done = 0;
        while (done < n) {
            const std::size_t chunk = std::min(kBatchSize, n - done);
            for (std::size_t i = 0; i + 1 < chunk; i += 2) {
                box_muller_pair(rng, z_buf[i], z_buf[i + 1]);
            }
            if (chunk % 2 == 1) {
                double unused = 0.0;
                box_muller_pair(rng, z_buf[chunk - 1], unused);
            }
            for (std::size_t i = 0; i < chunk; ++i) {
                st_pos[i] = S * std::exp(drift + vol_sqrtT * z_buf[i]);
            }
            if (type == OptionType::Call) {
                for (std::size_t i = 0; i < chunk; ++i) {
                    const double p = std::max(st_pos[i] - K, 0.0);
                    stats.sum += p;
                    stats.sample_sum += p;
                    stats.sample_sum_sq += p * p;
                }
            } else {
                for (std::size_t i = 0; i < chunk; ++i) {
                    const double p = std::max(K - st_pos[i], 0.0);
                    stats.sum += p;
                    stats.sample_sum += p;
                    stats.sample_sum_sq += p * p;
                }
            }
            stats.sample_count += chunk;
            done += chunk;
        }
    }
    return stats;
}

inline double vanilla_payoff(OptionType type, double spot, double strike) noexcept {
    return (type == OptionType::Call) ? std::max(spot - strike, 0.0)
                                      : std::max(strike - spot, 0.0);
}

inline double evaluate_path_payoff(const OptionInput& in,
                                   double terminal_s,
                                   double sum_s,
                                   double max_s,
                                   double min_s,
                                   std::size_t steps) noexcept {
    switch (in.payoff) {
        case PayoffStyle::Vanilla:
            return vanilla_payoff(in.type, terminal_s, in.strike);
        case PayoffStyle::Asian: {
            const double avg_s = sum_s / static_cast<double>(steps);
            return vanilla_payoff(in.type, avg_s, in.strike);
        }
        case PayoffStyle::UpAndOut:
            return (max_s < in.barrier) ? vanilla_payoff(in.type, terminal_s, in.strike) : 0.0;
        case PayoffStyle::DownAndOut:
            return (min_s > in.barrier) ? vanilla_payoff(in.type, terminal_s, in.strike) : 0.0;
        case PayoffStyle::UpAndIn:
            return (max_s >= in.barrier) ? vanilla_payoff(in.type, terminal_s, in.strike) : 0.0;
        case PayoffStyle::DownAndIn:
            return (min_s <= in.barrier) ? vanilla_payoff(in.type, terminal_s, in.strike) : 0.0;
    }
    return 0.0;
}

ChunkStats simulate_path_chunk(std::size_t n,
                               unsigned int seed,
                               const OptionInput& in,
                               std::size_t steps,
                               double drift_dt,
                               double vol_sqrt_dt,
                               bool antithetic) {
    Xoshiro256Plus rng(static_cast<std::uint64_t>(seed));
    ChunkStats stats;
    const double S0 = in.spot;

    auto run_single = [&]() -> double {
        double s = S0;
        double sum_s = 0.0;
        double max_s = S0;
        double min_s = S0;
        double z0 = 0.0, z1 = 0.0;
        bool has_cached = false;
        for (std::size_t step = 0; step < steps; ++step) {
            double z = 0.0;
            if (has_cached) {
                z = z1;
                has_cached = false;
            } else {
                box_muller_pair(rng, z0, z1);
                z = z0;
                has_cached = true;
            }
            s *= std::exp(drift_dt + vol_sqrt_dt * z);
            sum_s += s;
            if (s > max_s) max_s = s;
            if (s < min_s) min_s = s;
        }
        return evaluate_path_payoff(in, s, sum_s, max_s, min_s, steps);
    };

    if (antithetic) {
        const std::size_t pairs = n / 2;
        for (std::size_t i = 0; i < pairs; ++i) {
            double sp = S0, sm = S0;
            double sum_p = 0.0, sum_m = 0.0;
            double max_p = S0, max_m = S0;
            double min_p = S0, min_m = S0;
            double z0 = 0.0, z1 = 0.0;
            bool has_cached = false;
            for (std::size_t step = 0; step < steps; ++step) {
                double z = 0.0;
                if (has_cached) {
                    z = z1;
                    has_cached = false;
                } else {
                    box_muller_pair(rng, z0, z1);
                    z = z0;
                    has_cached = true;
                }
                const double vz = vol_sqrt_dt * z;
                sp *= std::exp(drift_dt + vz);
                sm *= std::exp(drift_dt - vz);
                sum_p += sp;
                sum_m += sm;
                if (sp > max_p) max_p = sp;
                if (sp < min_p) min_p = sp;
                if (sm > max_m) max_m = sm;
                if (sm < min_m) min_m = sm;
            }
            const double p1 = evaluate_path_payoff(in, sp, sum_p, max_p, min_p, steps);
            const double p2 = evaluate_path_payoff(in, sm, sum_m, max_m, min_m, steps);
            const double avg = 0.5 * (p1 + p2);
            stats.sum += p1 + p2;
            stats.sample_sum += avg;
            stats.sample_sum_sq += avg * avg;
            stats.sample_count += 1;
        }
        if (n % 2 == 1) {
            const double p = run_single();
            stats.sum += p;
            stats.sample_sum += p;
            stats.sample_sum_sq += p * p;
            stats.sample_count += 1;
        }
    } else {
        for (std::size_t i = 0; i < n; ++i) {
            const double p = run_single();
            stats.sum += p;
            stats.sample_sum += p;
            stats.sample_sum_sq += p * p;
            stats.sample_count += 1;
        }
    }
    return stats;
}
}  // namespace

MonteCarloEngine::MonteCarloEngine(MonteCarloConfig config) : config_(config) {
    if (config_.paths == 0) throw std::invalid_argument("paths must be > 0");
    if (config_.steps == 0) config_.steps = 1;
    if (config_.threads == 0) {
        config_.threads = std::thread::hardware_concurrency();
        if (config_.threads == 0) config_.threads = 1;
    }
    if (config_.threads > 1) {
        pool_ = std::make_shared<ThreadPool>(config_.threads);
    }
}

PricingResult MonteCarloEngine::price(const OptionInput& in) const {
    validate(in);

    auto run_mc = [&](const OptionInput& opt) -> PricingResult {
        const double S = opt.spot, K = opt.strike, T = opt.time_to_maturity;
        const double r = opt.risk_free_rate, q_div = opt.dividend_yield, sigma = opt.volatility;
        const double drift = (r - q_div - 0.5 * sigma * sigma) * T;
        const double vol_sqrtT = sigma * std::sqrt(T);
        const double df = std::exp(-r * T);

        const std::size_t n_threads = config_.threads;
        const bool use_multistep = (opt.payoff != PayoffStyle::Vanilla) || (config_.steps > 1);
        const std::size_t effective_steps =
            use_multistep ? std::max<std::size_t>(config_.steps, 2) : 1;
        const double dt = T / static_cast<double>(effective_steps);
        const double drift_dt = (r - q_div - 0.5 * sigma * sigma) * dt;
        const double vol_sqrt_dt = sigma * std::sqrt(dt);

        ChunkStats total;

        if (n_threads == 1 || !pool_) {
            // Fast path: execute directly on caller thread without synchronization overhead.
            total = use_multistep
                        ? simulate_path_chunk(config_.paths, config_.seed, opt, effective_steps,
                                              drift_dt, vol_sqrt_dt, config_.antithetic)
                        : simulate_chunk(config_.paths, config_.seed, opt.type, S, K,
                                         drift, vol_sqrtT, config_.antithetic);
        } else {
            const std::size_t per_thread = config_.paths / n_threads;
            const std::size_t remainder = config_.paths % n_threads;

            std::vector<ChunkStats> partial(n_threads);
            std::vector<std::future<void>> futures;
            futures.reserve(n_threads);

            for (std::size_t t = 0; t < n_threads; ++t) {
                const std::size_t n = per_thread + (t < remainder ? 1 : 0);
                const unsigned int seed = config_.seed + static_cast<unsigned int>(t) * 7919u;
                futures.push_back(pool_->submit([&, t, n, seed]() {
                    partial[t] = use_multistep
                                     ? simulate_path_chunk(n, seed, opt, effective_steps,
                                                           drift_dt, vol_sqrt_dt, config_.antithetic)
                                     : simulate_chunk(n, seed, opt.type, S, K,
                                                      drift, vol_sqrtT, config_.antithetic);
                }));
            }
            for (auto& f : futures) f.get();
            for (const auto& s : partial) {
                total.sum += s.sum;
                total.sample_sum += s.sample_sum;
                total.sample_sum_sq += s.sample_sum_sq;
                total.sample_count += s.sample_count;
            }
        }

        PricingResult out;
        out.instrument = opt.instrument;
        out.price = df * (total.sum / static_cast<double>(config_.paths));
        if (total.sample_count > 1) {
            const double n_samples = static_cast<double>(total.sample_count);
            const double mean = total.sample_sum / n_samples;
            const double var = std::max(0.0, (total.sample_sum_sq / n_samples) - mean * mean);
            out.std_error = df * std::sqrt(var / n_samples);
        }
        return out;
    };

    PricingResult res = run_mc(in);
    if (config_.compute_greeks) {
        // Common Random Numbers (CRN) central finite differences using identical PRNG seeds.
        const double dS = std::max(1e-4, 0.01 * in.spot);
        OptionInput up_s = in;
        up_s.spot = in.spot + dS;
        OptionInput dn_s = in;
        dn_s.spot = in.spot - dS;
        const double p_up_s = run_mc(up_s).price;
        const double p_dn_s = run_mc(dn_s).price;
        res.greeks.delta = (p_up_s - p_dn_s) / (2.0 * dS);
        res.greeks.gamma = (p_up_s - 2.0 * res.price + p_dn_s) / (dS * dS);

        const double dVol = std::min(0.005, 0.5 * in.volatility);
        OptionInput up_v = in;
        up_v.volatility = in.volatility + dVol;
        OptionInput dn_v = in;
        dn_v.volatility = in.volatility - dVol;
        res.greeks.vega = (run_mc(up_v).price - run_mc(dn_v).price) / (2.0 * dVol);
    }
    return res;
}

}  // namespace optpricer::domain
