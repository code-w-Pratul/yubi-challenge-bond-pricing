// Date unit tests. Expected values are hand-derived constants; none are produced by the code
// under test. The day numbers (0001-01-01 = -719162, 9999-12-31 = 2932896, 2000-01-01 = 10957,
// 2024-01-01 = 19723, ...) were cross-checked with Python's date.toordinal() - 719163.
#include <gtest/gtest.h>

#include "yubi/domain/date.hpp"

using yubi::Date;
using yubi::ErrorCode;

namespace {
Date D(int y, int m, int d) {
  auto r = Date::create(y, m, d);
  EXPECT_TRUE(r.ok()) << y << "-" << m << "-" << d;
  return r.value();
}
void ExpectDate(const yubi::Result<Date>& r, int y, int m, int d) {
  ASSERT_TRUE(r.ok()) << r.error().message;
  EXPECT_EQ(r.value().year(), y);
  EXPECT_EQ(r.value().month(), m);
  EXPECT_EQ(r.value().day(), d);
}
}  // namespace

TEST(LeapYear, GregorianRules) {
  EXPECT_TRUE(yubi::is_leap_year(2024));
  EXPECT_TRUE(yubi::is_leap_year(2000));   // divisible by 400
  EXPECT_FALSE(yubi::is_leap_year(1900));  // century, not by 400
  EXPECT_FALSE(yubi::is_leap_year(2100));
  EXPECT_FALSE(yubi::is_leap_year(2023));
  EXPECT_TRUE(yubi::is_leap_year(4));
}

