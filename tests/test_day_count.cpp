// Day-count unit tests with hand-derived expected values.
// Year-fraction tolerance: kTol = 1e-14 absolute. Values here are below 3 and are
// computed as at most three double operations, so error is a few ulp (~1e-16).
#include <gtest/gtest.h>

#include "yubi/conventions/day_count.hpp"

using yubi::DayCount;
using yubi::Date;

namespace {
constexpr double kTol = 1e-14;

Date D(int y, int m, int d) { return Date::create(y, m, d).value(); }

double YF(DayCount c, Date a, Date b) {
  auto r = yubi::year_fraction(c, a, b);
  EXPECT_TRUE(r.ok());
  return r.ok() ? r.value() : -1.0;
}
}  // namespace

// ---------------------------------------------------------------- ACT/365F, ACT/360
TEST(Act365F, LeapYearDoesNotChangeDivisor) {
  EXPECT_NEAR(YF(DayCount::Act365F, D(2024, 1, 1), D(2025, 1, 1)), 366.0 / 365.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act365F, D(2023, 1, 1), D(2024, 1, 1)), 1.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act365F, D(2024, 2, 28), D(2024, 3, 1)), 2.0 / 365.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act365F, D(2023, 2, 28), D(2023, 3, 1)), 1.0 / 365.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act365F, D(2024, 2, 29), D(2024, 2, 29)), 0.0, kTol);
}

TEST(Act360, KnownCounts) {
  EXPECT_NEAR(YF(DayCount::Act360, D(2024, 2, 29), D(2024, 3, 31)), 31.0 / 360.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act360, D(2024, 1, 1), D(2025, 1, 1)), 366.0 / 360.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act360, D(2023, 1, 31), D(2023, 2, 28)), 28.0 / 360.0, kTol);
  EXPECT_NEAR(YF(DayCount::Act360, D(2024, 1, 31), D(2024, 2, 29)), 29.0 / 360.0, kTol);
}

// ---------------------------------------------------------------- ACT/ACT ISDA
TEST(ActActIsda, HandDerivedTwoYearSpanExample) {
  // Hand-derived from the ISDA 2006 s.4.16(b) definition (days in a non-leap year / 365 + days in a
  // leap year / 366): 2003-11-01 to 2004-05-01 = 61/365 (Nov 1..Dec 31 2003) + 121/366 (Jan 1..Apr 30
  // 2004) = 0.497724... NOT matched to a published worked example (none was located).
  const double v = YF(DayCount::ActActIsda, D(2003, 11, 1), D(2004, 5, 1));
  EXPECT_NEAR(v, 61.0 / 365.0 + 121.0 / 366.0, kTol);
  EXPECT_NEAR(v, 0.497724, 5e-7);
}

TEST(ActActIsda, SameYearUsesThatYearsLength) {
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2024, 1, 31), D(2024, 2, 29)), 29.0 / 366.0, kTol);
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2023, 1, 31), D(2023, 2, 28)), 28.0 / 365.0, kTol);
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(1900, 2, 28), D(1900, 3, 1)), 1.0 / 365.0, kTol);
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2000, 2, 28), D(2000, 3, 1)), 2.0 / 366.0, kTol);
}

TEST(ActActIsda, WholeYearsAreExactlyOne) {
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2023, 1, 1), D(2024, 1, 1)), 1.0, kTol);
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2024, 1, 1), D(2025, 1, 1)), 1.0, kTol);
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2021, 1, 1), D(2024, 1, 1)), 3.0, kTol);
}

TEST(ActActIsda, SpansLeapDayAndMultipleYears) {
  // 2023-07-01 -> 2024-07-01: 184/365 (Jul..Dec 2023) + 182/366 (Jan..Jun 2024, 31+29+31+30+31+30).
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2023, 7, 1), D(2024, 7, 1)), 184.0 / 365.0 + 182.0 / 366.0, kTol);
  // 2020-03-15 -> 2023-03-15: 292/366 (2020, day-of-year 75 -> 366-74) + 2 whole years
  // (2021, 2022) + 73/365 (Jan 1..Mar 14 2023 = 31+28+14).
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2020, 3, 15), D(2023, 3, 15)),
              292.0 / 366.0 + 2.0 + 73.0 / 365.0, kTol);
  // Leap day to leap day, four years: 2020-02-29 -> 2024-02-29.
  // 2020-02-29 is day-of-year 60, so days to 2021-01-01 = 366 - 59 = 307 (in a 366-day year).
  // Whole years 2021, 2022, 2023 = 3; then 2024-01-01 -> 2024-02-29 = 31 + 28 = 59 (of 366).
  EXPECT_NEAR(YF(DayCount::ActActIsda, D(2020, 2, 29), D(2024, 2, 29)),
              307.0 / 366.0 + 3.0 + 59.0 / 366.0, kTol);
}

