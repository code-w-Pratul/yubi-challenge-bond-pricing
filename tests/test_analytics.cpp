// Duration / convexity tests.
//
// Oracles (none is the implementation):
//   * closed forms derived by hand: zero-coupon Macaulay = time to maturity, par-bond
//     modified duration (1 - (1+y/m)^-n)/y, single-flow bonds, the docs/analytics.md example
//   * central finite differences of the PRICER with dy = 1e-5 (a derivative-consistency check:
//     Modified = -P'/P, Convexity = P''/P)
//   * the independent Python reference (test_analytics_reference.cpp)
//
// Documented tolerances
//   closed forms        : 1e-11 relative (a handful of pow/sum operations, ~1e-15 each)
//   hand-worked example : 5e-6 absolute (the docs show 6 decimals)
//   finite differences, dy = 1e-5:
//     modified   |diff| <= 1e-6 * max(1, D). Round-off ~ eps/dy ~ 1e-11; truncation
//                (dy^2/6)|P'''/P| ~ 1.7e-11 * T^3 <= 5e-7 for T = 30.
//     convexity  |diff| <= 1e-4 + 1e-6*C + 4*(N/2 + 2)*eps/dy^2   (ConvexityFdTolerance below).
//                Truncation (dy^2/12)|P''''/P| ~ 8e-12 * T^4 <= 7e-6 for T = 30. Round-off is the
//                dominant term and grows with the number of periods N, because pow() error grows
//                with the exponent and is divided by dy^2 = 1e-10: about 8e-5 for N = 14 and 1.6e-3
//                for N = 355. A first version of this test used a fixed tolerance of 1e-4 and failed
//                on the 355-period bond at 4.8e-4; the measured differences are noise, since the
//                analytics match the independent 40-digit Python reference to <1e-15 relative.
//     A wrong formula term moves convexity by >= 1e-2, far above these tolerances.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "test_util.hpp"
#include "yubi/analytics/analytics.hpp"

using yubi::BondKind;
using yubi::DayCount;
using yubi::ErrorCode;
using yubi::RawBondTerms;

namespace {
constexpr double kBump = 1e-5;

RawBondTerms Fixed(double rate, int freq, yubi::CivilDate issue, yubi::CivilDate maturity) {
  RawBondTerms r = ValidRaw();
  r.coupon_rate = rate;
  r.frequency = freq;
  r.issue = issue;
  r.maturity = maturity;
  return r;
}

RawBondTerms Zero(int freq, yubi::CivilDate issue, yubi::CivilDate maturity) {
  RawBondTerms r = Fixed(0.0, freq, issue, maturity);
  r.kind = BondKind::ZeroCoupon;
  return r;
}

yubi::PricingSetup Prepare(const RawBondTerms& raw, const yubi::Date& settle) {
  const auto bond = MakeBond(raw);
  auto s = yubi::generate_schedule(bond.issue(), bond.maturity(), bond.frequency());
  EXPECT_TRUE(s.ok()) << (s.ok() ? "" : s.error().message);
  auto p = yubi::prepare_pricing(bond, s.value(), settle);
  EXPECT_TRUE(p.ok()) << (p.ok() ? "" : p.error().message);
  return p.value();
}

yubi::Analytics AnalyticsOf(const yubi::PricingSetup& setup, double y) {
  auto r = yubi::compute_analytics(setup, y);
  EXPECT_TRUE(r.ok()) << "y=" << y << (r.ok() ? "" : r.error().message);
  return r.value();
}

double DirtyOf(const yubi::PricingSetup& setup, double y) {
  auto r = yubi::price_from_yield(setup, y);
  EXPECT_TRUE(r.ok()) << "y=" << y << (r.ok() ? "" : r.error().message);
  return r.value().dirty;
}

double RelNear(double want) { return 1e-11 * std::max(1.0, std::fabs(want)); }

// Tolerance for |Convexity - second central difference| at dy = kBump (see header comment):
//   1e-4 + 1e-6*C            truncation error, <= ~7e-6 for T = 30
//   4*(N/2 + 2)*eps/dy^2     worst-case ROUND-OFF of the price second difference. A price term
//                            base^e carries relative error ~ (e/2 + 2)*eps (base is rounded, then
//                            raised to e <= N); the numerator P(y+dy) - 2P(y) + P(y-dy) combines
//                            4 such prices and is divided by dy^2. N = periods to maturity.
double ConvexityFdTolerance(const yubi::PricingSetup& setup, double convexity) {
  const double n = static_cast<double>(setup.flows.back().k + 1);
  const double eps = std::numeric_limits<double>::epsilon();
  return 1e-4 + 1e-6 * convexity + 4.0 * (n / 2.0 + 2.0) * eps / (kBump * kBump);
}

struct Case {
  const char* name;
  RawBondTerms raw;
  yubi::Date settle;
};
}  // namespace

