// yubi/yield_solver/yield_solver.hpp
//
// CONTRACT
//   solve_yield finds the yield y (periodic compounding, frequency m = bond
//   frequency) such that the exact pricing function of pricing.hpp reproduces a
//   given market price:
//       dirty(y) = target,   target = price            if kind == Dirty
//                                    = price + accrued if kind == Clean
//   It inverts price_from_yield's own formula (via discounted_sum), so a price
//   produced by price_from_yield round-trips. The input price kind is an
//   explicit parameter; there is no default.
//
//   WHY BISECTION IS VALID: for non-negative cash flows dirty(y) is strictly
//   decreasing in y on y > -m (each term CF/(1+y/m)^(k+w) with k + w > 0 is
//   strictly decreasing). So the root, if it exists, is unique and a bracket
//   [lo, hi] with dirty(lo) >= target >= dirty(hi) is always safe.
//
//   BRACKET AND EXPANSION POLICY (all limits in SolverOptions)
//     1. Start with lo = -lower_fraction * m (default -0.99*m, i.e. 1 + y/m = 0.01)
//        and hi = initial_upper_yield (default 1.0 = 100%).
//     2. If dirty(lo) < target: the price is above the price at lo. Lower the
//        bracket toward -m by dividing the base 1 + lo/m by 10 each step, down to
//        min_discount_base (default 1e-12). The previous lo becomes hi.
//        Still below target at the floor -> Unbracketed.
//     3. Else if dirty(hi) > target: the price is below the price at hi. Double
//        the bracket width upward (lo = old hi) until dirty(hi) <= target, capped
//        at max_upper_yield (default 1000 = 100,000%). Still above at the cap ->
//        Unbracketed.
//     So "Unbracketed" means "no yield within [-m*(1 - min_discount_base), max_upper_yield]
//     reproduces this price". It does not prove the price is unattainable at yields
//     beyond those limits.
//     Overflow/underflow at an evaluation point is classified, not treated as an
//     error: a sum of +inf at low yield means price > any finite target (move up);
//     a sum of 0 at high yield means price < any positive target (move down).
//
//   TERMINATION (status Converged when either holds, after each bisection step)
//     price:  |dirty(y) - target| <= price_tolerance * target        (RELATIVE; default 1e-12)
//     yield:  bracket width <= yield_tolerance * max(1, |y|)         (default 1e-14)
//   An absolute price tolerance is deliberately not used: at extreme yields prices
//   are tiny (1e-12 and below) and an absolute tolerance would accept any yield.
//   The reported yield is the last midpoint; its error is at most the final bracket
//   width. `residual` = dirty(yield) - target (same for clean or dirty input).
//
//   STATUS CODES
//     Converged         yield, residual and iterations are valid.
//     InvalidInput      price NaN/inf/<= 0, unknown PriceKind, bad options, or a setup
//                       with non-standard frequency / no flows. Nothing is solved.
//     Unbracketed       see policy above.
//     MaxIterations     bisection did not meet either tolerance within max_iterations
//                       (default 200; bisection step count only, not expansion steps).
//     NumericalFailure  NaN produced, target not finite, or the bracket can no longer
//                       be split in doubles.
//   On ANY status other than Converged the `yield` field is NaN, never a best guess.
//   `residual` then holds the last evaluated residual (NaN if none) and
//   bracket_low/high the final bracket, for diagnostics.
//
//   `iterations` counts bisection steps; `expansions` counts bracket expansion steps.
//   No exceptions; no rounding.
#pragma once

#include <limits>
#include <string>

#include "yubi/pricing/pricing.hpp"

namespace yubi {

enum class PriceKind { Clean, Dirty };

enum class SolverStatus { Converged, InvalidInput, Unbracketed, MaxIterations, NumericalFailure };

const char* to_string(SolverStatus status);

struct SolverOptions {
  double lower_fraction = 0.99;          // initial lo = -lower_fraction * m, in (0, 1)
  double initial_upper_yield = 1.0;      // initial hi, must be > initial lo
  double max_upper_yield = 1000.0;       // expansion cap, >= initial_upper_yield
  double min_discount_base = 1e-12;      // expansion floor for 1 + y/m, in (0, 1 - lower_fraction]
  double price_tolerance = 1e-12;        // relative to target, > 0
  double yield_tolerance = 1e-14;        // relative to max(1, |y|), > 0
  int max_iterations = 200;              // >= 1
};

struct SolverResult {
  SolverStatus status = SolverStatus::InvalidInput;
  double yield = std::numeric_limits<double>::quiet_NaN();     // valid only if Converged
  int iterations = 0;
  int expansions = 0;
  double residual = std::numeric_limits<double>::quiet_NaN();  // dirty(yield) - target
  double bracket_low = std::numeric_limits<double>::quiet_NaN();
  double bracket_high = std::numeric_limits<double>::quiet_NaN();
  std::string message;  // human-readable reason; empty on success
};

SolverResult solve_yield(const PricingSetup& setup, double price, PriceKind kind,
                         const SolverOptions& options = SolverOptions{});

}  // namespace yubi
