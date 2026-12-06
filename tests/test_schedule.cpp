// Schedule tests with hand-derived expected dates.
#include <gtest/gtest.h>

#include <algorithm>

#include "test_util.hpp"
#include "yubi/schedule/schedule.hpp"

using yubi::Date;
using yubi::ErrorCode;

namespace {
void ExpectSchedule(const Date& issue, const Date& maturity, int freq, const std::vector<Date>& want) {
  auto r = yubi::generate_schedule(issue, maturity, freq);
  ASSERT_TRUE(r.ok()) << yubi::to_string(issue) << " -> " << yubi::to_string(maturity) << ": "
                      << r.error().message;
  EXPECT_EQ(r.value().dates, want);
  EXPECT_EQ(r.value().frequency, freq);
  // Structural invariants for every schedule.
  const auto& d = r.value().dates;
  EXPECT_EQ(d.front(), issue);
  EXPECT_EQ(d.back(), maturity);
  EXPECT_TRUE(std::is_sorted(d.begin(), d.end()));
  EXPECT_EQ(std::adjacent_find(d.begin(), d.end()), d.end()) << "duplicate date";
  EXPECT_EQ(std::count(d.begin(), d.end(), maturity), 1) << "maturity must appear exactly once";
}

void ExpectError(const Date& issue, const Date& maturity, int freq, ErrorCode code) {
  auto r = yubi::generate_schedule(issue, maturity, freq);
  ASSERT_FALSE(r.ok()) << yubi::to_string(issue) << " -> " << yubi::to_string(maturity);
  EXPECT_EQ(r.error().code, code) << r.error().message;
  EXPECT_FALSE(r.error().message.empty());
}
}  // namespace

TEST(Schedule, Annual) {
  ExpectSchedule(D(2020, 6, 15), D(2025, 6, 15), 1,
                 {D(2020, 6, 15), D(2021, 6, 15), D(2022, 6, 15), D(2023, 6, 15), D(2024, 6, 15), D(2025, 6, 15)});
}

TEST(Schedule, Semiannual) {
  ExpectSchedule(D(2020, 1, 15), D(2022, 1, 15), 2,
                 {D(2020, 1, 15), D(2020, 7, 15), D(2021, 1, 15), D(2021, 7, 15), D(2022, 1, 15)});
}

TEST(Schedule, QuarterlyEndOfMonth) {
  // 31 Mar is a month end, so all dates are month ends (30 Jun, 30 Sep, 31 Dec).
  ExpectSchedule(D(2023, 3, 31), D(2024, 3, 31), 4,
                 {D(2023, 3, 31), D(2023, 6, 30), D(2023, 9, 30), D(2023, 12, 31), D(2024, 3, 31)});
}

TEST(Schedule, MonthlyEndOfMonth) {
  // 30 Jun is a month end: 31 Jan, 29 Feb (leap), 31 Mar, 30 Apr, 31 May, 30 Jun.
  ExpectSchedule(D(2024, 1, 31), D(2024, 6, 30), 12,
                 {D(2024, 1, 31), D(2024, 2, 29), D(2024, 3, 31), D(2024, 4, 30), D(2024, 5, 31), D(2024, 6, 30)});
}

TEST(Schedule, MonthlyNonEndOfMonthClampsWithoutDrift) {
  // Maturity on the 30th is NOT a month end (March has 31 days). Feb clamps to 29 (leap)
  // and the grid returns to the 30th.
  ExpectSchedule(D(2023, 12, 30), D(2024, 3, 30), 12,
                 {D(2023, 12, 30), D(2024, 1, 30), D(2024, 2, 29), D(2024, 3, 30)});
}

TEST(Schedule, NonLeapFebruaryClamp) {
  ExpectSchedule(D(2022, 11, 30), D(2023, 5, 30), 12,
                 {D(2022, 11, 30), D(2022, 12, 30), D(2023, 1, 30), D(2023, 2, 28), D(2023, 3, 30),
                  D(2023, 4, 30), D(2023, 5, 30)});
}

