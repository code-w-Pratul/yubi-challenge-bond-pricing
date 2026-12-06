// Google Benchmark workloads for YubiBond Engine.
//
// WORKLOADS (exactly what is inside the timed loop)
//   1. PricingOnly           one 5y semiannual bond, settled 2 months after issue (mid-period),
//                            so all 10 coupon periods are still ahead (10 future cash flows).
//                            Timed: price_from_yield(prepared setup, y).
//                            NOT timed: bond validation, schedule, cash flows, day counts.
//   2. WithScheduleGeneration  the same bond.
//                            Timed: generate_schedule + prepare_pricing (locate period, cash-flow
//                            generation, day counts, w) + price_from_yield.
//                            NOT timed: bond validation (make_bond), JSON.
//   3. Batch                 1,000 representative bonds (deterministic mix, see MakeMixedCases).
//                            Timed: workload 2's path for every bond, in sequence, single thread.
//   4. LongMaturityStress    100 monthly bonds with 40-99 year tenors (480-1,188 periods).
//                            Timed: workload 2's path for every bond, in sequence, single thread.
//
// All inputs are generated deterministically (fixed LCG seed, no wall-clock, no std::random_device)
// so every run prices the same bonds. Every case is priced once BEFORE timing and the program
// exits non-zero if any case fails, so a timed loop never measures an error path by accident.
// Single-threaded by design (concurrency is out of scope).
#include <benchmark/benchmark.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#include "yubi/domain/bond.hpp"
#include "yubi/domain/date.hpp"
#include "yubi/pricing/pricing.hpp"
#include "yubi/schedule/schedule.hpp"
#include "yubi/validation/validation.hpp"

namespace {

using yubi::Bond;
using yubi::Date;

struct Case {
  Bond bond;
  Date settlement;
  double yield;
};

// Deterministic 64-bit LCG (Knuth MMIX constants). Same sequence on every platform.
class Lcg {
 public:
  explicit Lcg(std::uint64_t seed) : state_(seed) {}
  std::uint32_t next() {
    state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast<std::uint32_t>(state_ >> 33);
  }
  std::uint32_t below(std::uint32_t n) { return next() % n; }

 private:
  std::uint64_t state_;
};

[[noreturn]] void Die(const char* what) {
  std::fprintf(stderr, "benchmark setup error: %s\n", what);
  std::exit(1);
}

Date MustDate(int y, int m, int d) {
  auto r = Date::create(y, m, d);
  if (!r.ok()) Die("invalid generated date");
  return r.value();
}

constexpr yubi::DayCount kDayCounts[5] = {yubi::DayCount::Act365F, yubi::DayCount::Act360,
                                          yubi::DayCount::ActActIsda, yubi::DayCount::Thirty360US,
                                          yubi::DayCount::Thirty360E};
constexpr int kFrequencies[4] = {1, 2, 4, 12};

// Builds one validated bond whose issue date is on the regular grid: maturity day <= 28 and the
// issue date is `tenor_years` earlier on the same month/day, so no end-of-month or stub issue arises.
Case MakeCase(Lcg& rng, int issue_year, int tenor_years, int frequency, bool zero_coupon,
              yubi::DayCount day_count) {
  const int month = 1 + static_cast<int>(rng.below(12));
  const int day = 1 + static_cast<int>(rng.below(28));
  yubi::RawBondTerms raw;
  raw.kind = zero_coupon ? yubi::BondKind::ZeroCoupon : yubi::BondKind::FixedBullet;
  raw.face_value = (rng.below(2) == 0) ? 100.0 : 1000.0;
  raw.coupon_rate = zero_coupon ? 0.0 : 0.01 + 0.001 * static_cast<double>(rng.below(90));
  raw.frequency = frequency;
  raw.issue = {issue_year, month, day};
  raw.maturity = {issue_year + tenor_years, month, day};
  raw.day_count = day_count;
  raw.currency = "USD";
  auto bond = yubi::validation::make_bond(raw);
  if (!bond.ok()) Die("generated bond failed validation");

  const std::int64_t first = bond.value().issue().days_since_epoch();
  const std::int64_t last = bond.value().maturity().days_since_epoch();
  const std::int64_t offset = static_cast<std::int64_t>(rng.below(static_cast<std::uint32_t>(last - first)));
  auto settlement = Date::from_days_since_epoch(first + offset);  // issue <= settlement < maturity
  if (!settlement.ok()) Die("generated settlement out of range");
  const double yield = 0.02 + 0.0005 * static_cast<double>(rng.below(200));  // 2.00% .. 11.95%
  return Case{bond.value(), settlement.value(), yield};
}

// Representative mix: tenors 2-30y, all four frequencies, all five day counts, 10% zero-coupon.
std::vector<Case> MakeMixedCases(std::size_t n) {
  constexpr int kTenors[8] = {2, 3, 5, 7, 10, 15, 20, 30};
  Lcg rng(12345);
  std::vector<Case> cases;
  cases.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    cases.push_back(MakeCase(rng, 2010 + static_cast<int>(rng.below(20)), kTenors[rng.below(8)],
                             kFrequencies[rng.below(4)], /*zero_coupon=*/i % 10 == 9,
                             kDayCounts[rng.below(5)]));
  }
  return cases;
}

