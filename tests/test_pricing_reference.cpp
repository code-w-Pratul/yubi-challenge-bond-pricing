// Cross-check of the pricer against tests/data/pricing_reference.csv, produced by
// the independent Python pricer (Fraction dates/day counts, 40-digit Decimal power).
//
// Tolerance per value: |C++ - ref| <= 1e-11 * max(1, |ref|). Prices reach ~2.6e5
// (face 250000), so that is up to ~2.6e-6 absolute; double pow/sum error is ~1e-15
// relative, leaving ~4 orders of margin. A wrong exponent, day count or missing flow
// changes a price by >= 1e-4 relative. The worst relative difference is printed.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "test_util.hpp"
#include "yubi/pricing/pricing.hpp"

namespace {
constexpr double kRelTol = 1e-11;

yubi::DayCount ParseDc(const std::string& s) {
  if (s == "ACT365F") return yubi::DayCount::Act365F;
  if (s == "ACT360") return yubi::DayCount::Act360;
  if (s == "ACTACTISDA") return yubi::DayCount::ActActIsda;
  if (s == "30360US") return yubi::DayCount::Thirty360US;
  return yubi::DayCount::Thirty360E;  // "30E360"; fixtures only contain these five names
}

double RelDiff(double got, double want) { return std::fabs(got - want) / std::max(1.0, std::fabs(want)); }
}  // namespace

TEST(PricingReference, MatchesIndependentPythonPricer) {
  std::ifstream in(std::string(YUBI_TEST_DATA_DIR) + "/pricing_reference.csv");
  ASSERT_TRUE(in.is_open());
  std::string line;
  bool header = false;
  int rows = 0, bad = 0;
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
    auto price = yubi::price_from_yield(setup.value(), std::strtod(f[8].c_str(), nullptr));
    ASSERT_TRUE(price.ok()) << line;

    const double d_w = RelDiff(price.value().w, std::strtod(f[9].c_str(), nullptr));
    const double d_dirty = RelDiff(price.value().dirty, std::strtod(f[10].c_str(), nullptr));
    const double d_acc = RelDiff(price.value().accrued, std::strtod(f[11].c_str(), nullptr));
    const double d_clean = RelDiff(price.value().clean, std::strtod(f[12].c_str(), nullptr));
    const double row_worst = std::max(std::max(d_w, d_dirty), std::max(d_acc, d_clean));
    worst = std::max(worst, row_worst);
    if (row_worst > kRelTol && ++bad <= 10) {
      ADD_FAILURE() << line.substr(0, 110) << " -> w " << d_w << " dirty " << d_dirty << " accrued "
                    << d_acc << " clean " << d_clean;
    }
    ++rows;
  }
  EXPECT_EQ(bad, 0);
  EXPECT_EQ(rows, 2440) << "fixture row count changed; regenerate and update this check";
  std::printf("[  info    ] pricing reference: %d rows, worst relative difference %.3e\n", rows, worst);
}
