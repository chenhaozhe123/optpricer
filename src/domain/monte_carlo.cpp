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
    if (!std::isfinite(in.volatility) || !(in.volatility > 0.0)) {
        throw std::invalid_argument("volatility must be finite and positive");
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
}  // namespace

MonteCarloEngine::MonteCarloEngine(MonteCarloConfig config) : config_(config) {
    if (config_.paths == 0) throw std::invalid_argument("paths must be > 0");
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
    const double S = in.spot, K = in.strike, T = in.time_to_maturity;
    const double r = in.risk_free_rate, sigma = in.volatility;
    const double drift = (r - 0.5 * sigma * sigma) * T;
    const double vol_sqrtT = sigma * std::sqrt(T);
    const double df = std::exp(-r * T);

    const std::size_t n_threads = config_.threads;
    ChunkStats total;

    if (n_threads == 1 || !pool_) {
        // Fast path: execute directly on caller thread without synchronization overhead.
        total = simulate_chunk(config_.paths, config_.seed, in.type, S, K,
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
                partial[t] = simulate_chunk(n, seed, in.type, S, K,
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

    PricingResult res;
    res.instrument = in.instrument;
    res.price = df * (total.sum / static_cast<double>(config_.paths));
    if (total.sample_count > 1) {
        const double n_samples = static_cast<double>(total.sample_count);
        const double mean = total.sample_sum / n_samples;
        const double var = std::max(0.0, (total.sample_sum_sq / n_samples) - mean * mean);
        res.std_error = df * std::sqrt(var / n_samples);
    }
    return res;
}

}  // namespace optpricer::domain
