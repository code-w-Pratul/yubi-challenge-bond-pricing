// Pricing tests. Expected values come from closed forms derived by hand
// (annuity formula, par-bond identity, zero-coupon closed form) or from the
// hand-worked examples in docs/pricing.md. Nothing is computed by re-running
// the pricing code.
//
// Tolerances (documented):
//   kClosedForm = 1e-10 absolute. Prices are O(100); std::pow and a sum of <= 25
//   terms give ~1e-13 error, so this has 3 orders of margin while a wrong
//   exponent or missing flow moves the price by >= 1e-3.
//   Worked-example tolerances equal the rounding shown in docs/pricing.md.
#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <limits>

#include "test_util.hpp"
#include "yubi/pricing/pricing.hpp"

using yubi::BondKind;
using yubi::DayCount;
using yubi::ErrorCode;
using yubi::RawBondTerms;

namespace {
constexpr double kClosedForm = 1e-10;

yubi::Schedule Sched(const yubi::Bond& b) {
  auto s = yubi::generate_schedule(b.issue(), b.maturity(), b.frequency());
  EXPECT_TRUE(s.ok()) << (s.ok() ? "" : s.error().message);
  return s.value();
}

yubi::PricingSetup PrepareAt(const yubi::Bond& b, const yubi::Date& settle) {
  auto r = yubi::prepare_pricing(b, Sched(b), settle);
  EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
  return r.value();
}

yubi::Price PriceAt(const yubi::Bond& b, const yubi::Date& settle, double y) {
  auto r = yubi::price_from_yield(PrepareAt(b, settle), y);
  EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
  return r.value();
}

// Annuity closed form: n coupons of size c at periodic rate i, face f repaid at n.
double AnnuityPrice(double f, double c, double i, int n) {
  const double v_n = std::pow(1.0 + i, -n);
  return c * (1.0 - v_n) / i + f * v_n;
}

RawBondTerms Fixed(double rate, int freq = 2) {
  RawBondTerms r = ValidRaw();  // face 100, 2020-01-15 .. 2025-01-15, 30/360 US
  r.coupon_rate = rate;
  r.frequency = freq;
  return r;
}

RawBondTerms Zero(int freq = 2) {
  RawBondTerms r = ValidRaw();
  r.kind = BondKind::ZeroCoupon;
  r.coupon_rate = 0.0;
  r.frequency = freq;
  return r;
}
}  // namespace

// ---------------------------------------------------------------- par
TEST(Pricing, ParBondOnCouponDateEqualsFaceForEveryFrequency) {
  for (int m : {1, 2, 4, 12}) {
    const auto bond = MakeBond(Fixed(0.06, m));
    const auto p = PriceAt(bond, D(2022, 1, 15), 0.06);  // on the grid for every frequency
    EXPECT_NEAR(p.dirty, 100.0, kClosedForm) << m;
    EXPECT_NEAR(p.clean, 100.0, kClosedForm) << m;
    EXPECT_NEAR(p.accrued, 0.0, kClosedForm) << m;
    EXPECT_NEAR(p.w, 1.0, 1e-15) << m;
  }
}

TEST(Pricing, ParBondForEveryDayCountOnCouponDate) {
  for (DayCount c : {DayCount::Act365F, DayCount::Act360, DayCount::ActActIsda,
                     DayCount::Thirty360US, DayCount::Thirty360E}) {
    auto raw = Fixed(0.05);
    raw.day_count = c;
    const auto p = PriceAt(MakeBond(raw), D(2023, 1, 15), 0.05);
    EXPECT_NEAR(p.clean, 100.0, kClosedForm);
    EXPECT_NEAR(p.accrued, 0.0, kClosedForm);
  }
}

// ---------------------------------------------------------------- premium / discount
TEST(Pricing, PremiumBondMatchesAnnuityFormula) {
  // 6% coupon, y = 5%, settle 2023-01-15: n = 4 periods, c = 3, i = 0.025.
  const auto p = PriceAt(MakeBond(Fixed(0.06)), D(2023, 1, 15), 0.05);
  EXPECT_NEAR(p.dirty, AnnuityPrice(100.0, 3.0, 0.025, 4), kClosedForm);
  EXPECT_GT(p.clean, 100.0);
}

