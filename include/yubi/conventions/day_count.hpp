// yubi/conventions/day_count.hpp
//
// CONTRACT
//   year_fraction(convention, start, end) returns the accrual year fraction
//   between two dates under one of five conventions. Requires start <= end;
//   end < start returns ErrorCode::InvalidInput (never a negative fraction).
//   start == end returns 0.
//
//   Day counting is split from the year fraction where the convention defines
//   an integer day count (ACT, 30/360 US, 30E/360). Those integer counts are
//   public so tests can check them exactly. ACT/ACT ISDA has no single integer
//   count (it is a sum over calendar years), so only its year fraction exists.
//
// DEFINITIONS (D1/M1/Y1 = start, D2/M2/Y2 = end)
//
//   ACT/365F      = actual_days / 365. Leap years do not change the divisor.
//   ACT/360       = actual_days / 360.
//
//   ACT/ACT ISDA  (ISDA 2006 Definitions, 4.16(b))
//                 = (actual days falling in a non-leap year) / 365
//                 + (actual days falling in a leap year)     / 366.
//                 Equivalent closed form for Y1 < Y2:
//                   (Jan1(Y1+1) - start)/len(Y1) + (Y2 - Y1 - 1) + (end - Jan1(Y2))/len(Y2)
//                 and for Y1 == Y2: (end - start)/len(Y1), len(Y) = 365 or 366.
//                 Day ranges are half-open [start, end): the start day is counted,
//                 the end day is not.
//
//   30/360 US     (a.k.a. 30U/360, "Bond Basis" with NASD/SIFMA February rules)
//                 days = 360*(Y2-Y1) + 30*(M2-M1) + (D2'-D1'), year fraction = days/360, where
//                 applied in this order:
//                   1. if start AND end are both the last day of February: D2 = 30
//                   2. if start is the last day of February:               D1 = 30
//                   3. if D2 == 31 and D1 >= 30 (D1 after step 2):          D2 = 30
//                   4. if D1 == 31:                                         D1 = 30
//                 ASSUMPTION: "30/360 US" means this version including the
//                 February rules (steps 1-2). Without them (ISDA "30/360 Bond
//                 Basis") results differ only when a date is the last day of
//                 February. Flagged here because it changes accrual results.
//                 KNOWN DEVIATION: Wikipedia's summary of the convention makes
//                 steps 1-2 conditional on "the investment is EOM" (pays on month
//                 ends). This function sees only two dates, so steps 1-2 are applied
//                 UNCONDITIONALLY (the behaviour of spreadsheet-style "30/360 US").
//                 For a bond whose coupons fall on the 28th (not EOM) and whose
//                 period starts on 28 Feb of a non-leap year, the day count differs
//                 from the EOM-conditional reading (by 2 days in the simple case
//                 start = 28 Feb non-leap, end = a later 28th; worked by hand, not
//                 checked against another implementation).
//   Sources checked: the section letters and rules above match Wikipedia's "Day count
//   convention" article, which cites ISDA 2006 s.4.16 (b) ACT/ACT ISDA, (d) ACT/365F,
//   (e) ACT/360, (f) 30/360, (g) 30E/360, and Mayle 1993 for the US February rules.
//   The primary ISDA and SIFMA documents were NOT consulted.
//
//   30E/360       (Eurobond basis, ISDA 2006 4.16(g))
//                 days = 360*(Y2-Y1) + 30*(M2-M1) + (D2'-D1'), year fraction = days/360, where
//                   D1 = 30 if D1 == 31;  D2 = 30 if D2 == 31.
//                 No February rule: 28 Feb and 29 Feb stay as they are.
//
//   All arithmetic on integers is exact; the only floating-point operations are
//   the final division(s) in year_fraction. No rounding is applied.
#pragma once

#include <cstdint>

#include "yubi/domain/date.hpp"
#include "yubi/domain/result.hpp"

namespace yubi {

enum class DayCount {
  Act365F,
  Act360,
  ActActIsda,
  Thirty360US,
  Thirty360E,
};

// Integer day counts. Precondition (not checked): start <= end.
std::int64_t actual_days(const Date& start, const Date& end);
std::int64_t days_30_360_us(const Date& start, const Date& end);
std::int64_t days_30e_360(const Date& start, const Date& end);

// See CONTRACT. Error: InvalidInput if end < start.
Result<double> year_fraction(DayCount convention, const Date& start, const Date& end);

}  // namespace yubi