// ---------------------------------------------------------------- zero-coupon closed forms
TEST(AnalyticsZeroCoupon, MacaulayEqualsTimeToMaturityOnCouponDate) {
  // 3 years left on a coupon date: n = 3m periods, single flow at tau = 3m/m = 3.
  for (int m : {1, 2, 4, 12}) {
    for (DayCount dc : {DayCount::Act365F, DayCount::Act360, DayCount::ActActIsda,
                        DayCount::Thirty360US, DayCount::Thirty360E}) {
      auto raw = Zero(m, {2020, 1, 15}, {2025, 1, 15});
      raw.day_count = dc;
      const auto setup = Prepare(raw, D(2022, 1, 15));
      for (double y : {-0.01, 0.0, 0.04, 0.12}) {
        const double base = 1.0 + y / m;
        const auto a = AnalyticsOf(setup, y);
        EXPECT_NEAR(a.macaulay, 3.0, RelNear(3.0)) << "m=" << m << " y=" << y;
        EXPECT_NEAR(a.modified, 3.0 / base, RelNear(3.0)) << "m=" << m << " y=" << y;
        EXPECT_NEAR(a.convexity, 3.0 * (3.0 + 1.0 / m) / (base * base), RelNear(10.0)) << "m=" << m << " y=" << y;
      }
    }
  }
}

TEST(AnalyticsZeroCoupon, MidPeriodMacaulayIsKPlusWOverM) {
  // Settle 2023-03-15, w = 2/3, maturity 3 periods after next: e = 11/3, tau = 11/6 years (m = 2).
  const auto setup = Prepare(Zero(2, {2020, 1, 15}, {2025, 1, 15}), D(2023, 3, 15));
  const double tau = 11.0 / 6.0;
  const auto a = AnalyticsOf(setup, 0.06);
  EXPECT_NEAR(a.macaulay, tau, RelNear(tau));
  EXPECT_NEAR(a.modified, tau / 1.03, RelNear(tau));
  EXPECT_NEAR(a.convexity, tau * (tau + 0.5) / (1.03 * 1.03), RelNear(5.0));
  EXPECT_NEAR(a.convexity, 4.032216, 5e-6);  // value quoted in docs/analytics.md
}

TEST(AnalyticsZeroCoupon, DurationIsIndependentOfCouponFreeYield) {
  // Macaulay of a zero-coupon bond does not depend on y at all.
  const auto setup = Prepare(Zero(2, {2020, 1, 15}, {2025, 1, 15}), D(2023, 1, 15));
  for (double y : {-0.5, 0.0, 0.07, 3.0}) EXPECT_NEAR(AnalyticsOf(setup, y).macaulay, 2.0, 1e-11);
}

