// yubi/schedule/schedule.hpp
//
// CONTRACT
//   generate_schedule builds the coupon-date grid BACKWARD from maturity.
//   It only produces dates. It never discounts, prices or touches amounts.
//
//   Output: Schedule.dates, strictly increasing, dates.front() == issue,
//   dates.back() == maturity, maturity appearing exactly once. Periods = size-1.
//
//   GRID RULE. step = 12 / frequency months. The i-th date back from maturity is
//   derived from the maturity ANCHOR (never from the previous date), so month-end
//   clamping cannot drift:
//     - END-OF-MONTH RULE: if maturity is the last day of its month, EVERY grid
//       date is the last day of its month (maturity 2024-02-29, semiannual ->
//       2023-08-31, 2023-02-28, ...).
//     - otherwise each date keeps maturity's day-of-month, clamped to the last
//       day of shorter months (maturity 2025-08-30, semiannual -> 2025-02-28,
//       2024-08-30, 2024-02-29, ...; returns to the 30th, no drift).
//   ASSUMPTION: this EOM rule is fixed, not a per-bond flag. A bond whose
//   maturity is a true month-end but whose coupons fall on the 30th (e.g.
//   30 Jun / 30 Dec) is therefore not supported and is rejected as a stub.
//
//   STUBS ARE REJECTED. Generation walks back from maturity until it reaches or
//   passes the issue date. If it lands exactly on the issue date the schedule is
//   regular. If it steps past the issue date, the first period would be a
//   short/long stub and the call returns ErrorCode::UnsupportedStub. Stubs are
//   never silently shortened, merged or extended.
//
//   Errors: InvalidFrequency (not 1, 2, 4, 12), InvalidDateOrder (issue >= maturity),
//   UnsupportedStub.
//
//   locate_period(schedule, settlement) finds the coupon period containing the
//   settlement date: previous = last grid date <= settlement, next = first grid
//   date STRICTLY AFTER settlement. A settlement exactly on a coupon date
//   therefore has that date as `previous` (the coupon is excluded from future
//   flows; there is no ex-coupon period). Errors: SettlementBeforeIssue,
//   MaturedBond (settlement >= maturity).
#pragma once

#include <cstddef>
#include <vector>

#include "yubi/domain/date.hpp"
#include "yubi/domain/result.hpp"

namespace yubi {

struct Schedule {
  std::vector<Date> dates;  // issue ... maturity, strictly increasing
  int frequency = 0;
};

struct Period {
  Date previous;
  Date next;
  std::size_t next_index;  // index of `next` in Schedule::dates (>= 1)
};

Result<Schedule> generate_schedule(const Date& issue, const Date& maturity, int frequency);

Result<Period> locate_period(const Schedule& schedule, const Date& settlement);

}  // namespace yubi
