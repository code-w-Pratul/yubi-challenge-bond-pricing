// Yield solver tests.
//
// Oracles: the yield used to generate a price is the expected answer (round trip),
// and in test_yield_solver_reference.cpp the prices come from the independent
// Python pricer. Tolerances (documented):
//   kYieldTol   = 1e-9 * max(1, |y|) absolute. The solver stops at relative price
//                 error 1e-12 or bracket width 1e-14, giving yield errors of ~1e-12 or
//                 better even when price is insensitive to yield (y ~ 1e3), so this has margin.
//   kPriceTol   = 1e-9 relative, for re-pricing the solved yield.
#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <limits>

#include "test_util.hpp"
#include "yubi/yield_solver/yield_solver.hpp"

using yubi::BondKind;
using yubi::PriceKind;
using yubi::RawBondTerms;
using yubi::SolverOptions;
using yubi::SolverResult;
using yubi::SolverStatus;

namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

double YieldTol(double y) { return 1e-9 * std::max(1.0, std::fabs(y)); }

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

yubi::PricingSetup Prepare(const RawBondTerms& raw, const yubi::Date& settle) {
  const auto bond = MakeBond(raw);
  auto s = yubi::generate_schedule(bond.issue(), bond.maturity(), bond.frequency());
  EXPECT_TRUE(s.ok());
  auto p = yubi::prepare_pricing(bond, s.value(), settle);
  EXPECT_TRUE(p.ok()) << (p.ok() ? "" : p.error().message);
  return p.value();
}

yubi::Price PriceOf(const yubi::PricingSetup& setup, double y) {
  auto r = yubi::price_from_yield(setup, y);
  EXPECT_TRUE(r.ok()) << "y=" << y << (r.ok() ? "" : r.error().message);
  return r.value();
}

// Solve from a price generated at y0, for both price kinds; check yield and re-price.
void ExpectRoundTrip(const yubi::PricingSetup& setup, double y0, const char* what) {
  const auto p = PriceOf(setup, y0);
  for (PriceKind kind : {PriceKind::Dirty, PriceKind::Clean}) {
    const double input = kind == PriceKind::Dirty ? p.dirty : p.clean;
    if (input <= 0.0) {
      // At extreme yields dirty < accrued, so the CLEAN price is <= 0. A non-positive price is
      // invalid input by spec; the solver must say so and not return a yield.
      const SolverResult bad = yubi::solve_yield(setup, input, kind);
      EXPECT_EQ(bad.status, SolverStatus::InvalidInput) << what << " y0=" << y0;
      EXPECT_TRUE(std::isnan(bad.yield));
      continue;
    }
    const SolverResult r = yubi::solve_yield(setup, input, kind);
    ASSERT_EQ(r.status, SolverStatus::Converged) << what << " y0=" << y0 << ": " << r.message;
    EXPECT_NEAR(r.yield, y0, YieldTol(y0)) << what << " kind=" << (kind == PriceKind::Dirty ? "dirty" : "clean");
    EXPECT_GT(r.iterations, 0);
    EXPECT_LE(r.iterations, 200);
    EXPECT_TRUE(r.message.empty());
    const auto back = PriceOf(setup, r.yield);
    EXPECT_NEAR(back.dirty, p.dirty, 1e-9 * p.dirty) << what;
    // Residual is relative to the target dirty price and within the price tolerance
    // or implies a yield error below the yield tolerance.
    EXPECT_LE(std::fabs(r.residual), 1e-9 * p.dirty) << what;
  }
}
}  // namespace

// ---------------------------------------------------------------- round trips
TEST(YieldSolver, RoundTripPremiumParDiscount) {
  struct Case { const char* what; double coupon; double y0; } cases[] = {
      {"premium", 0.06, 0.03}, {"par", 0.05, 0.05}, {"discount", 0.04, 0.08}};
  for (const auto& c : cases) {
    for (auto settle : {D(2023, 1, 15), D(2023, 3, 15), D(2022, 11, 2), D(2024, 10, 14)}) {
      ExpectRoundTrip(Prepare(Fixed(c.coupon), settle), c.y0, c.what);
    }
  }
}

