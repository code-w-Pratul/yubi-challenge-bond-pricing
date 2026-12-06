// Cash-flow tests with hand-derived amounts.
// Amount tolerance: 1e-12 absolute (values are O(100), computed with one multiply and one divide).
#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <numeric>

#include "test_util.hpp"
#include "yubi/cashflows/cashflows.hpp"

using yubi::BondKind;
using yubi::ErrorCode;

namespace {
constexpr double kTol = 1e-12;

std::vector<yubi::CashFlow> Flows(const yubi::Bond& bond, const yubi::Date& settle) {
  auto s = yubi::generate_schedule(bond.issue(), bond.maturity(), bond.frequency());
  EXPECT_TRUE(s.ok());
  auto f = yubi::generate_cash_flows(bond, s.value(), settle);
  EXPECT_TRUE(f.ok()) << (f.ok() ? "" : f.error().message);
  return f.value();
}
}  // namespace

TEST(CashFlows, FullLifeSemiannualCoupon) {
  const auto bond = MakeBond(ValidRaw());  // 5% semiannual, face 100, 2020-01-15 .. 2025-01-15
  const auto f = Flows(bond, D(2020, 1, 15));
  ASSERT_EQ(f.size(), 10u);  // 10 coupon dates; issue date itself carries no flow
  EXPECT_EQ(f.front().date, D(2020, 7, 15));
  EXPECT_EQ(f.back().date, D(2025, 1, 15));
  for (const auto& cf : f) EXPECT_NEAR(cf.coupon, 2.5, kTol);  // 100 * 0.05 / 2
}

TEST(CashFlows, PrincipalPaidOnceAtMaturityOnly) {
  const auto bond = MakeBond(ValidRaw());
  const auto f = Flows(bond, D(2020, 1, 15));
  double principal_sum = 0.0;
  int principal_count = 0;
  for (std::size_t i = 0; i < f.size(); ++i) {
    principal_sum += f[i].principal;
    if (std::fabs(f[i].principal) > 1e-12) ++principal_count;
  }
  EXPECT_EQ(principal_count, 1);
  EXPECT_NEAR(principal_sum, 100.0, kTol);
  EXPECT_NEAR(f.back().principal, 100.0, kTol);
  EXPECT_NEAR(f.back().total(), 102.5, kTol);
  for (std::size_t i = 0; i + 1 < f.size(); ++i) EXPECT_NEAR(f[i].principal, 0.0, kTol);
}

TEST(CashFlows, SettlementOnCouponDateExcludesThatFlow) {
  const auto bond = MakeBond(ValidRaw());
  const auto f = Flows(bond, D(2023, 1, 15));
  ASSERT_EQ(f.size(), 4u);
  EXPECT_EQ(f[0].date, D(2023, 7, 15));
  EXPECT_EQ(f[1].date, D(2024, 1, 15));
  EXPECT_EQ(f[2].date, D(2024, 7, 15));
  EXPECT_EQ(f[3].date, D(2025, 1, 15));
}

TEST(CashFlows, SettlementDayBeforeCouponIncludesIt) {
  const auto bond = MakeBond(ValidRaw());
  const auto f = Flows(bond, D(2023, 1, 14));
  ASSERT_EQ(f.size(), 5u);
  EXPECT_EQ(f[0].date, D(2023, 1, 15));
}

TEST(CashFlows, MidPeriodSettlement) {
  const auto bond = MakeBond(ValidRaw());
  const auto f = Flows(bond, D(2023, 3, 1));
  ASSERT_EQ(f.size(), 4u);
  EXPECT_EQ(f[0].date, D(2023, 7, 15));
}

TEST(CashFlows, LastPeriodHasOneFlowWithCouponAndPrincipal) {
  const auto bond = MakeBond(ValidRaw());
  const auto f = Flows(bond, D(2024, 7, 15));
  ASSERT_EQ(f.size(), 1u);
  EXPECT_EQ(f[0].date, D(2025, 1, 15));
  EXPECT_NEAR(f[0].coupon, 2.5, kTol);
  EXPECT_NEAR(f[0].principal, 100.0, kTol);
}

TEST(CashFlows, CouponAmountForEachFrequency) {
  // face 1000, 6%: per-period coupon = 1000 * 0.06 / m.
  struct Case { int freq; double coupon; int n; yubi::CivilDate maturity; } cases[] = {
      {1, 60.0, 2, {2022, 6, 15}}, {2, 30.0, 4, {2022, 6, 15}},
      {4, 15.0, 8, {2022, 6, 15}}, {12, 5.0, 24, {2022, 6, 15}}};
  for (const auto& c : cases) {
    auto raw = ValidRaw();
    raw.face_value = 1000.0;
    raw.coupon_rate = 0.06;
    raw.frequency = c.freq;
    raw.issue = {2020, 6, 15};
    raw.maturity = c.maturity;
    const auto bond = MakeBond(raw);
    const auto f = Flows(bond, D(2020, 6, 15));
    ASSERT_EQ(f.size(), static_cast<std::size_t>(c.n)) << c.freq;
    for (const auto& cf : f) EXPECT_NEAR(cf.coupon, c.coupon, kTol) << c.freq;
    // Total coupons per year equals face * rate regardless of frequency.
    const double coupons = std::accumulate(f.begin(), f.end(), 0.0, [](double a, const auto& x) { return a + x.coupon; });
    EXPECT_NEAR(coupons, 1000.0 * 0.06 * 2.0, 1e-9);
  }
}