TEST(Pricing, DiscountBondMatchesAnnuityFormula) {
  // 4% coupon, y = 6%: n = 4, c = 2, i = 0.03.
  const auto p = PriceAt(MakeBond(Fixed(0.04)), D(2023, 1, 15), 0.06);
  EXPECT_NEAR(p.dirty, AnnuityPrice(100.0, 2.0, 0.03, 4), kClosedForm);
  EXPECT_LT(p.clean, 100.0);
}

TEST(Pricing, YieldZeroEqualsSumOfUndiscountedFlows) {
  // 5% semiannual, 10 coupons of 2.5 plus 100 = 125 (hand sum).
  const auto p = PriceAt(MakeBond(Fixed(0.05)), D(2020, 1, 15), 0.0);
  EXPECT_NEAR(p.dirty, 125.0, kClosedForm);
}

// ---------------------------------------------------------------- coupon-date and mid-period settlement
TEST(Pricing, SettlementOnCouponDateExcludesThatCoupon) {
  const auto bond = MakeBond(Fixed(0.05));
  const auto p = PriceAt(bond, D(2023, 1, 15), 0.07);
  EXPECT_NEAR(p.w, 1.0, 1e-15);
  EXPECT_NEAR(p.accrued, 0.0, kClosedForm);
  EXPECT_NEAR(p.clean, p.dirty, kClosedForm);
  // Four remaining flows (2023-07-15 .. 2025-01-15): the 2023-01-15 coupon is not in the price.
  const auto setup = PrepareAt(bond, D(2023, 1, 15));
  ASSERT_EQ(setup.flows.size(), 4u);
  EXPECT_EQ(setup.flows.front().k, 0);
  EXPECT_NEAR(p.dirty, AnnuityPrice(100.0, 2.5, 0.035, 4), kClosedForm);
}

TEST(Pricing, ParBondMidPeriodDirtyIsFaceTimesOnePlusIPowerOneMinusW) {
  // Par bond value just before the next coupon is F*(1+i); discounting the remaining
  // fraction w gives dirty = F*(1+i)^(1-w). 30/360: 2023-03-15 -> 2023-07-15 = 120 days,
  // period = 180 days, so w = 2/3.
  const auto p = PriceAt(MakeBond(Fixed(0.05)), D(2023, 3, 15), 0.05);
  EXPECT_NEAR(p.w, 2.0 / 3.0, 1e-14);
  EXPECT_NEAR(p.dirty, 100.0 * std::pow(1.025, 1.0 / 3.0), kClosedForm);
  EXPECT_NEAR(p.accrued, 2.5 / 3.0, kClosedForm);
  EXPECT_NEAR(p.clean, 100.0 * std::pow(1.025, 1.0 / 3.0) - 2.5 / 3.0, kClosedForm);
}

TEST(Pricing, DayBeforeCouponDate) {
  // 2023-01-14: DC(settle, next) = 1 day, period = 180 days, w = 1/180.
  const auto p = PriceAt(MakeBond(Fixed(0.05)), D(2023, 1, 14), 0.05);
  EXPECT_NEAR(p.w, 1.0 / 180.0, 1e-15);
  EXPECT_NEAR(p.dirty, 100.0 * std::pow(1.025, 179.0 / 180.0), kClosedForm);
  EXPECT_NEAR(p.accrued, 2.5 * 179.0 / 180.0, kClosedForm);
  // The coupon due the next day is in the price: 5 flows remain.
  EXPECT_EQ(PrepareAt(MakeBond(Fixed(0.05)), D(2023, 1, 14)).flows.size(), 5u);
}

TEST(Pricing, LastPeriodSettlement) {
  // One flow left: 102.5 at k = 0. Settle 2024-10-15: DC = 90 of 180, w = 0.5.
  const auto p = PriceAt(MakeBond(Fixed(0.05)), D(2024, 10, 15), 0.06);
  EXPECT_NEAR(p.w, 0.5, 1e-14);
  EXPECT_NEAR(p.dirty, 102.5 / std::pow(1.03, 0.5), kClosedForm);
}