TEST(YieldSolver, RoundTripParBondEveryFrequencyIsTheCoupon) {
  // Closed form: par bond on a coupon date has yield == coupon rate (independent of the solver).
  for (int m : {1, 2, 4, 12}) {
    const auto setup = Prepare(Fixed(0.06, m), D(2022, 1, 15));
    const SolverResult r = yubi::solve_yield(setup, 100.0, PriceKind::Dirty);
    ASSERT_EQ(r.status, SolverStatus::Converged) << m;
    EXPECT_NEAR(r.yield, 0.06, 1e-10) << m;
    const SolverResult c = yubi::solve_yield(setup, 100.0, PriceKind::Clean);  // accrued = 0 here
    ASSERT_EQ(c.status, SolverStatus::Converged) << m;
    EXPECT_NEAR(c.yield, 0.06, 1e-10) << m;
  }
}

TEST(YieldSolver, RoundTripZeroCoupon) {
  for (int m : {1, 2, 4, 12}) {
    for (auto settle : {D(2022, 1, 15), D(2023, 3, 15), D(2024, 7, 1)}) {
      ExpectRoundTrip(Prepare(Zero(m), settle), 0.045, "zero-coupon");
    }
  }
}

TEST(YieldSolver, ZeroCouponClosedFormYield) {
  // 100 / 1.03^4 on a grid date: yield y = 2 * (1.03 - 1) = 0.06 for m = 2.
  const double price = 100.0 / std::pow(1.03, 4.0);
  const auto r = yubi::solve_yield(Prepare(Zero(), D(2023, 1, 15)), price, PriceKind::Clean);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_NEAR(r.yield, 0.06, 1e-10);
}

TEST(YieldSolver, ZeroRateFixedBondDoesNotProduceNaNAtExtremeLowYield) {
  // Regression, found by the 100,000-request scale run (request scale-77681): a FixedBullet bond with
  // coupon rate 0 has zero-amount coupon flows. At the solver's lowest bracket point (1 + y/m = 0.01)
  // pow(0.01, e) underflows to 0 for e > ~160, and 0/0 = NaN made the solver report NumericalFailure
  // for a perfectly valid price. Fixed by skipping zero-amount flows in the sums.
  RawBondTerms raw = ValidRaw();
  raw.face_value = 1000.0;
  raw.coupon_rate = 0.0;
  raw.frequency = 12;
  raw.issue = {2009, 8, 7};
  raw.maturity = {2031, 8, 7};
  raw.day_count = yubi::DayCount::Thirty360E;
  const auto setup = Prepare(raw, D(2016, 12, 4));
  ASSERT_GT(setup.flows.back().k, 170);  // long enough for the underflow

  // The raw sum at the bracket floor must be +inf (price above any target), never NaN.
  EXPECT_TRUE(std::isinf(yubi::discounted_sum(setup, 0.01)));

  const double price = 647.227513;
  const auto r = yubi::solve_yield(setup, price, PriceKind::Dirty);
  ASSERT_EQ(r.status, SolverStatus::Converged) << r.message;
  // Independent closed form: only the final 1000 is non-zero, so 1000 / (1 + y/12)^e = price.
  const double e = static_cast<double>(setup.flows.back().k) + setup.w;
  const double y_closed = 12.0 * (std::pow(1000.0 / price, 1.0 / e) - 1.0);
  EXPECT_NEAR(r.yield, y_closed, 1e-9);
}

TEST(YieldSolver, CleanAndDirtyInputsAgree) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, 0.071);
  const auto a = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty);
  const auto b = yubi::solve_yield(setup, p.clean, PriceKind::Clean);
  ASSERT_EQ(a.status, SolverStatus::Converged);
  ASSERT_EQ(b.status, SolverStatus::Converged);
  EXPECT_NEAR(a.yield, b.yield, 1e-10);
  // Passing a clean price as if it were dirty must give a different (higher) yield:
  // the price kind parameter really matters.
  const auto wrong = yubi::solve_yield(setup, p.clean, PriceKind::Dirty);
  ASSERT_EQ(wrong.status, SolverStatus::Converged);
  EXPECT_GT(wrong.yield, a.yield + 1e-4);
}