TEST(CashFlows, ZeroCouponHasSingleFlowAtMaturity) {
  auto raw = ValidRaw();
  raw.kind = BondKind::ZeroCoupon;
  raw.coupon_rate = 0.0;
  const auto bond = MakeBond(raw);
  for (auto settle : {D(2020, 1, 15), D(2022, 3, 3), D(2024, 7, 15), D(2025, 1, 14)}) {
    const auto f = Flows(bond, settle);
    ASSERT_EQ(f.size(), 1u);
    EXPECT_EQ(f[0].date, D(2025, 1, 15));
    EXPECT_NEAR(f[0].coupon, 0.0, kTol);
    EXPECT_NEAR(f[0].principal, 100.0, kTol);
  }
}

TEST(CashFlows, FixedBondWithZeroRateEmitsZeroCoupons) {
  auto raw = ValidRaw();
  raw.coupon_rate = 0.0;
  const auto f = Flows(MakeBond(raw), D(2020, 1, 15));
  ASSERT_EQ(f.size(), 10u);
  for (const auto& cf : f) EXPECT_NEAR(cf.coupon, 0.0, kTol);
}

TEST(CashFlows, EndOfMonthDatesAreUsed) {
  auto raw = ValidRaw();
  raw.frequency = 2;
  raw.issue = {2022, 2, 28};
  raw.maturity = {2024, 2, 29};
  const auto f = Flows(MakeBond(raw), D(2022, 2, 28));
  ASSERT_EQ(f.size(), 4u);
  EXPECT_EQ(f[0].date, D(2022, 8, 31));
  EXPECT_EQ(f[1].date, D(2023, 2, 28));
  EXPECT_EQ(f[2].date, D(2023, 8, 31));
  EXPECT_EQ(f[3].date, D(2024, 2, 29));
}

TEST(CashFlows, DatesStrictlyAfterSettlementAndAscending) {
  const auto bond = MakeBond(ValidRaw());
  const auto settle = D(2022, 6, 30);
  const auto f = Flows(bond, settle);
  for (std::size_t i = 0; i < f.size(); ++i) {
    EXPECT_GT(f[i].date, settle);
    if (i > 0) {
      EXPECT_GT(f[i].date, f[i - 1].date);
    }
  }
}

TEST(CashFlows, RejectsInvalidSettlement) {
  const auto bond = MakeBond(ValidRaw());
  auto s = yubi::generate_schedule(bond.issue(), bond.maturity(), bond.frequency());
  ASSERT_TRUE(s.ok());
  EXPECT_EQ(yubi::generate_cash_flows(bond, s.value(), D(2020, 1, 14)).error().code,
            ErrorCode::SettlementBeforeIssue);
  EXPECT_EQ(yubi::generate_cash_flows(bond, s.value(), D(2025, 1, 15)).error().code, ErrorCode::MaturedBond);
  EXPECT_EQ(yubi::generate_cash_flows(bond, s.value(), D(2026, 1, 1)).error().code, ErrorCode::MaturedBond);
}

TEST(CashFlows, RejectsScheduleThatDoesNotMatchBond) {
  const auto bond = MakeBond(ValidRaw());
  auto other = yubi::generate_schedule(D(2020, 1, 15), D(2025, 1, 15), 4);  // wrong frequency
  ASSERT_TRUE(other.ok());
  EXPECT_EQ(yubi::generate_cash_flows(bond, other.value(), D(2021, 1, 1)).error().code, ErrorCode::InvalidInput);
  auto shifted = yubi::generate_schedule(D(2020, 1, 15), D(2024, 1, 15), 2);  // wrong maturity
  ASSERT_TRUE(shifted.ok());
  EXPECT_EQ(yubi::generate_cash_flows(bond, shifted.value(), D(2021, 1, 1)).error().code, ErrorCode::InvalidInput);
  yubi::Schedule empty;
  EXPECT_EQ(yubi::generate_cash_flows(bond, empty, D(2021, 1, 1)).error().code, ErrorCode::InvalidInput);
}

TEST(CashFlows, DeterministicAcrossRepeatedCalls) {
  const auto bond = MakeBond(ValidRaw());
  const auto a = Flows(bond, D(2022, 3, 3));
  const auto b = Flows(bond, D(2022, 3, 3));
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].date, b[i].date);
    // Determinism means bit-identical output, so compare the raw bytes (not FP ==).
    EXPECT_EQ(std::memcmp(&a[i].coupon, &b[i].coupon, sizeof(double)), 0);
    EXPECT_EQ(std::memcmp(&a[i].principal, &b[i].principal, sizeof(double)), 0);
  }
}