// ---------------------------------------------------------------- 30/360 US
TEST(Thirty360US, DaysAroundMonthEndAndFebruary) {
  using yubi::days_30_360_us;
  // 31st start becomes 30: 30*1 + (29 - 30) = 29 (end is Feb-end, start is not Feb).
  EXPECT_EQ(days_30_360_us(D(2024, 1, 31), D(2024, 2, 29)), 29);
  // Start last day of Feb -> D1=30; end 31 with D1>=30 -> D2=30. 30*1 + 0.
  EXPECT_EQ(days_30_360_us(D(2023, 2, 28), D(2023, 3, 31)), 30);
  EXPECT_EQ(days_30_360_us(D(2024, 2, 29), D(2024, 3, 31)), 30);
  // Both last day of Feb: D1=D2=30 -> 360 for one year.
  EXPECT_EQ(days_30_360_us(D(2023, 2, 28), D(2024, 2, 29)), 360);
  // 28 Feb 2024 is not Feb-end (29th exists): D1=28, D2=31 stays: 30 + 3.
  EXPECT_EQ(days_30_360_us(D(2024, 2, 28), D(2024, 3, 31)), 33);
  // D2=31 and D1=30 -> D2=30: 2*30 + 0.
  EXPECT_EQ(days_30_360_us(D(2024, 1, 30), D(2024, 3, 31)), 60);
  // D2=31 and D1=29 -> D2 stays 31: 60 + 2.
  EXPECT_EQ(days_30_360_us(D(2024, 1, 29), D(2024, 3, 31)), 62);
  // D1=31 -> 30; D2=31 -> 30: 60.
  EXPECT_EQ(days_30_360_us(D(2024, 1, 31), D(2024, 3, 31)), 60);
  // Full year and half year.
  EXPECT_EQ(days_30_360_us(D(2024, 1, 1), D(2025, 1, 1)), 360);
  EXPECT_EQ(days_30_360_us(D(2024, 6, 15), D(2024, 12, 15)), 180);
  // 1900 is not a leap year, so 28 Feb 1900 is Feb-end.
  EXPECT_EQ(days_30_360_us(D(1900, 2, 28), D(1900, 3, 31)), 30);
}

TEST(Thirty360US, YearFractionIsDaysOver360) {
  EXPECT_NEAR(YF(DayCount::Thirty360US, D(2024, 1, 31), D(2024, 2, 29)), 29.0 / 360.0, kTol);
  EXPECT_NEAR(YF(DayCount::Thirty360US, D(2023, 2, 28), D(2024, 2, 29)), 1.0, kTol);
  EXPECT_NEAR(YF(DayCount::Thirty360US, D(2024, 1, 29), D(2024, 3, 31)), 62.0 / 360.0, kTol);
}

// ---------------------------------------------------------------- 30E/360
TEST(Thirty360E, DaysAroundMonthEndAndFebruary) {
  using yubi::days_30e_360;
  EXPECT_EQ(days_30e_360(D(2024, 1, 31), D(2024, 3, 31)), 60);
  // No February rule and a 31st end is always 30: differs from US (62).
  EXPECT_EQ(days_30e_360(D(2024, 1, 29), D(2024, 3, 31)), 61);
  // 28 Feb start is not adjusted: 30 + (30 - 28) = 32. US gives 30.
  EXPECT_EQ(days_30e_360(D(2023, 2, 28), D(2023, 3, 31)), 32);
  EXPECT_EQ(days_30e_360(D(2024, 2, 29), D(2024, 3, 31)), 31);
  // 31 Jan -> 29 Feb: D1=30: 30 + (29 - 30) = 29.
  EXPECT_EQ(days_30e_360(D(2024, 1, 31), D(2024, 2, 29)), 29);
  // Feb-end to Feb-end, one year: 28 -> 29 adds one day: 360 + 1.
  EXPECT_EQ(days_30e_360(D(2023, 2, 28), D(2024, 2, 29)), 361);
  EXPECT_EQ(days_30e_360(D(2024, 1, 1), D(2025, 1, 1)), 360);
  EXPECT_EQ(days_30e_360(D(2024, 6, 15), D(2024, 12, 15)), 180);
}

TEST(Thirty360E, YearFractionIsDaysOver360) {
  EXPECT_NEAR(YF(DayCount::Thirty360E, D(2024, 1, 29), D(2024, 3, 31)), 61.0 / 360.0, kTol);
  EXPECT_NEAR(YF(DayCount::Thirty360E, D(2023, 2, 28), D(2024, 2, 29)), 361.0 / 360.0, kTol);
}

// ---------------------------------------------------------------- error handling
TEST(DayCount, EndBeforeStartIsAnError) {
  for (DayCount c : {DayCount::Act365F, DayCount::Act360, DayCount::ActActIsda,
                     DayCount::Thirty360US, DayCount::Thirty360E}) {
    auto r = yubi::year_fraction(c, D(2024, 3, 1), D(2024, 2, 29));
    ASSERT_FALSE(r.ok());
    EXPECT_EQ(r.error().code, yubi::ErrorCode::InvalidInput);
  }
}

TEST(DayCount, SameDateGivesZeroForAllConventions) {
  for (DayCount c : {DayCount::Act365F, DayCount::Act360, DayCount::ActActIsda,
                     DayCount::Thirty360US, DayCount::Thirty360E}) {
    EXPECT_NEAR(YF(c, D(2024, 2, 29), D(2024, 2, 29)), 0.0, kTol);
    EXPECT_NEAR(YF(c, D(2023, 12, 31), D(2023, 12, 31)), 0.0, kTol);
  }
}

TEST(DayCount, ExtremeRangeEndpoints) {
  // 0001-01-01 -> 9999-12-31 must not overflow or return an error for ACT/ACT.
  auto r = yubi::year_fraction(DayCount::ActActIsda, D(1, 1, 1), D(9999, 12, 31));
  ASSERT_TRUE(r.ok());
  EXPECT_GT(r.value(), 9998.0);
  EXPECT_LT(r.value(), 10000.0);
}