// ---------------------------------------------------------------- extreme valid yields
TEST(YieldSolver, ExtremeValidYieldsRoundTrip) {
  // m = 2: valid yields are y > -2. Includes very negative (base 5e-5, needs lower
  // bracket expansion), zero, and very large (price insensitive to yield).
  const double yields[] = {-1.9999, -1.99, -1.9, -1.0, -0.5, 0.0, 0.5, 5.0, 50.0, 200.0, 900.0};
  for (double y0 : yields) {
    ExpectRoundTrip(Prepare(Fixed(0.05), D(2022, 5, 20)), y0, "extreme coupon bond");
    ExpectRoundTrip(Prepare(Zero(), D(2022, 5, 20)), y0, "extreme zero-coupon");
  }
}

TEST(YieldSolver, LowerBracketExpansionIsUsed) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, -1.9999);  // base 5e-5: below the default lo of -1.98
  const auto r = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_GT(r.expansions, 0);
  EXPECT_LT(r.yield, -1.98);
}

TEST(YieldSolver, UpperBracketExpansionIsUsed) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, 50.0);  // above the default hi of 1.0
  const auto r = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_GT(r.expansions, 0);
  EXPECT_GT(r.yield, 1.0);
}

TEST(YieldSolver, LongMonthlyBondRoundTrip) {
  RawBondTerms raw = ValidRaw();
  raw.frequency = 12;
  raw.issue = {2020, 1, 15};
  raw.maturity = {2070, 1, 15};  // 600 periods
  const auto setup = Prepare(raw, D(2030, 6, 20));
  for (double y0 : {-0.05, 0.0, 0.04, 0.25, 3.0}) ExpectRoundTrip(setup, y0, "50y monthly");
}

// ---------------------------------------------------------------- Unbracketed
TEST(YieldSolver, PriceAboveAnyAchievableIsUnbracketed) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  for (const auto& s : {setup, Prepare(Zero(), D(2022, 5, 20))}) {
    const auto r = yubi::solve_yield(s, 1e300, PriceKind::Dirty);
    EXPECT_EQ(r.status, SolverStatus::Unbracketed);
    EXPECT_TRUE(std::isnan(r.yield));  // never a plausible number on failure
    EXPECT_EQ(r.iterations, 0);
    EXPECT_GT(r.expansions, 0);
    EXPECT_FALSE(r.message.empty());
  }
}

TEST(YieldSolver, PriceBelowAnyAchievableIsUnbracketed) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  for (const auto& s : {setup, Prepare(Zero(), D(2022, 5, 20))}) {
    const auto r = yubi::solve_yield(s, 1e-300, PriceKind::Dirty);
    EXPECT_EQ(r.status, SolverStatus::Unbracketed);
    EXPECT_TRUE(std::isnan(r.yield));
    EXPECT_EQ(r.iterations, 0);
    EXPECT_GT(r.expansions, 0);
    EXPECT_FALSE(r.message.empty());
  }
}

TEST(YieldSolver, UnbracketedIsALimitOfTheSearchNotOfTheMath) {
  // Coupon-date settlement: dirty(y) >= 2.5/(1 + y/2) since the first flow has k + w = 1.
  // Target 1e-3 needs y ~ 5000, above the default cap of 1000 -> Unbracketed; raising the cap
  // finds it. Checks the options really control the bracket.
  const auto setup = Prepare(Fixed(0.05), D(2023, 1, 15));
  EXPECT_EQ(yubi::solve_yield(setup, 1e-3, PriceKind::Dirty).status, SolverStatus::Unbracketed);
  SolverOptions wide;
  wide.max_upper_yield = 1e6;
  const auto r = yubi::solve_yield(setup, 1e-3, PriceKind::Dirty, wide);
  ASSERT_EQ(r.status, SolverStatus::Converged) << r.message;
  EXPECT_GT(r.yield, 1000.0);
  EXPECT_NEAR(PriceOf(setup, r.yield).dirty, 1e-3, 1e-3 * 1e-9);
}

