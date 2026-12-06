#include "yubi/yield_solver/yield_solver.hpp"

#include <algorithm>
#include <cmath>

#include "yubi/validation/validation.hpp"

namespace yubi {

const char* to_string(SolverStatus status) {
  switch (status) {
    case SolverStatus::Converged: return "Converged";
    case SolverStatus::InvalidInput: return "InvalidInput";
    case SolverStatus::Unbracketed: return "Unbracketed";
    case SolverStatus::MaxIterations: return "MaxIterations";
    case SolverStatus::NumericalFailure: return "NumericalFailure";
  }
  return "Unknown";
}

namespace {

bool finite_positive(double x) { return std::isfinite(x) && x > 0.0; }

// Returns an empty string when options are valid, otherwise the reason.
std::string check_options(const SolverOptions& o) {
  if (!(std::isfinite(o.lower_fraction) && o.lower_fraction > 0.0 && o.lower_fraction < 1.0))
    return "lower_fraction must be in (0, 1)";
  if (!std::isfinite(o.initial_upper_yield)) return "initial_upper_yield must be finite";
  if (!std::isfinite(o.max_upper_yield) || o.max_upper_yield < o.initial_upper_yield)
    return "max_upper_yield must be finite and >= initial_upper_yield";
  if (!(std::isfinite(o.min_discount_base) && o.min_discount_base > 0.0 &&
        o.min_discount_base <= 1.0 - o.lower_fraction))
    return "min_discount_base must be in (0, 1 - lower_fraction]";
  if (!finite_positive(o.price_tolerance)) return "price_tolerance must be finite and > 0";
  if (!finite_positive(o.yield_tolerance)) return "yield_tolerance must be finite and > 0";
  if (o.max_iterations < 1) return "max_iterations must be >= 1";
  return {};
}

}  // namespace

SolverResult solve_yield(const PricingSetup& setup, double price, PriceKind kind, const SolverOptions& opt) {
  SolverResult r;
  const auto fail = [&r](SolverStatus s, std::string msg) {
    r.status = s;
    r.yield = std::numeric_limits<double>::quiet_NaN();
    r.message = std::move(msg);
    return r;
  };

  // ---- input validation (nothing is solved on failure)
  if (kind != PriceKind::Clean && kind != PriceKind::Dirty) {
    return fail(SolverStatus::InvalidInput, "unknown price kind");
  }
  if (setup.frequency != 1 && setup.frequency != 2 && setup.frequency != 4 && setup.frequency != 12) {
    return fail(SolverStatus::InvalidInput, "pricing setup has a non-standard frequency");
  }
  if (setup.flows.empty() || !(setup.w > 0.0 && setup.w <= 1.0) || !std::isfinite(setup.accrued)) {
    return fail(SolverStatus::InvalidInput, "pricing setup has no flows or an invalid w/accrued");
  }
  if (const std::string why = check_options(opt); !why.empty()) {
    return fail(SolverStatus::InvalidInput, "options: " + why);
  }
  const auto checked = validation::validate_price(price);
  if (!checked.ok()) return fail(SolverStatus::InvalidInput, "price: " + checked.error().message);

  const double m = static_cast<double>(setup.frequency);
  const double target = kind == PriceKind::Dirty ? price : price + setup.accrued;
  if (!finite_positive(target)) {
    return fail(SolverStatus::NumericalFailure, "target dirty price is not finite and positive");
  }

  // f(y) = dirty(y) - target, strictly decreasing. +inf/-target are meaningful (see header).
  const auto f = [&](double y) { return discounted_sum(setup, 1.0 + y / m) - target; };

  double lo = -opt.lower_fraction * m;
  double hi = opt.initial_upper_yield;
  if (!(hi > lo)) return fail(SolverStatus::InvalidInput, "options: initial_upper_yield must exceed the initial lower yield");
  double flo = f(lo);
  r.bracket_low = lo;
  r.bracket_high = hi;
  if (std::isnan(flo)) return fail(SolverStatus::NumericalFailure, "NaN at lower bracket end");

  double fhi = std::numeric_limits<double>::quiet_NaN();
  if (flo < 0.0) {
    // Price above dirty(lo): move toward -m (base / 10 per step) until dirty >= target.
    double base = 1.0 + lo / m;
    while (flo < 0.0) {
      if (base <= opt.min_discount_base) {
        r.residual = flo;
        return fail(SolverStatus::Unbracketed,
                    "price is above the price at the lowest searched yield (1 + y/m = " +
                        std::to_string(opt.min_discount_base) + ")");
      }
      hi = lo;  // old lo has f < 0 and becomes the new hi
      fhi = flo;
      base = std::max(base / 10.0, opt.min_discount_base);
      lo = m * (base - 1.0);
      flo = f(lo);
      ++r.expansions;
      if (std::isnan(flo)) return fail(SolverStatus::NumericalFailure, "NaN while expanding the lower bracket");
    }
  } else {
    fhi = f(hi);
    if (std::isnan(fhi)) return fail(SolverStatus::NumericalFailure, "NaN at upper bracket end");
    double step = hi - lo;
    while (fhi > 0.0) {
      if (hi >= opt.max_upper_yield) {
        r.bracket_low = lo;
        r.bracket_high = hi;
        r.residual = fhi;
        return fail(SolverStatus::Unbracketed,
                    "price is below the price at the highest searched yield (" +
                        std::to_string(opt.max_upper_yield) + ")");
      }
      lo = hi;  // old hi has f > 0 and becomes the new lo
      flo = fhi;
      step *= 2.0;
      hi = std::min(lo + step, opt.max_upper_yield);
      fhi = f(hi);
      ++r.expansions;
      if (std::isnan(fhi)) return fail(SolverStatus::NumericalFailure, "NaN while expanding the upper bracket");
    }
  }
  r.bracket_low = lo;
  r.bracket_high = hi;
  // Invariant from here on: f(lo) >= 0 >= f(hi).

  // ---- bisection
  for (int it = 1; it <= opt.max_iterations; ++it) {
    const double mid = lo + (hi - lo) / 2.0;
    if (!(mid > lo && mid < hi)) {
      return fail(SolverStatus::NumericalFailure, "bracket can no longer be split in double precision");
    }
    const double fmid = f(mid);
    r.iterations = it;
    r.residual = fmid;
    if (std::isnan(fmid)) return fail(SolverStatus::NumericalFailure, "NaN during bisection");

    if (fmid > 0.0) lo = mid; else hi = mid;
    r.bracket_low = lo;
    r.bracket_high = hi;

    const bool price_ok = std::fabs(fmid) <= opt.price_tolerance * target;
    const bool yield_ok = (hi - lo) <= opt.yield_tolerance * std::max(1.0, std::fabs(mid));
    if (price_ok || yield_ok) {
      r.status = SolverStatus::Converged;
      r.yield = mid;
      r.message.clear();
      return r;
    }
  }
  return fail(SolverStatus::MaxIterations,
              "no convergence within " + std::to_string(opt.max_iterations) + " iterations");
}

}  // namespace yubi