TEST(Pricing, ActActIsdaWIsRatioOfYearFractionsNotDays) {
  // Assumption A1. Semiannual EOM bond 2023-06-30 .. 2025-06-30, ACT/ACT ISDA.
  // Period 2023-12-31 -> 2024-06-30 spans New Year: DC = 1/365 + 181/366.
  // Settle 2024-02-15 -> next: 136 days all in 2024: 136/366.
  auto raw = Fixed(0.05);
  raw.issue = {2023, 6, 30};
  raw.maturity = {2025, 6, 30};
  raw.day_count = DayCount::ActActIsda;
  const auto setup = PrepareAt(MakeBond(raw), D(2024, 2, 15));
  const double w_expected = (136.0 / 366.0) / (1.0 / 365.0 + 181.0 / 366.0);
  EXPECT_NEAR(setup.w, w_expected, 1e-14);
  // A day-count-ratio implementation would give 136/182 = 0.7472527...; ensure we differ.
  EXPECT_GT(std::fabs(setup.w - 136.0 / 182.0), 1e-7);
}

TEST(Pricing, AccruedUsesOneMinusW_EvenWhenThirty360IsNotAdditive) {
  // Assumption A2. 30/360 US, monthly EOM: prev 2024-02-29, settle 2024-03-15, next 2024-03-31.
  // DC(settle, next) = 16, DC(prev, next) = 30 -> w = 16/30; accrued = 12 * 14/30 = 5.6
  // (DC(prev, settle) = 15 would give 6.0; that form is NOT used).
  RawBondTerms raw = ValidRaw();
  raw.face_value = 1200.0;
  raw.coupon_rate = 0.12;
  raw.frequency = 12;
  raw.issue = {2024, 2, 29};
  raw.maturity = {2024, 3, 31};
  const auto p = PriceAt(MakeBond(raw), D(2024, 3, 15), 0.05);
  EXPECT_NEAR(p.w, 16.0 / 30.0, 1e-14);
  EXPECT_NEAR(p.accrued, 5.6, 1e-12);
  // dirty: single flow 1212 at k = 0: 1212 / (1 + 0.05/12)^(16/30).
  EXPECT_NEAR(p.dirty, 1212.0 / std::pow(1.0 + 0.05 / 12.0, 16.0 / 30.0), 1e-9);
}

// ---------------------------------------------------------------- zero coupon
TEST(Pricing, ZeroCouponClosedFormOnGridDate) {
  // settle 2023-01-15, maturity 2025-01-15, m = 2: m*T = 4. dirty = 100 / 1.03^4.
  const auto p = PriceAt(MakeBond(Zero()), D(2023, 1, 15), 0.06);
  EXPECT_NEAR(p.dirty, 100.0 / std::pow(1.03, 4.0), kClosedForm);
  EXPECT_NEAR(p.accrued, 0.0, kClosedForm);
  EXPECT_NEAR(p.clean, p.dirty, kClosedForm);
}

TEST(Pricing, ZeroCouponClosedFormForEveryFrequency) {
  // Settle 2022-01-15 on every frequency's grid; 3 years left: m*T = 3m.
  for (int m : {1, 2, 4, 12}) {
    const auto p = PriceAt(MakeBond(Zero(m)), D(2022, 1, 15), 0.04);
    EXPECT_NEAR(p.dirty, 100.0 / std::pow(1.0 + 0.04 / m, 3.0 * m), kClosedForm) << m;
  }
}

TEST(Pricing, ZeroCouponMidPeriodExponentIsKPlusW) {
  // Settle 2023-03-15: w = 2/3, maturity is 3 periods after `next`: exponent 3 + 2/3 = 11/3 = m*T
  // with T = 11/6 years.
  const auto p = PriceAt(MakeBond(Zero()), D(2023, 3, 15), 0.06);
  EXPECT_NEAR(p.dirty, 100.0 / std::pow(1.03, 11.0 / 3.0), kClosedForm);
  EXPECT_NEAR(p.accrued, 0.0, kClosedForm);
  const auto setup = PrepareAt(MakeBond(Zero()), D(2023, 3, 15));
  ASSERT_EQ(setup.flows.size(), 1u);
  EXPECT_EQ(setup.flows[0].k, 3);
}