// ---------------------------------------------------------------- MaxIterations
TEST(YieldSolver, TinyIterationCapGivesMaxIterations) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, 0.0731);
  SolverOptions tight;
  tight.max_iterations = 3;
  const auto r = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty, tight);
  EXPECT_EQ(r.status, SolverStatus::MaxIterations);
  EXPECT_EQ(r.iterations, 3);
  EXPECT_TRUE(std::isnan(r.yield));       // no best-guess leaks out
  EXPECT_TRUE(std::isfinite(r.residual));  // residual of the last evaluation is reported
  EXPECT_GT(std::fabs(r.residual), 1e-12 * p.dirty);
  EXPECT_FALSE(r.message.empty());
  // The same input converges with the default cap, so the cap caused the failure.
  EXPECT_EQ(yubi::solve_yield(setup, p.dirty, PriceKind::Dirty).status, SolverStatus::Converged);
  SolverOptions one;
  one.max_iterations = 1;
  EXPECT_EQ(yubi::solve_yield(setup, p.dirty, PriceKind::Dirty, one).status, SolverStatus::MaxIterations);
}

// ---------------------------------------------------------------- tolerances
TEST(YieldSolver, YieldToleranceAloneStopsTheSearch) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, 0.0731);
  SolverOptions o;
  o.price_tolerance = 1e-300;  // unreachable: only the yield criterion can stop it
  o.yield_tolerance = 1e-8;
  const auto r = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty, o);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_NEAR(r.yield, 0.0731, 1e-8);
  EXPECT_LT(r.iterations, 40);  // loose yield tolerance needs far fewer steps than 1e-14
}

TEST(YieldSolver, PriceToleranceAloneStopsTheSearch) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto p = PriceOf(setup, 0.0731);
  SolverOptions o;
  o.yield_tolerance = 1e-300;  // unreachable (width cannot go below spacing)
  o.price_tolerance = 1e-6;
  const auto r = yubi::solve_yield(setup, p.dirty, PriceKind::Dirty, o);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_LE(std::fabs(r.residual), 1e-6 * p.dirty);
  EXPECT_NEAR(r.yield, 0.0731, 1e-5);
}

TEST(YieldSolver, DefaultSolveNeedsFewIterations) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto r = yubi::solve_yield(setup, PriceOf(setup, 0.0731).dirty, PriceKind::Dirty);
  ASSERT_EQ(r.status, SolverStatus::Converged);
  EXPECT_LE(r.iterations, 60);  // bracket width ~3 -> ~1e-14 is ~48 halvings
}

// ---------------------------------------------------------------- InvalidInput
TEST(YieldSolver, InvalidPriceIsInvalidInput) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  for (double bad : {0.0, -0.0, -1.0, -100.0, kNaN, kInf, -kInf}) {
    for (PriceKind kind : {PriceKind::Clean, PriceKind::Dirty}) {
      const auto r = yubi::solve_yield(setup, bad, kind);
      EXPECT_EQ(r.status, SolverStatus::InvalidInput) << bad;
      EXPECT_TRUE(std::isnan(r.yield));
      EXPECT_EQ(r.iterations, 0);
      EXPECT_FALSE(r.message.empty());
    }
  }
}

