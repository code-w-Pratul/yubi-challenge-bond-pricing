// Shared helpers for tests. Contains no financial logic.
#pragma once

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

#include "yubi/domain/bond.hpp"
#include "yubi/domain/date.hpp"
#include "yubi/validation/validation.hpp"

inline yubi::Date D(int y, int m, int d) {
  auto r = yubi::Date::create(y, m, d);
  EXPECT_TRUE(r.ok()) << y << "-" << m << "-" << d;
  return r.value();
}

// 5% semiannual fixed bullet, face 100, 5 years, 30/360 US, USD. Valid by construction.
inline yubi::RawBondTerms ValidRaw() {
  yubi::RawBondTerms r;
  r.kind = yubi::BondKind::FixedBullet;
  r.face_value = 100.0;
  r.coupon_rate = 0.05;
  r.frequency = 2;
  r.issue = {2020, 1, 15};
  r.maturity = {2025, 1, 15};
  r.day_count = yubi::DayCount::Thirty360US;
  r.currency = "USD";
  return r;
}

inline yubi::Bond MakeBond(const yubi::RawBondTerms& raw) {
  auto r = yubi::validation::make_bond(raw);
  EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
  return r.value();
}

inline std::vector<std::string> Split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::stringstream ss(s);
  std::string item;
  while (std::getline(ss, item, sep)) out.push_back(item);
  return out;
}

// "YYYY-MM-DD" -> Date (test inputs only; asserts on malformed text).
inline yubi::Date ParseIso(const std::string& s) {
  const auto p = Split(s, '-');
  EXPECT_EQ(p.size(), 3u) << s;
  return D(std::stoi(p[0]), std::stoi(p[1]), std::stoi(p[2]));
}
