// yubi/cashflows/cashflows.hpp
//
// CONTRACT
//   generate_cash_flows lists the FUTURE cash flows of a bond as of a
//   settlement date, using a schedule from generate_schedule. It does not
//   discount and does not generate dates.
//
//   Each CashFlow is one record per payment date with two unrounded components:
//     coupon    = face * coupon_rate / frequency   (regular period; 0 for ZeroCoupon)
//     principal = face on the maturity date only, 0 elsewhere
//   So the maturity record carries coupon AND principal. Principal is paid
//   exactly once; the maturity date appears exactly once.
//
//   FixedBullet: one record per schedule date after the issue date.
//   ZeroCoupon : a single record at maturity with coupon 0.
//   (The schedule of a ZeroCoupon bond is still generated, and must be regular,
//   so the pricing exponent k + w has a well-defined period grid.
//   ASSUMPTION: a zero-coupon issue date off that grid is rejected as a stub.)
//
//   EXCLUSION RULE: only dates strictly AFTER settlement are included. A flow
//   on the settlement date is excluded (no ex-coupon period is modelled: the
//   holder at settlement does not receive that day's coupon).
//   Flows[0] is the "next coupon" (k = 0 in the pricing formula).
//
//   Errors: InvalidInput (schedule does not match the bond: issue, maturity or
//   frequency differ), SettlementBeforeIssue, MaturedBond (settlement >= maturity).
//   Hence a successful result is never empty.
//
//   No rounding is applied to amounts.
#pragma once

#include <cstddef>
#include <vector>

#include "yubi/domain/bond.hpp"
#include "yubi/domain/date.hpp"
#include "yubi/domain/result.hpp"
#include "yubi/schedule/schedule.hpp"

namespace yubi {

struct CashFlow {
  Date date;
  double coupon;
  double principal;
  std::size_t schedule_index;  // index of `date` in Schedule::dates (lets pricing derive k)
  double total() const { return coupon + principal; }
};

Result<std::vector<CashFlow>> generate_cash_flows(const Bond& bond, const Schedule& schedule,
                                                  const Date& settlement);

}  // namespace yubi