TEST(YieldSolver, InvalidOptionsAreInvalidInput) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const auto expect_invalid = [&](SolverOptions o, const char* what) {
    const auto r = yubi::solve_yield(setup, 100.0, PriceKind::Dirty, o);
    EXPECT_EQ(r.status, SolverStatus::InvalidInput) << what;
    EXPECT_TRUE(std::isnan(r.yield)) << what;
  };
  SolverOptions o;
  o = SolverOptions{}; o.price_tolerance = 0.0; expect_invalid(o, "price_tolerance 0");
  o = SolverOptions{}; o.price_tolerance = kNaN; expect_invalid(o, "price_tolerance NaN");
  o = SolverOptions{}; o.price_tolerance = -1e-9; expect_invalid(o, "price_tolerance < 0");
  o = SolverOptions{}; o.yield_tolerance = 0.0; expect_invalid(o, "yield_tolerance 0");
  o = SolverOptions{}; o.yield_tolerance = kInf; expect_invalid(o, "yield_tolerance inf");
  o = SolverOptions{}; o.max_iterations = 0; expect_invalid(o, "max_iterations 0");
  o = SolverOptions{}; o.max_iterations = -5; expect_invalid(o, "max_iterations < 0");
  o = SolverOptions{}; o.lower_fraction = 0.0; expect_invalid(o, "lower_fraction 0");
  o = SolverOptions{}; o.lower_fraction = 1.0; expect_invalid(o, "lower_fraction 1");
  o = SolverOptions{}; o.lower_fraction = 1.5; expect_invalid(o, "lower_fraction > 1");
  o = SolverOptions{}; o.initial_upper_yield = kNaN; expect_invalid(o, "upper NaN");
  o = SolverOptions{}; o.initial_upper_yield = -5.0; expect_invalid(o, "upper below lower");
  o = SolverOptions{}; o.max_upper_yield = 0.5; expect_invalid(o, "cap below initial upper");
  o = SolverOptions{}; o.max_upper_yield = kInf; expect_invalid(o, "cap inf");
  o = SolverOptions{}; o.min_discount_base = 0.0; expect_invalid(o, "min base 0");
  o = SolverOptions{}; o.min_discount_base = 0.5; expect_invalid(o, "min base above 1 - fraction");
}

TEST(YieldSolver, InvalidKindAndSetupAreInvalidInput) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  EXPECT_EQ(yubi::solve_yield(setup, 100.0, static_cast<PriceKind>(9)).status, SolverStatus::InvalidInput);
  yubi::PricingSetup blank;  // frequency 0, no flows
  EXPECT_EQ(yubi::solve_yield(blank, 100.0, PriceKind::Dirty).status, SolverStatus::InvalidInput);
  yubi::PricingSetup no_flows = setup;
  no_flows.flows.clear();
  EXPECT_EQ(yubi::solve_yield(no_flows, 100.0, PriceKind::Dirty).status, SolverStatus::InvalidInput);
  yubi::PricingSetup bad_w = setup;
  bad_w.w = 1.5;
  EXPECT_EQ(yubi::solve_yield(bad_w, 100.0, PriceKind::Dirty).status, SolverStatus::InvalidInput);
}

// ---------------------------------------------------------------- misc
TEST(YieldSolver, DeterministicBitIdenticalResults) {
  const auto setup = Prepare(Fixed(0.05), D(2022, 5, 20));
  const double price = PriceOf(setup, 0.0731).clean;
  const auto a = yubi::solve_yield(setup, price, PriceKind::Clean);
  const auto b = yubi::solve_yield(setup, price, PriceKind::Clean);
  EXPECT_EQ(a.status, b.status);
  EXPECT_EQ(a.iterations, b.iterations);
  EXPECT_EQ(a.expansions, b.expansions);
  EXPECT_EQ(std::memcmp(&a.yield, &b.yield, sizeof(double)), 0);
  EXPECT_EQ(std::memcmp(&a.residual, &b.residual, sizeof(double)), 0);
}

TEST(YieldSolver, StatusNames) {
  EXPECT_STREQ(yubi::to_string(SolverStatus::Converged), "Converged");
  EXPECT_STREQ(yubi::to_string(SolverStatus::InvalidInput), "InvalidInput");
  EXPECT_STREQ(yubi::to_string(SolverStatus::Unbracketed), "Unbracketed");
  EXPECT_STREQ(yubi::to_string(SolverStatus::MaxIterations), "MaxIterations");
  EXPECT_STREQ(yubi::to_string(SolverStatus::NumericalFailure), "NumericalFailure");
}