// ---------------------------------------------------------------- coupon-bond closed forms
TEST(AnalyticsCouponBond, SingleRemainingFlow) {
  // 2024-10-15, last period of the 5% bond: w = 0.5, one flow at k = 0: tau = w/m = 0.25 years.
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2025, 1, 15}), D(2024, 10, 15));
  const auto a = AnalyticsOf(setup, 0.06);
  EXPECT_NEAR(a.macaulay, 0.25, 1e-12);
  EXPECT_NEAR(a.modified, 0.25 / 1.03, 1e-12);
  EXPECT_NEAR(a.convexity, 0.25 * 0.75 / (1.03 * 1.03), 1e-12);
}

TEST(AnalyticsCouponBond, WorkedExampleFromDocs) {
  // docs/analytics.md: 5% semiannual, 2 years, settle on issue (coupon date), y = 6%.
  const auto setup = Prepare(Fixed(0.05, 2, {2023, 1, 15}, {2025, 1, 15}), D(2023, 1, 15));
  const auto a = AnalyticsOf(setup, 0.06);
  EXPECT_NEAR(a.macaulay, 1.927236, 5e-6);
  EXPECT_NEAR(a.modified, 1.871103, 5e-6);
  EXPECT_NEAR(a.convexity, 4.484914, 5e-6);
}

TEST(AnalyticsCouponBond, ParBondModifiedDurationClosedForm) {
  // Par bond (coupon == yield) on a coupon date: D_mod = (1 - (1 + y/m)^-n) / y with n = 10m.
  for (int m : {1, 2, 4, 12}) {
    const double y = 0.06;
    const auto setup = Prepare(Fixed(y, m, {2020, 1, 15}, {2030, 1, 15}), D(2020, 1, 15));
    const double want = (1.0 - std::pow(1.0 + y / m, -10.0 * m)) / y;
    const auto a = AnalyticsOf(setup, y);
    EXPECT_NEAR(a.modified, want, RelNear(want)) << m;
    EXPECT_NEAR(a.macaulay, want * (1.0 + y / m), RelNear(want)) << m;
  }
}

// ---------------------------------------------------------------- relations and invariants
TEST(AnalyticsInvariants, ModifiedIsMacaulayOverOnePlusYOverM) {
  const Case cases[] = {
      {"coupon", Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2022, 5, 20)},
      {"zero", Zero(4, {2020, 1, 15}, {2030, 1, 15}), D(2022, 5, 20)},
      {"monthly", Fixed(0.04, 12, {2020, 1, 15}, {2040, 1, 15}), D(2025, 3, 3)}};
  for (const auto& c : cases) {
    const int m = MakeBond(c.raw).frequency();
    const auto setup = Prepare(c.raw, c.settle);
    for (double y : {-0.01, 0.03, 0.08, 0.5}) {
      const auto a = AnalyticsOf(setup, y);
      EXPECT_NEAR(a.modified * (1.0 + y / m), a.macaulay, 1e-14 * std::max(1.0, a.macaulay)) << c.name << y;
    }
  }
}

TEST(AnalyticsInvariants, MacaulayBoundedByFirstAndLastCashFlowTimes) {
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2024, 3, 15));
  // Settle 2024-03-15: w = 2/3. First tau = w/2; last tau = (k_last + w)/2 with k_last = 11 (12 flows).
  ASSERT_EQ(setup.flows.size(), 12u);  // 2024-07-15 .. 2030-01-15
  const double first = setup.w / 2.0;
  const double last = (11.0 + setup.w) / 2.0;
  for (double y : {-0.01, 0.0, 0.05, 0.3}) {
    const auto a = AnalyticsOf(setup, y);
    EXPECT_GT(a.macaulay, first);
    EXPECT_LT(a.macaulay, last);  // strict: coupons pull the average time earlier
    EXPECT_GT(a.convexity, 0.0);
    EXPECT_GT(a.modified, 0.0);
  }
}

