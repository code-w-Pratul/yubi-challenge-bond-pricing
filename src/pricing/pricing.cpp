#include "yubi/pricing/pricing.hpp"

#include <cmath>

#include "yubi/cashflows/cashflows.hpp"
#include "yubi/conventions/day_count.hpp"
#include "yubi/validation/validation.hpp"

namespace yubi {

Result<PricingSetup> prepare_pricing(const Bond& bond, const Schedule& schedule, const Date& settlement) {
  auto period = locate_period(schedule, settlement);
  if (!period.ok()) return period.error();
  auto flows = generate_cash_flows(bond, schedule, settlement);
  if (!flows.ok()) return flows.error();

  const Period& p = period.value();
  auto remaining = year_fraction(bond.day_count(), settlement, p.next);  // DC(settle, next)
  auto full = year_fraction(bond.day_count(), p.previous, p.next);       // DC(prev, next)
  if (!remaining.ok()) return remaining.error();
  if (!full.ok()) return full.error();
  if (!(full.value() > 0.0)) {
    return Error{ErrorCode::NumericalFailure, "day count of the coupon period is not positive"};
  }
  const double w = remaining.value() / full.value();
  if (!(w > 0.0 && w <= 1.0)) {
    return Error{ErrorCode::NumericalFailure,
                 "remaining period fraction w is outside (0, 1] under this day count"};
  }

  PricingSetup setup;
  setup.frequency = bond.frequency();
  setup.w = w;
  setup.accrued = bond.coupon_per_period() * (1.0 - w);
  setup.flows.reserve(flows.value().size());
  for (const CashFlow& cf : flows.value()) {
    setup.flows.push_back(DiscountedFlow{cf.total(), static_cast<int>(cf.schedule_index - p.next_index)});
  }
  return setup;
}

double discounted_sum(const PricingSetup& setup, double base) {
  double sum = 0.0;
  for (const DiscountedFlow& f : setup.flows) {
    // A zero-amount flow (coupon rate 0) contributes exactly 0. Skipping it matters: at extreme
    // yields base^e can underflow to 0 and 0/0 would be NaN. Exact comparison is intended:
    // the amount is the literal product face * 0.0 / m, which is exactly zero.
    if (f.amount == 0.0) continue;
    sum += f.amount / std::pow(base, static_cast<double>(f.k) + setup.w);
  }
  return sum;
}

Result<Price> price_from_yield(const PricingSetup& setup, double yield) {
  auto y = validation::validate_yield(yield, setup.frequency);
  if (!y.ok()) return y.error();

  const double base = 1.0 + yield / setup.frequency;  // > 0 by validation
  const double dirty = discounted_sum(setup, base);
  if (!std::isfinite(dirty) || !(dirty > 0.0)) {
    return Error{ErrorCode::NumericalFailure, "dirty price is not a finite positive number at this yield"};
  }
  Price out;
  out.dirty = dirty;
  out.accrued = setup.accrued;
  out.clean = dirty - setup.accrued;
  out.w = setup.w;
  return out;
}

}  // namespace yubi
