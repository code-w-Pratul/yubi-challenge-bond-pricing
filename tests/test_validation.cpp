// Invalid-input matrix tests. Each row of the matrix in validation.hpp has a case here.
#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "test_util.hpp"

using yubi::BondKind;
using yubi::DayCount;
using yubi::ErrorCode;
using yubi::RawBondTerms;
namespace v = yubi::validation;

namespace {
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

void ExpectRejected(const RawBondTerms& raw, ErrorCode code, const char* what) {
  auto r = v::make_bond(raw);
  ASSERT_FALSE(r.ok()) << what << ": was accepted";
  EXPECT_EQ(r.error().code, code) << what << ": " << r.error().message;
  EXPECT_FALSE(r.error().message.empty()) << what;
}
}  // namespace

TEST(BondValidation, AcceptsValidFixedBullet) {
  auto r = v::make_bond(ValidRaw());
  ASSERT_TRUE(r.ok());
  const auto& b = r.value();
  EXPECT_EQ(b.kind(), BondKind::FixedBullet);
  EXPECT_NEAR(b.face_value(), 100.0, 1e-12);
  EXPECT_NEAR(b.coupon_rate(), 0.05, 1e-15);
  EXPECT_EQ(b.frequency(), 2);
  EXPECT_EQ(b.issue(), D(2020, 1, 15));
  EXPECT_EQ(b.maturity(), D(2025, 1, 15));
  EXPECT_EQ(b.day_count(), DayCount::Thirty360US);
  EXPECT_EQ(b.currency(), "USD");
  EXPECT_NEAR(b.coupon_per_period(), 2.5, 1e-15);  // 100 * 0.05 / 2
}

TEST(BondValidation, AcceptsAllFrequenciesAndDayCounts) {
  for (int f : {1, 2, 4, 12}) {
    auto raw = ValidRaw();
    raw.frequency = f;
    EXPECT_TRUE(v::make_bond(raw).ok()) << f;
  }
  for (DayCount c : {DayCount::Act365F, DayCount::Act360, DayCount::ActActIsda,
                     DayCount::Thirty360US, DayCount::Thirty360E}) {
    auto raw = ValidRaw();
    raw.day_count = c;
    EXPECT_TRUE(v::make_bond(raw).ok());
  }
}

TEST(BondValidation, AcceptsZeroCouponAndZeroRateFixed) {
  auto z = ValidRaw();
  z.kind = BondKind::ZeroCoupon;
  z.coupon_rate = 0.0;
  EXPECT_TRUE(v::make_bond(z).ok());
  auto f = ValidRaw();
  f.coupon_rate = 0.0;  // documented: allowed for FixedBullet
  EXPECT_TRUE(v::make_bond(f).ok());
}

TEST(BondValidation, RejectsNonFiniteNumbers) {
  for (double bad : {kNaN, kInf, -kInf}) {
    auto a = ValidRaw();
    a.face_value = bad;
    ExpectRejected(a, ErrorCode::NonFinite, "face non-finite");
    auto b = ValidRaw();
    b.coupon_rate = bad;
    ExpectRejected(b, ErrorCode::NonFinite, "coupon non-finite");
  }
}

TEST(BondValidation, RejectsBadFaceValue) {
  for (double bad : {0.0, -0.0, -1.0, -100.0, -1e-300}) {
    auto raw = ValidRaw();
    raw.face_value = bad;
    ExpectRejected(raw, ErrorCode::InvalidFaceValue, "face <= 0");
  }
}

TEST(BondValidation, RejectsNegativeCoupon) {
  for (double bad : {-1e-12, -0.05, -1.0}) {
    auto raw = ValidRaw();
    raw.coupon_rate = bad;
    ExpectRejected(raw, ErrorCode::InvalidCouponRate, "negative coupon");
  }
}

TEST(BondValidation, RejectsBadFrequency) {
  for (int bad : {-1, 0, 3, 5, 6, 7, 8, 11, 13, 24, 52, 365}) {
    auto raw = ValidRaw();
    raw.frequency = bad;
    ExpectRejected(raw, ErrorCode::InvalidFrequency, "frequency");
  }
}

TEST(BondValidation, RejectsInvalidDates) {
  const yubi::CivilDate bad[] = {{2023, 2, 29}, {2024, 2, 30}, {2024, 4, 31}, {2024, 13, 1},
                                 {2024, 0, 1},  {2024, 1, 0},  {2024, 1, 32}, {0, 1, 1},
                                 {10000, 1, 1}, {-1, 6, 1}};
  for (const auto& c : bad) {
    auto a = ValidRaw();
    a.issue = c;
    ExpectRejected(a, ErrorCode::InvalidDate, "issue date");
    auto b = ValidRaw();
    b.maturity = c;
    ExpectRejected(b, ErrorCode::InvalidDate, "maturity date");
  }
  // Default-constructed (zeroed) dates, e.g. a missing field upstream.
  RawBondTerms blank = ValidRaw();
  blank.issue = {0, 0, 0};
  ExpectRejected(blank, ErrorCode::InvalidDate, "zeroed issue");
}

TEST(BondValidation, RejectsMaturityNotAfterIssue) {
  auto same = ValidRaw();
  same.maturity = same.issue;
  ExpectRejected(same, ErrorCode::InvalidDateOrder, "maturity == issue");
  auto before = ValidRaw();
  before.maturity = {2019, 12, 31};
  ExpectRejected(before, ErrorCode::InvalidDateOrder, "maturity < issue");
  auto next_day = ValidRaw();
  next_day.maturity = {2020, 1, 16};
  EXPECT_TRUE(v::make_bond(next_day).ok());  // validation does not check the grid; schedule does
}

