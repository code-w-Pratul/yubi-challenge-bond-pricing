// Feeds the INDEPENDENT Python prices (tests/data/pricing_reference.csv) back into
// the solver and expects the yield used to generate them. No C++ pricing is involved
// in producing the input prices, so this is not the implementation grading itself.
//
// Tolerance: |solved - reference yield| <= 1e-9. Reference prices are printed with 15
// decimals (relative error <= ~1e-15 at prices >= 1); the solver stops at relative price
// error 1e-12, which maps to a yield error of ~1e-12 or smaller.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "test_util.hpp"
#include "yubi/yield_solver/yield_solver.hpp"

namespace {
yubi::DayCount ParseDc(const std::string& s) {
  if (s == "ACT365F") return yubi::DayCount::Act365F;
  if (s == "ACT360") return yubi::DayCount::Act360;
  if (s == "ACTACTISDA") return yubi::DayCount::ActActIsda;
  if (s == "30360US") return yubi::DayCount::Thirty360US;
  return yubi::DayCount::Thirty360E;
}
}  // namespace

TEST(YieldSolverReference, RecoversYieldFromIndependentPythonPrices) {
  std::ifstream in(std::string(YUBI_TEST_DATA_DIR) + "/pricing_reference.csv");
  ASSERT_TRUE(in.is_open());
  std::string line;
  bool header = false;
  int rows = 0, solves = 0, bad = 0, skipped_nonpositive_clean = 0;
  double worst = 0.0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (!header) { header = true; continue; }
    // kind,face,rate,freq,dc,issue,maturity,settle,yield,w,dirty,accrued,clean
    const auto f = Split(line, ',');
    ASSERT_EQ(f.size(), 13u) << line;
    yubi::RawBondTerms raw = ValidRaw();
    raw.kind = f[0] == "ZERO" ? yubi::BondKind::ZeroCoupon : yubi::BondKind::FixedBullet;
    raw.face_value = std::strtod(f[1].c_str(), nullptr);
    raw.coupon_rate = std::strtod(f[2].c_str(), nullptr);
    raw.frequency = std::stoi(f[3]);
    raw.day_count = ParseDc(f[4]);
    const auto issue = ParseIso(f[5]);
    const auto maturity = ParseIso(f[6]);
    raw.issue = {issue.year(), issue.month(), issue.day()};
    raw.maturity = {maturity.year(), maturity.month(), maturity.day()};
    const auto bond = MakeBond(raw);
    auto sched = yubi::generate_schedule(bond.issue(), bond.maturity(), bond.frequency());
    ASSERT_TRUE(sched.ok()) << line;
    auto setup = yubi::prepare_pricing(bond, sched.value(), ParseIso(f[7]));
    ASSERT_TRUE(setup.ok()) << line;

    const double y_ref = std::strtod(f[8].c_str(), nullptr);
    const double dirty = std::strtod(f[10].c_str(), nullptr);
    const double clean = std::strtod(f[12].c_str(), nullptr);
    ++rows;

    const auto check = [&](double price, yubi::PriceKind kind) {
      const auto r = yubi::solve_yield(setup.value(), price, kind);
      ++solves;
      const double err = r.status == yubi::SolverStatus::Converged ? std::fabs(r.yield - y_ref) : 1.0;
      worst = std::max(worst, err);
      if (err > 1e-9 && ++bad <= 10) {
        ADD_FAILURE() << line.substr(0, 110) << " kind=" << (kind == yubi::PriceKind::Dirty ? "dirty" : "clean")
                      << " status=" << yubi::to_string(r.status) << " yield=" << r.yield;
      }
    };
    check(dirty, yubi::PriceKind::Dirty);
    if (clean > 0.0) check(clean, yubi::PriceKind::Clean); else ++skipped_nonpositive_clean;
  }
  EXPECT_EQ(bad, 0);
  EXPECT_EQ(rows, 2440) << "fixture row count changed; regenerate and update this check";
  std::printf("[  info    ] solver reference: %d rows, %d solves, %d skipped (clean <= 0), worst |dy| %.3e\n",
              rows, solves, skipped_nonpositive_clean, worst);
}