TEST(Schedule, LeapDayMaturitySemiannualIsEndOfMonth) {
  // 29 Feb 2024 is the last day of February: EOM rule applies to every date.
  ExpectSchedule(D(2022, 2, 28), D(2024, 2, 29), 2,
                 {D(2022, 2, 28), D(2022, 8, 31), D(2023, 2, 28), D(2023, 8, 31), D(2024, 2, 29)});
}

TEST(Schedule, LeapDayMaturityAnnual) {
  ExpectSchedule(D(2022, 2, 28), D(2024, 2, 29), 1, {D(2022, 2, 28), D(2023, 2, 28), D(2024, 2, 29)});
}

TEST(Schedule, Feb28InLeapYearIsNotEndOfMonth) {
  // 28 Feb 2024 is not the last day of Feb 2024, so the day-of-month 28 is kept everywhere.
  ExpectSchedule(D(2023, 2, 28), D(2024, 2, 28), 2, {D(2023, 2, 28), D(2023, 8, 28), D(2024, 2, 28)});
}

TEST(Schedule, Day30MaturityClampsInFebruaryOnly) {
  // 30 Aug 2025 is not a month end. Semiannual: Feb 2025 clamps to 28, Feb 2024 to 29, no drift.
  ExpectSchedule(D(2024, 2, 29), D(2025, 8, 30), 2,
                 {D(2024, 2, 29), D(2024, 8, 30), D(2025, 2, 28), D(2025, 8, 30)});
}

TEST(Schedule, ThirtyFirstMaturityUsesMonthEnds) {
  ExpectSchedule(D(2023, 8, 31), D(2024, 8, 31), 2, {D(2023, 8, 31), D(2024, 2, 29), D(2024, 8, 31)});
  ExpectSchedule(D(2023, 4, 30), D(2024, 4, 30), 2, {D(2023, 4, 30), D(2023, 10, 31), D(2024, 4, 30)});
}

TEST(Schedule, SinglePeriod) {
  ExpectSchedule(D(2024, 1, 15), D(2024, 7, 15), 2, {D(2024, 1, 15), D(2024, 7, 15)});
  ExpectSchedule(D(2024, 1, 15), D(2024, 2, 15), 12, {D(2024, 1, 15), D(2024, 2, 15)});
}

TEST(Schedule, LongMaturityCounts) {
  auto r = yubi::generate_schedule(D(2000, 1, 15), D(2100, 1, 15), 12);
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.value().dates.size(), 1201u);  // 100 years * 12 + 1
  auto q = yubi::generate_schedule(D(2000, 1, 15), D(2050, 1, 15), 4);
  ASSERT_TRUE(q.ok());
  EXPECT_EQ(q.value().dates.size(), 201u);
}

// ---------------------------------------------------------------- stubs rejected
TEST(Schedule, RejectsShortFirstStub) {
  ExpectError(D(2020, 1, 20), D(2022, 1, 15), 2, ErrorCode::UnsupportedStub);
  ExpectError(D(2024, 1, 10), D(2024, 6, 15), 12, ErrorCode::UnsupportedStub);
}

TEST(Schedule, RejectsLongFirstStub) {
  // Annual grid back from 15 Mar 2021 hits 15 Mar 2020, then 15 Mar 2019 < issue.
  ExpectError(D(2020, 1, 1), D(2021, 3, 15), 1, ErrorCode::UnsupportedStub);
}

TEST(Schedule, RejectsOffGridByOneDay) {
  ExpectError(D(2020, 1, 16), D(2022, 1, 15), 2, ErrorCode::UnsupportedStub);
  ExpectError(D(2020, 1, 14), D(2022, 1, 15), 2, ErrorCode::UnsupportedStub);
}

TEST(Schedule, EndOfMonthRuleMakesThirtiethIssueAStub) {
  // Maturity 30 Jun is a month end, so the grid has 31 Dec, not 30 Dec (documented limitation).
  ExpectError(D(2023, 12, 30), D(2024, 6, 30), 2, ErrorCode::UnsupportedStub);
}