// ---------------------------------------------------------------- worked examples (docs/pricing.md)
TEST(Pricing, WorkedExample1DiscountBondOnCouponDate) {
  auto raw = Fixed(0.05);
  raw.issue = {2023, 1, 15};
  raw.maturity = {2025, 1, 15};
  const auto p = PriceAt(MakeBond(raw), D(2023, 1, 15), 0.06);
  EXPECT_NEAR(p.dirty, 98.1415, 5e-5);
  EXPECT_NEAR(p.accrued, 0.0, 1e-12);
  EXPECT_NEAR(p.clean, 98.1415, 5e-5);
}

TEST(Pricing, WorkedExample2MidPeriodThirty360) {
  RawBondTerms raw = ValidRaw();
  raw.coupon_rate = 0.04;
  raw.issue = {2025, 3, 15};
  raw.maturity = {2026, 3, 15};
  const auto p = PriceAt(MakeBond(raw), D(2025, 7, 1), 0.05);
  EXPECT_NEAR(p.w, 74.0 / 180.0, 1e-14);
  EXPECT_NEAR(p.accrued, 1.177778, 1e-6);
  EXPECT_NEAR(p.dirty, 100.48692, 2e-5);
  EXPECT_NEAR(p.clean, 99.30914, 2e-5);
}

TEST(Pricing, WorkedExample3ZeroCouponClosedForm) {
  RawBondTerms raw = ValidRaw();
  raw.kind = BondKind::ZeroCoupon;
  raw.face_value = 1000.0;
  raw.coupon_rate = 0.0;
  raw.frequency = 1;
  raw.issue = {2022, 6, 30};
  raw.maturity = {2025, 6, 30};
  const auto p = PriceAt(MakeBond(raw), D(2023, 6, 30), 0.04);
  EXPECT_NEAR(p.dirty, 924.5562, 1e-4);  // 1000 / 1.0816
  EXPECT_NEAR(p.accrued, 0.0, 1e-12);
}

// ---------------------------------------------------------------- invariants
TEST(PricingInvariants, DirtyEqualsCleanPlusAccrued) {
  const auto bond = MakeBond(Fixed(0.05));
  for (auto settle : {D(2020, 1, 15), D(2021, 3, 3), D(2022, 7, 14), D(2023, 1, 15), D(2024, 12, 31)}) {
    for (double y : {-0.01, 0.0, 0.03, 0.05, 0.12}) {
      const auto p = PriceAt(bond, settle, y);
      EXPECT_NEAR(p.clean + p.accrued, p.dirty, 1e-12);
    }
  }
}

TEST(PricingInvariants, PriceStrictlyDecreasingInYield) {
  for (const auto& raw : {Fixed(0.05), Fixed(0.05, 12), Zero()}) {
    const auto setup = PrepareAt(MakeBond(raw), D(2022, 5, 20));  // mid-period
    double prev_dirty = std::numeric_limits<double>::infinity();
    double prev_clean = std::numeric_limits<double>::infinity();
    for (int i = -50; i <= 300; ++i) {  // y from -0.05 to 0.30
      auto r = yubi::price_from_yield(setup, i / 1000.0);
      ASSERT_TRUE(r.ok());
      EXPECT_LT(r.value().dirty, prev_dirty) << "y=" << i / 1000.0;
      EXPECT_LT(r.value().clean, prev_clean) << "y=" << i / 1000.0;
      prev_dirty = r.value().dirty;
      prev_clean = r.value().clean;
    }
  }
}

TEST(PricingInvariants, PriceIncreasingInCoupon) {
  double prev = -1.0;
  for (double rate : {0.0, 0.01, 0.03, 0.05, 0.08, 0.15}) {
    const auto p = PriceAt(MakeBond(Fixed(rate)), D(2022, 5, 20), 0.05);
    EXPECT_GT(p.dirty, prev) << rate;
    prev = p.dirty;
  }
}

