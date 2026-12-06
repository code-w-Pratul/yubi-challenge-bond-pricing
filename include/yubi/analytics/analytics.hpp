// yubi/analytics/analytics.hpp
//
// CONTRACT
//   Duration and convexity of a bond at a settlement date, for a periodic-
//   compounding yield y with frequency m, using the same PricingSetup as the
//   pricer (so the same w, k and cash flows). With e_k = k + w and base = 1 + y/m:
//
//     tau_k      = e_k / m                                  years
//     PV_k       = CF_k / base^(e_k)
//     dirty      = SUM_k PV_k
//     Macaulay   = SUM_k tau_k * PV_k / dirty
//     Modified   = Macaulay / base
//     Convexity  = (1/dirty) * SUM_k CF_k * tau_k * (tau_k + 1/m) / base^(m*tau_k + 2)
//
//   (m * tau_k = e_k, so the convexity exponent is computed as e_k + 2.)
//
//   MEANING (and why the formulas are right): with P(y) = SUM CF_k * base^(-e_k),
//     Modified  = -(1/P) dP/dy        Convexity = (1/P) d2P/dy2,
//   derivatives with respect to the periodic-compounding yield y, taken on the
//   DIRTY price. Tests check this with central finite differences.
//
//   ASSUMPTIONS (stated, because they affect results)
//   B1. tau_k is measured on the coupon-period grid, tau_k = (k + w)/m, NOT as a
//       day-count year fraction from the settlement date. For ACT/365F or ACT/ACT
//       a period is not exactly 1/m years, so tau differs slightly from
//       DC(settle, date_k). This follows the specified master formula.
//   B2. Analytics are on the DIRTY price. Clean-price sensitivity differs because
//       accrued interest does not depend on y; per unit of dirty price the
//       relative sensitivities above are the standard quoted figures.
//   B3. Zero-coupon bond on a coupon date: Macaulay = time to maturity = n/m
//       exactly (single flow at tau = n/m).
//   B4. Units: durations are in years, convexity in years^2. Unrounded; plain
//       left-to-right summation in double precision.
//
//   ERRORS (never returns a number on failure)
//     NonFinite / InvalidYield : yield NaN/inf or 1 + y/m <= 0
//     InvalidFrequency / InvalidInput : malformed setup (no flows, w outside (0, 1])
//     NumericalFailure : a sum overflows or the dirty price is not finite and positive
#pragma once

#include "yubi/domain/result.hpp"
#include "yubi/pricing/pricing.hpp"

namespace yubi {

struct Analytics {
  double macaulay = 0.0;   // years
  double modified = 0.0;   // years
  double convexity = 0.0;  // years^2
};

Result<Analytics> compute_analytics(const PricingSetup& setup, double yield);

}  // namespace yubi
