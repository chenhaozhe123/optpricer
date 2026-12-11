#pragma once
#include "optpricer/domain/option_input.hpp"

namespace optpricer::domain {

struct ImpliedVolResult {
    double volatility{0.0};
    int iterations{0};
    bool converged{false};
};

// Newton-Raphson implied volatility solver.
ImpliedVolResult implied_volatility_newton(const OptionInput& input,
                                           double initial_guess = 0.2,
                                           double tolerance = 1e-6,
                                           int max_iterations = 100);

}  // namespace optpricer::domain
