#include "yubi/analytics/analytics.hpp"

#include <cmath>

#include "yubi/validation/validation.hpp"

namespace yubi {

Result<Analytics> compute_analytics(const PricingSetup& setup, double yield) {
  auto y = validation::validate_yield(yield, setup.frequency);
  if (!y.ok()) return y.error();
  if (setup.flows.empty() || !(setup.w > 0.0 && setup.w <= 1.0)) {
    return Error{ErrorCode::InvalidInput, "pricing setup has no flows or an invalid w"};
  }

  const double m = static_cast<double>(setup.frequency);
  const double base = 1.0 + yield / m;  // > 0 by validation

  double dirty = 0.0;
  double weighted_time = 0.0;  // SUM tau_k * PV_k
  double convexity_sum = 0.0;  // SUM CF_k * tau_k * (tau_k + 1/m) / base^(e_k + 2)
  for (const DiscountedFlow& f : setup.flows) {
    if (f.amount == 0.0) continue;  // contributes exactly 0; avoids 0/0 = NaN when base^e underflows
    const double e = static_cast<double>(f.k) + setup.w;  // = m * tau_k
    const double tau = e / m;
    const double pv = f.amount / std::pow(base, e);
    dirty += pv;
    weighted_time += tau * pv;
    convexity_sum += f.amount * tau * (tau + 1.0 / m) / std::pow(base, e + 2.0);
  }
  if (!std::isfinite(dirty) || !(dirty > 0.0) || !std::isfinite(weighted_time) ||
      !std::isfinite(convexity_sum)) {
    return Error{ErrorCode::NumericalFailure, "analytics overflowed or the dirty price is not finite and positive"};
  }

  Analytics out;
  out.macaulay = weighted_time / dirty;
  out.modified = out.macaulay / base;
  out.convexity = convexity_sum / dirty;
  if (!std::isfinite(out.macaulay) || !std::isfinite(out.modified) || !std::isfinite(out.convexity)) {
    return Error{ErrorCode::NumericalFailure, "analytics result is not finite"};
  }
  return out;
}

}  // namespace yubi