TEST(PricingInvariants, ZeroCouponAccruesNothingAndHasNoCouponFlow) {
  const auto bond = MakeBond(Zero());
  for (auto settle : {D(2020, 1, 15), D(2021, 9, 9), D(2024, 7, 14)}) {
    const auto setup = PrepareAt(bond, settle);
    ASSERT_EQ(setup.flows.size(), 1u);
    EXPECT_NEAR(setup.flows[0].amount, 100.0, 1e-12);  // principal only
    EXPECT_NEAR(PriceAt(bond, settle, 0.05).accrued, 0.0, 1e-15);
  }
}

TEST(PricingInvariants, PricesAndWAreInRange) {
  const auto bond = MakeBond(Fixed(0.05, 4));
  for (int day = 0; day < 1800; day += 7) {
    auto settle = yubi::Date::from_days_since_epoch(D(2020, 1, 15).days_since_epoch() + day);
    ASSERT_TRUE(settle.ok());
    const auto p = PriceAt(bond, settle.value(), 0.05);
    EXPECT_GT(p.w, 0.0);
    EXPECT_LE(p.w, 1.0);
    EXPECT_GE(p.accrued, 0.0);
    EXPECT_LT(p.accrued, 1.25 + 1e-12);  // < one quarterly coupon
    EXPECT_GT(p.dirty, 0.0);
  }
}

TEST(PricingInvariants, DeterministicBitIdenticalOutput) {
  const auto bond = MakeBond(Fixed(0.05));
  const auto a = PriceAt(bond, D(2022, 5, 20), 0.0731);
  const auto b = PriceAt(bond, D(2022, 5, 20), 0.0731);
  EXPECT_EQ(std::memcmp(&a, &b, sizeof(a)), 0);  // bit-identity, not FP ==
}

// ---------------------------------------------------------------- errors
TEST(PricingErrors, InvalidYieldIsRejected) {
  const auto setup = PrepareAt(MakeBond(Fixed(0.05)), D(2022, 5, 20));
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  EXPECT_EQ(yubi::price_from_yield(setup, nan).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(yubi::price_from_yield(setup, inf).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(yubi::price_from_yield(setup, -2.0).error().code, ErrorCode::InvalidYield);  // 1 + y/m = 0
  EXPECT_EQ(yubi::price_from_yield(setup, -5.0).error().code, ErrorCode::InvalidYield);
}

TEST(PricingErrors, OverflowIsNumericalFailureNotAPrice) {
  // 50-year monthly bond (600 periods) at y just above -12: base ~ 8e-13, base^-600 overflows.
  RawBondTerms raw = ValidRaw();
  raw.frequency = 12;
  raw.issue = {2020, 1, 15};
  raw.maturity = {2070, 1, 15};
  const auto setup = PrepareAt(MakeBond(raw), D(2020, 1, 15));
  auto r = yubi::price_from_yield(setup, -11.99999999999);
  ASSERT_FALSE(r.ok());
  EXPECT_EQ(r.error().code, ErrorCode::NumericalFailure);
}

TEST(PricingErrors, SettlementOutsideLifetimeIsRejected) {
  const auto bond = MakeBond(Fixed(0.05));
  const auto sched = Sched(bond);
  EXPECT_EQ(yubi::prepare_pricing(bond, sched, D(2020, 1, 14)).error().code, ErrorCode::SettlementBeforeIssue);
  EXPECT_EQ(yubi::prepare_pricing(bond, sched, D(2025, 1, 15)).error().code, ErrorCode::MaturedBond);
  EXPECT_EQ(yubi::prepare_pricing(bond, sched, D(2026, 1, 1)).error().code, ErrorCode::MaturedBond);
}

TEST(PricingErrors, ScheduleMustMatchBond) {
  const auto bond = MakeBond(Fixed(0.05));
  auto other = yubi::generate_schedule(D(2020, 1, 15), D(2025, 1, 15), 4);
  ASSERT_TRUE(other.ok());
  EXPECT_EQ(yubi::prepare_pricing(bond, other.value(), D(2021, 1, 1)).error().code, ErrorCode::InvalidInput);
}
