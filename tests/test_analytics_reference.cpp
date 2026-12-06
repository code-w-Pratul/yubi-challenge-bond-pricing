// Cross-check of duration/convexity against tests/data/analytics_reference.csv, produced by
// the independent Python implementation (Fraction w, 40-digit Decimal powers).
//
// Tolerance: relative 1e-11 per value (|C++ - ref| <= 1e-11 * max(1, |ref|)). Each value is a
// ratio of sums of <= 25 pow() terms, ~1e-15 relative error in double; a wrong exponent, tau, or
// missing flow changes a value by >= 1e-4. The worst relative difference is printed.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "test_util.hpp"
#include "yubi/analytics/analytics.hpp"

namespace {
yubi::DayCount ParseDc(const std::string& s) {
  if (s == "ACT365F") return yubi::DayCount::Act365F;
  if (s == "ACT360") return yubi::DayCount::Act360;
  if (s == "ACTACTISDA") return yubi::DayCount::ActActIsda;
  if (s == "30360US") return yubi::DayCount::Thirty360US;
  return yubi::DayCount::Thirty360E;
}
double RelDiff(double got, double want) { return std::fabs(got - want) / std::max(1.0, std::fabs(want)); }
}  // namespace

TEST(AnalyticsReference, MatchesIndependentPythonAnalytics) {
  std::ifstream in(std::string(YUBI_TEST_DATA_DIR) + "/analytics_reference.csv");
  ASSERT_TRUE(in.is_open());
  std::string line;
  bool header = false;
  int rows = 0, bad = 0;
  double worst = 0.0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (!header) { header = true; continue; }
    // kind,face,rate,freq,dc,issue,maturity,settle,yield,macaulay,modified,convexity
    const auto f = Split(line, ',');
    ASSERT_EQ(f.size(), 12u) << line;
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
    auto a = yubi::compute_analytics(setup.value(), std::strtod(f[8].c_str(), nullptr));
    ASSERT_TRUE(a.ok()) << line;

    const double d_mac = RelDiff(a.value().macaulay, std::strtod(f[9].c_str(), nullptr));
    const double d_mod = RelDiff(a.value().modified, std::strtod(f[10].c_str(), nullptr));
    const double d_con = RelDiff(a.value().convexity, std::strtod(f[11].c_str(), nullptr));
    const double row_worst = std::max(d_mac, std::max(d_mod, d_con));
    worst = std::max(worst, row_worst);
    if (row_worst > 1e-11 && ++bad <= 10) {
      ADD_FAILURE() << line.substr(0, 110) << " -> macaulay " << d_mac << " modified " << d_mod << " convexity " << d_con;
    }
    ++rows;
  }
  EXPECT_EQ(bad, 0);
  EXPECT_EQ(rows, 1220) << "fixture row count changed; regenerate and update this check";
  std::printf("[  info    ] analytics reference: %d rows, worst relative difference %.3e\n", rows, worst);
}
