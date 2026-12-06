// yubi/domain/bond.hpp
//
// CONTRACT
//   Bond is an immutable, VALIDATED term sheet for a fixed-rate bullet bond or
//   a zero-coupon bond. A Bond can only be produced by validation::make_bond
//   (the constructor is private), so holding a Bond proves all of:
//     - face value finite and > 0
//     - coupon rate finite and >= 0, as a DECIMAL (0.05 means 5%)
//     - frequency in {1, 2, 4, 12}
//     - issue and maturity are real calendar dates and maturity > issue
//     - currency label non-empty, <= 8 chars, ASCII letters/digits (label only;
//       no FX, no currency list is checked)
//     - ZeroCoupon bonds have coupon rate exactly 0
//   FixedBullet with coupon rate 0 is allowed (it produces zero-valued coupon
//   flows). Use ZeroCoupon for a bond that pays no coupons.
//
//   Frequency means coupons per year for FixedBullet, and the compounding
//   frequency / notional period grid for ZeroCoupon.
//
//   RawBondTerms is the unvalidated input (what the io layer fills in). Dates
//   are raw year/month/day so that invalid dates reach validation and are
//   rejected there with ErrorCode::InvalidDate.
//
//   Layering note: domain depends on conventions/day_count.hpp only for the
//   DayCount enum.
#pragma once

#include <string>
#include <utility>

#include "yubi/conventions/day_count.hpp"
#include "yubi/domain/date.hpp"

namespace yubi {

enum class BondKind { FixedBullet, ZeroCoupon };

struct RawBondTerms {
  BondKind kind = BondKind::FixedBullet;
  double face_value = 0.0;
  double coupon_rate = 0.0;  // decimal, 0.05 = 5%
  int frequency = 0;
  CivilDate issue{0, 0, 0};
  CivilDate maturity{0, 0, 0};
  DayCount day_count = DayCount::Thirty360US;
  std::string currency;
};

class BondFactory;  // defined in src/validation/validation.cpp

class Bond {
 public:
  BondKind kind() const { return kind_; }
  double face_value() const { return face_value_; }
  double coupon_rate() const { return coupon_rate_; }
  int frequency() const { return frequency_; }
  const Date& issue() const { return issue_; }
  const Date& maturity() const { return maturity_; }
  DayCount day_count() const { return day_count_; }
  const std::string& currency() const { return currency_; }

  // Coupon paid per regular period: face * rate / frequency (0 for ZeroCoupon).
  double coupon_per_period() const { return face_value_ * coupon_rate_ / frequency_; }

 private:
  friend class BondFactory;
  Bond(BondKind kind, double face, double rate, int frequency, Date issue, Date maturity,
       DayCount day_count, std::string currency)
      : kind_(kind),
        face_value_(face),
        coupon_rate_(rate),
        frequency_(frequency),
        issue_(issue),
        maturity_(maturity),
        day_count_(day_count),
        currency_(std::move(currency)) {}

  BondKind kind_;
  double face_value_;
  double coupon_rate_;
  int frequency_;
  Date issue_;
  Date maturity_;
  DayCount day_count_;
  std::string currency_;
};

}  // namespace yubi