TEST(DaysInMonth, AllMonthsAndFebruary) {
  const int common[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  for (int m = 1; m <= 12; ++m) EXPECT_EQ(yubi::days_in_month(2023, m), common[m - 1]) << m;
  EXPECT_EQ(yubi::days_in_month(2024, 2), 29);
  EXPECT_EQ(yubi::days_in_month(1900, 2), 28);
  EXPECT_EQ(yubi::days_in_month(2000, 2), 29);
}

TEST(DateCreate, AcceptsValidBoundaries) {
  EXPECT_TRUE(Date::create(2024, 2, 29).ok());
  EXPECT_TRUE(Date::create(2000, 2, 29).ok());
  EXPECT_TRUE(Date::create(2023, 12, 31).ok());
  EXPECT_TRUE(Date::create(1, 1, 1).ok());
  EXPECT_TRUE(Date::create(9999, 12, 31).ok());
}

TEST(DateCreate, RejectsInvalidDates) {
  struct Case { int y, m, d; };
  const Case bad[] = {
      {2023, 2, 29}, {1900, 2, 29}, {2100, 2, 29},  // non-leap Feb 29
      {2024, 2, 30}, {2024, 4, 31}, {2024, 6, 31}, {2024, 9, 31}, {2024, 11, 31},
      {2024, 1, 32}, {2024, 1, 0},  {2024, 1, -1},
      {2024, 0, 10}, {2024, 13, 10}, {2024, -1, 10},
      {0, 1, 1},     {-5, 1, 1},     {10000, 1, 1},
  };
  for (const auto& c : bad) {
    auto r = Date::create(c.y, c.m, c.d);
    ASSERT_FALSE(r.ok()) << c.y << "-" << c.m << "-" << c.d;
    EXPECT_EQ(r.error().code, ErrorCode::InvalidDate);
    EXPECT_FALSE(r.error().message.empty());
  }
}

// Day numbers relative to 1970-01-01. Anchors: 1970-01-01 = 0 by definition;
// 2000-01-01 = 10957 (30 years, 7 leap days: 30*365+7); 0001-01-01 = -719162
// and 9999-12-31 = 2932896 (proleptic Gregorian, from ordinal 1 and 3652059
// with ordinal(1970-01-01) = 719163).
TEST(DaysFromCivil, KnownAnchors) {
  EXPECT_EQ(D(1970, 1, 1).days_since_epoch(), 0);
  EXPECT_EQ(D(1970, 1, 2).days_since_epoch(), 1);
  EXPECT_EQ(D(1969, 12, 31).days_since_epoch(), -1);
  EXPECT_EQ(D(2000, 1, 1).days_since_epoch(), 10957);
  EXPECT_EQ(D(2000, 3, 1).days_since_epoch(), 10957 + 31 + 29);  // 2000 is leap
  EXPECT_EQ(D(2001, 1, 1).days_since_epoch(), 10957 + 366);
  EXPECT_EQ(D(2024, 1, 1).days_since_epoch(), 10957 + 24 * 365 + 6);  // leap days 2000,04,08,12,16,20
  EXPECT_EQ(D(2024, 3, 1).days_since_epoch(), D(2024, 1, 1).days_since_epoch() + 31 + 29);
  EXPECT_EQ(D(1, 1, 1).days_since_epoch(), -719162);
  EXPECT_EQ(D(9999, 12, 31).days_since_epoch(), 2932896);
}

TEST(DaysBetween, LeapAndNonLeapFebruary) {
  EXPECT_EQ(yubi::days_between(D(2024, 2, 28), D(2024, 3, 1)), 2);
  EXPECT_EQ(yubi::days_between(D(2023, 2, 28), D(2023, 3, 1)), 1);
  EXPECT_EQ(yubi::days_between(D(1900, 2, 28), D(1900, 3, 1)), 1);
  EXPECT_EQ(yubi::days_between(D(2000, 2, 28), D(2000, 3, 1)), 2);
  EXPECT_EQ(yubi::days_between(D(2024, 1, 1), D(2025, 1, 1)), 366);
  EXPECT_EQ(yubi::days_between(D(2023, 1, 1), D(2024, 1, 1)), 365);
  EXPECT_EQ(yubi::days_between(D(2024, 3, 1), D(2024, 2, 28)), -2);
  // 400-year Gregorian cycle = 146097 days.
  EXPECT_EQ(yubi::days_between(D(2000, 1, 1), D(2400, 1, 1)), 146097);
}

TEST(Date, RoundTripThroughDayNumber) {
  // Every day from 1899-12-31 to 2101-01-02 (covers 1900, 2000, 2100 centuries),
  // plus the range endpoints. Consecutive day numbers must differ by exactly 1.
  const std::int64_t first = D(1899, 12, 31).days_since_epoch();
  const std::int64_t last = D(2101, 1, 2).days_since_epoch();
  for (std::int64_t n = first; n <= last; ++n) {
    auto r = Date::from_days_since_epoch(n);
    ASSERT_TRUE(r.ok()) << n;
    ASSERT_EQ(r.value().days_since_epoch(), n);
  }
  for (std::int64_t n : {std::int64_t{-719162}, std::int64_t{2932896}}) {
    auto r = Date::from_days_since_epoch(n);
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r.value().days_since_epoch(), n);
  }
}