TEST(Schedule, IssueNearYearOneIsAStubNotACrash) {
  ExpectError(D(1, 1, 1), D(1, 7, 2), 2, ErrorCode::UnsupportedStub);
}

TEST(Schedule, RejectsBadArguments) {
  ExpectError(D(2020, 1, 15), D(2022, 1, 15), 3, ErrorCode::InvalidFrequency);
  ExpectError(D(2020, 1, 15), D(2022, 1, 15), 0, ErrorCode::InvalidFrequency);
  ExpectError(D(2022, 1, 15), D(2022, 1, 15), 2, ErrorCode::InvalidDateOrder);
  ExpectError(D(2023, 1, 15), D(2022, 1, 15), 2, ErrorCode::InvalidDateOrder);
}

TEST(Schedule, DeterministicAcrossRepeatedCalls) {
  const auto a = yubi::generate_schedule(D(2020, 1, 15), D(2030, 1, 15), 4);
  const auto b = yubi::generate_schedule(D(2020, 1, 15), D(2030, 1, 15), 4);
  ASSERT_TRUE(a.ok() && b.ok());
  EXPECT_EQ(a.value().dates, b.value().dates);
}

// ---------------------------------------------------------------- locate_period
TEST(LocatePeriod, MidPeriodSettlement) {
  auto s = yubi::generate_schedule(D(2020, 1, 15), D(2022, 1, 15), 2);
  ASSERT_TRUE(s.ok());
  auto p = yubi::locate_period(s.value(), D(2020, 10, 1));
  ASSERT_TRUE(p.ok());
  EXPECT_EQ(p.value().previous, D(2020, 7, 15));
  EXPECT_EQ(p.value().next, D(2021, 1, 15));
  EXPECT_EQ(p.value().next_index, 2u);
}

TEST(LocatePeriod, SettlementOnCouponDateExcludesThatCoupon) {
  auto s = yubi::generate_schedule(D(2020, 1, 15), D(2022, 1, 15), 2);
  ASSERT_TRUE(s.ok());
  auto p = yubi::locate_period(s.value(), D(2020, 7, 15));
  ASSERT_TRUE(p.ok());
  EXPECT_EQ(p.value().previous, D(2020, 7, 15));  // settlement date is the PREVIOUS coupon
  EXPECT_EQ(p.value().next, D(2021, 1, 15));
}

TEST(LocatePeriod, DayBeforeCouponAndOnIssue) {
  auto s = yubi::generate_schedule(D(2020, 1, 15), D(2022, 1, 15), 2);
  ASSERT_TRUE(s.ok());
  auto before = yubi::locate_period(s.value(), D(2020, 7, 14));
  ASSERT_TRUE(before.ok());
  EXPECT_EQ(before.value().next, D(2020, 7, 15));
  auto on_issue = yubi::locate_period(s.value(), D(2020, 1, 15));
  ASSERT_TRUE(on_issue.ok());
  EXPECT_EQ(on_issue.value().previous, D(2020, 1, 15));
  EXPECT_EQ(on_issue.value().next_index, 1u);
  auto last = yubi::locate_period(s.value(), D(2021, 7, 15));
  ASSERT_TRUE(last.ok());
  EXPECT_EQ(last.value().next, D(2022, 1, 15));
}

TEST(LocatePeriod, RejectsOutsideLifetime) {
  auto s = yubi::generate_schedule(D(2020, 1, 15), D(2022, 1, 15), 2);
  ASSERT_TRUE(s.ok());
  EXPECT_EQ(yubi::locate_period(s.value(), D(2020, 1, 14)).error().code, ErrorCode::SettlementBeforeIssue);
  EXPECT_EQ(yubi::locate_period(s.value(), D(2022, 1, 15)).error().code, ErrorCode::MaturedBond);
  EXPECT_EQ(yubi::locate_period(s.value(), D(2023, 1, 1)).error().code, ErrorCode::MaturedBond);
  yubi::Schedule empty;
  EXPECT_EQ(yubi::locate_period(empty, D(2020, 1, 1)).error().code, ErrorCode::InvalidInput);
}