// Stress: monthly bonds, tenors 40..99 years (480..1,188 periods), cycling day counts.
std::vector<Case> MakeLongCases(std::size_t n) {
  Lcg rng(987654321);
  std::vector<Case> cases;
  cases.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    cases.push_back(MakeCase(rng, 2000 + static_cast<int>(rng.below(20)), 40 + static_cast<int>(i % 60),
                             /*frequency=*/12, /*zero_coupon=*/false, kDayCounts[i % 5]));
  }
  return cases;
}

// The path measured by workloads 2-4. Returns NaN on any failure.
double PriceFull(const Case& c) {
  auto schedule = yubi::generate_schedule(c.bond.issue(), c.bond.maturity(), c.bond.frequency());
  if (!schedule.ok()) return std::numeric_limits<double>::quiet_NaN();
  auto setup = yubi::prepare_pricing(c.bond, schedule.value(), c.settlement);
  if (!setup.ok()) return std::numeric_limits<double>::quiet_NaN();
  auto price = yubi::price_from_yield(setup.value(), c.yield);
  if (!price.ok()) return std::numeric_limits<double>::quiet_NaN();
  return price.value().dirty;
}

// Checks every case once, outside any timed region; returns the average number of coupon periods.
double VerifyCases(const std::vector<Case>& cases) {
  double periods = 0.0;
  for (const Case& c : cases) {
    if (!std::isfinite(PriceFull(c))) Die("a benchmark case failed to price");
    auto s = yubi::generate_schedule(c.bond.issue(), c.bond.maturity(), c.bond.frequency());
    periods += static_cast<double>(s.value().dates.size() - 1);
  }
  return periods / static_cast<double>(cases.size());
}

// 5% semiannual, 5 years (2020-01-15 .. 2025-01-15), 30/360 US, settlement 2020-03-15 (mid-period,
// w = 2/3), so all 10 coupon dates remain ahead.
Case MakeReferenceCase() {
  yubi::RawBondTerms raw;
  raw.kind = yubi::BondKind::FixedBullet;
  raw.face_value = 100.0;
  raw.coupon_rate = 0.05;
  raw.frequency = 2;
  raw.issue = {2020, 1, 15};
  raw.maturity = {2025, 1, 15};
  raw.day_count = yubi::DayCount::Thirty360US;
  raw.currency = "USD";
  auto bond = yubi::validation::make_bond(raw);
  if (!bond.ok()) Die("reference bond failed validation");
  return Case{bond.value(), MustDate(2020, 3, 15), 0.0625};
}

void BM_PricingOnly(benchmark::State& state) {
  const Case c = MakeReferenceCase();
  auto schedule = yubi::generate_schedule(c.bond.issue(), c.bond.maturity(), c.bond.frequency());
  auto setup = yubi::prepare_pricing(c.bond, schedule.value(), c.settlement);
  if (!setup.ok()) Die("reference setup failed");
  double y = c.yield;
  for (auto _ : state) {
    benchmark::DoNotOptimize(y);  // keeps the compiler from hoisting the (pure) call out of the loop
    auto price = yubi::price_from_yield(setup.value(), y);
    if (!price.ok()) {
      state.SkipWithError("pricing failed");
      break;
    }
    double dirty = price.value().dirty;
    benchmark::DoNotOptimize(dirty);
  }
  state.counters["cash_flows"] = static_cast<double>(setup.value().flows.size());
  state.counters["coupon_periods"] = static_cast<double>(schedule.value().dates.size() - 1);
}

void BM_WithScheduleGeneration(benchmark::State& state) {
  const Case c = MakeReferenceCase();
  if (!std::isfinite(PriceFull(c))) Die("reference case failed");
  {
    auto schedule = yubi::generate_schedule(c.bond.issue(), c.bond.maturity(), c.bond.frequency());
    auto setup = yubi::prepare_pricing(c.bond, schedule.value(), c.settlement);
    state.counters["cash_flows"] = static_cast<double>(setup.value().flows.size());
    state.counters["coupon_periods"] = static_cast<double>(schedule.value().dates.size() - 1);
  }
  for (auto _ : state) {
    double dirty = PriceFull(c);
    if (std::isnan(dirty)) {
      state.SkipWithError("pricing failed");
      break;
    }
    benchmark::DoNotOptimize(dirty);
  }
}

void RunBatch(benchmark::State& state, const std::vector<Case>& cases, double avg_periods) {
  for (auto _ : state) {
    double sum = 0.0;
    for (const Case& c : cases) sum += PriceFull(c);
    if (std::isnan(sum)) {
      state.SkipWithError("pricing failed");
      break;
    }
    benchmark::DoNotOptimize(sum);
  }
  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(cases.size()));
  state.counters["bonds"] = static_cast<double>(cases.size());
  state.counters["avg_periods"] = avg_periods;
}

void BM_Batch(benchmark::State& state) {
  static const std::vector<Case> cases = MakeMixedCases(1000);
  static const double avg_periods = VerifyCases(cases);
  RunBatch(state, cases, avg_periods);
}

void BM_LongMaturityStress(benchmark::State& state) {
  static const std::vector<Case> cases = MakeLongCases(100);
  static const double avg_periods = VerifyCases(cases);
  RunBatch(state, cases, avg_periods);
}

}  // namespace

BENCHMARK(BM_PricingOnly)->Name("1_PricingOnly");
BENCHMARK(BM_WithScheduleGeneration)->Name("2_WithScheduleGeneration");
BENCHMARK(BM_Batch)->Name("3_Batch_1000_bonds");
BENCHMARK(BM_LongMaturityStress)->Name("4_LongMaturityStress_100_bonds");

BENCHMARK_MAIN();