TEST(AnalyticsInvariants, MacaulayDecreasesWithCouponAndWithYield) {
  const yubi::Date settle = D(2022, 1, 15);  // coupon date for the 2020-2030 bond
  double prev = std::numeric_limits<double>::infinity();
  for (double rate : {0.0, 0.02, 0.05, 0.10, 0.20}) {  // higher coupon -> shorter duration
    const auto a = AnalyticsOf(Prepare(Fixed(rate, 2, {2020, 1, 15}, {2030, 1, 15}), settle), 0.05);
    EXPECT_LT(a.macaulay, prev) << rate;
    prev = a.macaulay;
  }
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), settle);
  prev = std::numeric_limits<double>::infinity();
  for (int i = -10; i <= 200; i += 5) {  // higher yield -> shorter duration (coupon bond)
    const double d = AnalyticsOf(setup, i / 1000.0).macaulay;
    EXPECT_LT(d, prev) << i;
    prev = d;
  }
}

TEST(AnalyticsInvariants, DurationAndConvexityIncreaseWithMaturityForParBonds) {
  double prev_mod = 0.0, prev_conv = 0.0;
  for (int years : {1, 2, 5, 10, 20, 30}) {
    const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2020 + years, 1, 15}), D(2020, 1, 15));
    const auto a = AnalyticsOf(setup, 0.05);
    EXPECT_GT(a.modified, prev_mod) << years;
    EXPECT_GT(a.convexity, prev_conv) << years;
    prev_mod = a.modified;
    prev_conv = a.convexity;
  }
}

TEST(AnalyticsInvariants, ZeroCouponHasLongerDurationThanCouponBondOfSameMaturity) {
  const auto coupon = AnalyticsOf(Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2020, 1, 15)), 0.05);
  const auto zero = AnalyticsOf(Prepare(Zero(2, {2020, 1, 15}, {2030, 1, 15}), D(2020, 1, 15)), 0.05);
  EXPECT_NEAR(zero.macaulay, 10.0, 1e-11);
  EXPECT_LT(coupon.macaulay, zero.macaulay);
  EXPECT_LT(coupon.convexity, zero.convexity);
}

TEST(AnalyticsInvariants, DeterministicBitIdenticalOutput) {
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2022, 5, 20));
  const auto a = AnalyticsOf(setup, 0.0731);
  const auto b = AnalyticsOf(setup, 0.0731);
  EXPECT_EQ(std::memcmp(&a, &b, sizeof(a)), 0);  // bit-identity, not FP ==
}

// ---------------------------------------------------------------- finite-difference cross-check
TEST(AnalyticsFiniteDifference, CentralBumpsOfThePricerMatchClosedForms) {
  const Case cases[] = {
      {"5% semi 10y, mid-period", Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2023, 3, 15)},
      {"5% semi 10y, coupon date", Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2023, 1, 15)},
      {"8% annual 10y", Fixed(0.08, 1, {2020, 1, 15}, {2030, 1, 15}), D(2022, 9, 1)},
      {"3% quarterly 5y", Fixed(0.03, 4, {2020, 1, 15}, {2025, 1, 15}), D(2021, 6, 30)},
      {"4% monthly 30y", Fixed(0.04, 12, {2020, 1, 15}, {2050, 1, 15}), D(2020, 7, 4)},
      {"zero semi 10y", Zero(2, {2020, 1, 15}, {2030, 1, 15}), D(2021, 2, 2)},
      {"zero annual 5y, coupon date", Zero(1, {2020, 1, 15}, {2025, 1, 15}), D(2022, 1, 15)},
      {"ACT/ACT bond", [] { auto r = Fixed(0.06, 2, {2020, 6, 30}, {2028, 6, 30}); r.day_count = DayCount::ActActIsda; return r; }(),
       D(2024, 2, 15)},
  };
  double worst_d = 0.0, worst_c = 0.0;
  for (const auto& c : cases) {
    const auto setup = Prepare(c.raw, c.settle);
    for (double y : {-0.02, 0.0, 0.03, 0.06, 0.15}) {
      const double p0 = DirtyOf(setup, y);
      const double up = DirtyOf(setup, y + kBump);
      const double dn = DirtyOf(setup, y - kBump);
      const double mod_fd = -(up - dn) / (2.0 * kBump * p0);
      const double conv_fd = (up - 2.0 * p0 + dn) / (kBump * kBump * p0);
      const auto a = AnalyticsOf(setup, y);
      const double dd = std::fabs(a.modified - mod_fd);
      const double dc = std::fabs(a.convexity - conv_fd);
      worst_d = std::max(worst_d, dd);
      worst_c = std::max(worst_c, dc);
      std::printf("[  diag    ] %-28s y=%5.2f periods=%3d |dMod|=%.2e |dConv|=%.2e\n", c.name, y,
                  setup.flows.back().k + 1, dd, dc);
      EXPECT_LE(dd, 1e-6 * std::max(1.0, a.modified)) << c.name << " y=" << y << " mod " << a.modified << " fd " << mod_fd;
      EXPECT_LE(dc, ConvexityFdTolerance(setup, a.convexity))
          << c.name << " y=" << y << " conv " << a.convexity << " fd " << conv_fd;
    }
  }
  std::printf("[  info    ] finite-difference check (dy=1e-5): worst |modified diff| %.3e, worst |convexity diff| %.3e\n",
              worst_d, worst_c);
}

