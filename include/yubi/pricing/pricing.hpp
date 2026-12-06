// yubi/pricing/pricing.hpp
//
// CONTRACT
//   Prices a bond at a settlement date from a periodic-compounding yield y with
//   compounding frequency m = the bond's coupon frequency.
//
//   MASTER FORMULA (n = number of remaining cash flows' periods, k = 0 is the
//   next coupon date):
//     w       = DC(settle, next) / DC(prev, next)      remaining fraction of the current period
//     dirty   = SUM_k CF_k / (1 + y/m)^(k + w)
//     accrued = coupon * (1 - w)
//     clean   = dirty - accrued
//   where prev = last grid date <= settlement, next = first grid date > settlement,
//   coupon = face * rate / m, and CF_k = coupon + principal paid on that date.
//   Settlement exactly on a coupon date: that coupon is excluded, prev = settlement,
//   so w = 1 and accrued = 0.
//
//   For a ZeroCoupon bond the only cash flow is face at maturity; its k is the
//   number of whole periods between the next grid date and maturity, so the
//   exponent is k + w = (periods to maturity - 1) + w = m * T (T in years on the
//   period grid), i.e. dirty = face / (1 + y/m)^(m*T).
//
//   ASSUMPTIONS (stated, because they affect results)
//   A1. DC(a, b) is the convention's YEAR FRACTION from yubi::year_fraction, for all
//       five conventions. For ACT/ACT ISDA that is the per-calendar-year sum, so w is
//       a ratio of year fractions, not of raw day counts. For ACT/365F, ACT/360 and
//       30/360 the ratio equals the ratio of integer day counts (the divisor cancels).
//   A2. accrued uses the literal form coupon * (1 - w), so that dirty, accrued and w
//       are consistent with each other. It equals coupon * DC(prev, settle)/DC(prev, next)
//       only when DC is additive over [prev, settle, next]. Day counts ACT/365F,
//       ACT/360 and ACT/ACT ISDA are additive; 30/360 US and 30E/360 can be
//       non-additive around month-ends. Example (30/360 US): prev 2024-02-29,
//       settle 2024-03-15, next 2024-03-31 gives DC(prev,settle)=15, DC(settle,next)=16,
//       DC(prev,next)=30, so 1-w = 14/30 here, not 15/30. This is covered by a test.
//   A3. No ex-coupon period, no rounding of any intermediate value. Round only for display.
//   A4. Summation is plain left-to-right in double precision (k ascending). No
//       compensated summation. Results are deterministic for a given build.
//   A5. Pricing consumes a Schedule and cash flows; it never generates dates.
//
//   STRUCTURE
//     prepare_pricing(...)  does all date and day-count work once (w, accrued,
//                           flows with their k). price_from_yield(setup, y) is pure
//                           arithmetic on that setup and is what a solver calls
//                           repeatedly.
//
//   ERRORS
//     prepare_pricing: SettlementBeforeIssue, MaturedBond, InvalidInput (schedule does
//       not match bond), NumericalFailure (w outside (0, 1], or non-positive period day count).
//     price_from_yield: NonFinite / InvalidYield (y NaN/inf or 1 + y/m <= 0),
//       NumericalFailure (dirty overflows to inf or is not > 0).
//   A failure never returns a number.
#pragma once

#include <vector>

#include "yubi/domain/bond.hpp"
#include "yubi/domain/date.hpp"
#include "yubi/domain/result.hpp"
#include "yubi/schedule/schedule.hpp"

namespace yubi {

struct DiscountedFlow {
  double amount;  // CF_k = coupon + principal on that date
  int k;          // whole periods after the next grid date (k = 0: next date)
};

struct PricingSetup {
  int frequency = 0;  // m
  double w = 0.0;     // remaining fraction of the current period, in (0, 1]
  double accrued = 0.0;
  std::vector<DiscountedFlow> flows;
};

struct Price {
  double dirty = 0.0;
  double accrued = 0.0;
  double clean = 0.0;
  double w = 0.0;
};

Result<PricingSetup> prepare_pricing(const Bond& bond, const Schedule& schedule,
                                     const Date& settlement);

// dirty = SUM amount / (1 + y/m)^(k + w); see CONTRACT. `clean` is dirty - accrued.
Result<Price> price_from_yield(const PricingSetup& setup, double yield);

// UNCHECKED core: SUM amount / base^(k + w) with base = 1 + y/m. Precondition: base > 0.
// May return +inf (overflow, base near 0), 0 (underflow, very large base) or NaN;
// callers (the yield solver) must classify those. price_from_yield uses this and
// rejects non-finite or non-positive results.
double discounted_sum(const PricingSetup& setup, double base);

}  // namespace yubi