TEST(Date, FromDayNumberOutOfRange) {
  EXPECT_EQ(Date::from_days_since_epoch(-719163).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(Date::from_days_since_epoch(2932897).error().code, ErrorCode::OutOfRange);
}

TEST(Date, ComparisonIsChronological) {
  EXPECT_LT(D(2023, 12, 31), D(2024, 1, 1));
  EXPECT_LT(D(2024, 1, 31), D(2024, 2, 1));
  EXPECT_LT(D(2024, 2, 28), D(2024, 2, 29));
  EXPECT_EQ(D(2024, 2, 29), D(2024, 2, 29));
  EXPECT_GT(D(2025, 1, 1), D(2024, 12, 31));
}

TEST(Date, LastDayOfMonth) {
  EXPECT_TRUE(D(2024, 2, 29).is_last_day_of_month());
  EXPECT_FALSE(D(2024, 2, 28).is_last_day_of_month());
  EXPECT_TRUE(D(2023, 2, 28).is_last_day_of_month());
  EXPECT_TRUE(D(2024, 4, 30).is_last_day_of_month());
  EXPECT_FALSE(D(2024, 4, 29).is_last_day_of_month());
  EXPECT_TRUE(D(2024, 12, 31).is_last_day_of_month());
}

TEST(AddMonths, SimpleAndYearCrossing) {
  ExpectDate(D(2024, 1, 15).add_months(0), 2024, 1, 15);
  ExpectDate(D(2024, 1, 15).add_months(1), 2024, 2, 15);
  ExpectDate(D(2024, 11, 15).add_months(3), 2025, 2, 15);
  ExpectDate(D(2024, 1, 15).add_months(-1), 2023, 12, 15);
  ExpectDate(D(2024, 1, 15).add_months(-13), 2022, 12, 15);
  ExpectDate(D(2024, 6, 30).add_months(24), 2026, 6, 30);
  ExpectDate(D(2024, 12, 31).add_months(1), 2025, 1, 31);
}

TEST(AddMonths, ClampsToMonthEnd) {
  ExpectDate(D(2024, 1, 31).add_months(1), 2024, 2, 29);   // leap
  ExpectDate(D(2023, 1, 31).add_months(1), 2023, 2, 28);   // non-leap
  ExpectDate(D(1900, 1, 31).add_months(1), 1900, 2, 28);   // century non-leap
  ExpectDate(D(2024, 1, 30).add_months(1), 2024, 2, 29);
  ExpectDate(D(2024, 1, 29).add_months(1), 2024, 2, 29);   // exists: no clamp
  ExpectDate(D(2023, 1, 29).add_months(1), 2023, 2, 28);
  ExpectDate(D(2024, 3, 31).add_months(1), 2024, 4, 30);
  ExpectDate(D(2024, 5, 31).add_months(-1), 2024, 4, 30);
  ExpectDate(D(2024, 3, 31).add_months(-1), 2024, 2, 29);
  ExpectDate(D(2024, 3, 31).add_months(-13), 2023, 2, 28);
  ExpectDate(D(2024, 8, 31).add_months(6), 2025, 2, 28);
  ExpectDate(D(2024, 8, 31).add_months(18), 2026, 2, 28);
}

TEST(AddMonths, LeapDayAnniversaries) {
  ExpectDate(D(2024, 2, 29).add_months(12), 2025, 2, 28);
  ExpectDate(D(2024, 2, 29).add_months(48), 2028, 2, 29);
  ExpectDate(D(2024, 2, 29).add_months(-12), 2023, 2, 28);
  ExpectDate(D(2024, 2, 29).add_months(1), 2024, 3, 29);
}

TEST(AddMonths, ClampingIsNotReversible) {
  // Documented behaviour: schedule code must not chain add_months.
  auto fwd = D(2024, 1, 31).add_months(1);
  ASSERT_TRUE(fwd.ok());
  ExpectDate(fwd.value().add_months(1), 2024, 3, 29);  // not 31
}

TEST(AddMonths, OutOfRangeIsAnError) {
  EXPECT_EQ(D(9999, 12, 1).add_months(1).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(D(1, 1, 1).add_months(-1).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(D(2024, 1, 1).add_months(12 * 8000).error().code, ErrorCode::OutOfRange);
  EXPECT_TRUE(D(9999, 11, 30).add_months(1).ok());
  EXPECT_TRUE(D(1, 2, 1).add_months(-1).ok());
  // Large magnitudes must not overflow.
  EXPECT_EQ(D(2024, 1, 1).add_months(2147483647).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(D(2024, 1, 1).add_months(-2147483647 - 1).error().code, ErrorCode::OutOfRange);
}

TEST(Date, ToStringIsIso) {
  EXPECT_EQ(yubi::to_string(D(2024, 2, 9)), "2024-02-09");
  EXPECT_EQ(yubi::to_string(D(7, 12, 31)), "0007-12-31");
}