TEST(AnalyticsFiniteDifference, SecondOrderTaylorPredictsLargerYieldMoves) {
  // P(y + d)/P(y) ~ 1 - D_mod*d + 0.5*C*d^2; the error is third order in d.
  // d = +-1e-3, T <= 10: third-order term <= d^3/6 * T^3 ~ 1.7e-7, so 1e-6 is a safe bound.
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2030, 1, 15}), D(2023, 3, 15));
  const double y = 0.05;
  const auto a = AnalyticsOf(setup, y);
  const double p0 = DirtyOf(setup, y);
  for (double d : {-1e-3, 1e-3}) {
    const double predicted = 1.0 - a.modified * d + 0.5 * a.convexity * d * d;
    EXPECT_NEAR(DirtyOf(setup, y + d) / p0, predicted, 1e-6) << d;
  }
}

// ---------------------------------------------------------------- errors
TEST(AnalyticsErrors, InvalidYieldIsRejected) {
  const auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2025, 1, 15}), D(2022, 5, 20));
  EXPECT_EQ(yubi::compute_analytics(setup, std::numeric_limits<double>::quiet_NaN()).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(yubi::compute_analytics(setup, std::numeric_limits<double>::infinity()).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(yubi::compute_analytics(setup, -2.0).error().code, ErrorCode::InvalidYield);  // 1 + y/m = 0
  EXPECT_EQ(yubi::compute_analytics(setup, -7.0).error().code, ErrorCode::InvalidYield);
}

TEST(AnalyticsErrors, MalformedSetupIsRejected) {
  yubi::PricingSetup blank;  // frequency 0
  EXPECT_EQ(yubi::compute_analytics(blank, 0.05).error().code, ErrorCode::InvalidFrequency);
  auto setup = Prepare(Fixed(0.05, 2, {2020, 1, 15}, {2025, 1, 15}), D(2022, 5, 20));
  auto no_flows = setup;
  no_flows.flows.clear();
  EXPECT_EQ(yubi::compute_analytics(no_flows, 0.05).error().code, ErrorCode::InvalidInput);
  auto bad_w = setup;
  bad_w.w = 0.0;
  EXPECT_EQ(yubi::compute_analytics(bad_w, 0.05).error().code, ErrorCode::InvalidInput);
}

TEST(AnalyticsErrors, OverflowIsNumericalFailureNotANumber) {
  const auto setup = Prepare(Fixed(0.05, 12, {2020, 1, 15}, {2070, 1, 15}), D(2020, 1, 15));
  const auto r = yubi::compute_analytics(setup, -11.99999999999);  // base ~ 8e-13, 600 periods
  ASSERT_FALSE(r.ok());
  EXPECT_EQ(r.error().code, ErrorCode::NumericalFailure);
}