TEST(BondValidation, RejectsBadCurrency) {
  for (const char* bad : {"", "TOOLONGCUR", "US D", "US$", "\xC3\x9CSD", "U-D", " "}) {
    auto raw = ValidRaw();
    raw.currency = bad;
    ExpectRejected(raw, ErrorCode::InvalidCurrency, "currency");
  }
}

TEST(BondValidation, RejectsZeroCouponWithCouponRate) {
  auto raw = ValidRaw();
  raw.kind = BondKind::ZeroCoupon;  // coupon_rate stays 0.05
  ExpectRejected(raw, ErrorCode::InconsistentBondType, "zero-coupon with coupon");
}

TEST(BondValidation, RejectsUnknownEnumValues) {
  auto k = ValidRaw();
  k.kind = static_cast<BondKind>(7);
  ExpectRejected(k, ErrorCode::InvalidInput, "bond kind");
  auto c = ValidRaw();
  c.day_count = static_cast<DayCount>(99);
  ExpectRejected(c, ErrorCode::InvalidInput, "day count");
}

TEST(BondValidation, FirstViolationInDocumentedOrderIsReported) {
  auto raw = ValidRaw();
  raw.face_value = kNaN;
  raw.frequency = 3;
  ExpectRejected(raw, ErrorCode::NonFinite, "non-finite before frequency");
  raw.face_value = -5.0;
  ExpectRejected(raw, ErrorCode::InvalidFaceValue, "face before frequency");
}

// ---------------------------------------------------------------- settlement
TEST(SettlementValidation, AcceptsIssueThroughDayBeforeMaturity) {
  const auto bond = MakeBond(ValidRaw());
  auto on_issue = v::validate_settlement(bond, {2020, 1, 15});
  ASSERT_TRUE(on_issue.ok());
  EXPECT_EQ(on_issue.value(), D(2020, 1, 15));
  EXPECT_TRUE(v::validate_settlement(bond, {2024, 1, 14}).ok());
  EXPECT_TRUE(v::validate_settlement(bond, {2025, 1, 14}).ok());
}

TEST(SettlementValidation, RejectsInvalidBeforeIssueAndMatured) {
  const auto bond = MakeBond(ValidRaw());
  EXPECT_EQ(v::validate_settlement(bond, {2023, 2, 29}).error().code, ErrorCode::InvalidDate);
  EXPECT_EQ(v::validate_settlement(bond, {2024, 0, 1}).error().code, ErrorCode::InvalidDate);
  EXPECT_EQ(v::validate_settlement(bond, {2020, 1, 14}).error().code, ErrorCode::SettlementBeforeIssue);
  EXPECT_EQ(v::validate_settlement(bond, {2025, 1, 15}).error().code, ErrorCode::MaturedBond);  // on maturity
  EXPECT_EQ(v::validate_settlement(bond, {2025, 1, 16}).error().code, ErrorCode::MaturedBond);
  EXPECT_EQ(v::validate_settlement(bond, {2030, 6, 1}).error().code, ErrorCode::MaturedBond);
}

// ---------------------------------------------------------------- price and yield
TEST(PriceValidation, MatrixAndPassThrough) {
  EXPECT_EQ(v::validate_price(kNaN).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(v::validate_price(kInf).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(v::validate_price(-kInf).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(v::validate_price(0.0).error().code, ErrorCode::InvalidPrice);
  EXPECT_EQ(v::validate_price(-0.0).error().code, ErrorCode::InvalidPrice);
  EXPECT_EQ(v::validate_price(-1e-9).error().code, ErrorCode::InvalidPrice);
  EXPECT_EQ(v::validate_price(-99.5).error().code, ErrorCode::InvalidPrice);
  auto ok = v::validate_price(99.5);
  ASSERT_TRUE(ok.ok());
  EXPECT_NEAR(ok.value(), 99.5, 1e-12);  // pass-through, no rounding
  EXPECT_TRUE(v::validate_price(1e-300).ok());
}

TEST(YieldValidation, MatrixAndPassThrough) {
  EXPECT_EQ(v::validate_yield(kNaN, 2).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(v::validate_yield(kInf, 2).error().code, ErrorCode::NonFinite);
  EXPECT_EQ(v::validate_yield(-kInf, 2).error().code, ErrorCode::NonFinite);
  // 1 + y/m <= 0  <=>  y <= -m
  EXPECT_EQ(v::validate_yield(-2.0, 2).error().code, ErrorCode::InvalidYield);   // 1 + y/m = 0
  EXPECT_EQ(v::validate_yield(-2.5, 2).error().code, ErrorCode::InvalidYield);
  EXPECT_EQ(v::validate_yield(-1.0, 1).error().code, ErrorCode::InvalidYield);
  EXPECT_EQ(v::validate_yield(-12.0, 12).error().code, ErrorCode::InvalidYield);
  EXPECT_EQ(v::validate_yield(0.05, 3).error().code, ErrorCode::InvalidFrequency);
  for (double y : {0.0, 0.05, -0.02, -1.9, 10.0}) {
    auto r = v::validate_yield(y, 2);
    ASSERT_TRUE(r.ok()) << y;
    EXPECT_NEAR(r.value(), y, 1e-12);
  }
}
