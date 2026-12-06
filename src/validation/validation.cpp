#include "yubi/validation/validation.hpp"

#include <cctype>
#include <cmath>

namespace yubi {

// Sole constructor access to Bond; only make_bond uses it.
class BondFactory {
 public:
  static Bond create(const RawBondTerms& raw, Date issue, Date maturity) {
    return Bond(raw.kind, raw.face_value, raw.coupon_rate, raw.frequency, issue, maturity,
                raw.day_count, raw.currency);
  }
};

}  // namespace yubi

namespace yubi::validation {
namespace {

bool valid_frequency(int f) { return f == 1 || f == 2 || f == 4 || f == 12; }

bool valid_day_count(DayCount c) {
  switch (c) {
    case DayCount::Act365F:
    case DayCount::Act360:
    case DayCount::ActActIsda:
    case DayCount::Thirty360US:
    case DayCount::Thirty360E:
      return true;
  }
  return false;
}

bool valid_currency(const std::string& s) {
  if (s.empty() || s.size() > 8) return false;
  for (const char c : s) {
    const auto ch = static_cast<unsigned char>(c);  // explicit: isalnum needs a value in 0..255
    if (!std::isalnum(ch) || ch > 127) return false;
  }
  return true;
}

Error with_field(const Error& e, const char* field) {
  return Error{e.code, std::string(field) + ": " + e.message};
}

}  // namespace

Result<Bond> make_bond(const RawBondTerms& raw) {
  if (raw.kind != BondKind::FixedBullet && raw.kind != BondKind::ZeroCoupon) {
    return Error{ErrorCode::InvalidInput, "unknown bond kind"};
  }
  if (!valid_day_count(raw.day_count)) {
    return Error{ErrorCode::InvalidInput, "unknown day-count convention"};
  }
  if (!std::isfinite(raw.face_value)) {
    return Error{ErrorCode::NonFinite, "face value is NaN or infinite"};
  }
  if (!std::isfinite(raw.coupon_rate)) {
    return Error{ErrorCode::NonFinite, "coupon rate is NaN or infinite"};
  }
  if (raw.face_value <= 0.0) {
    return Error{ErrorCode::InvalidFaceValue, "face value must be > 0"};
  }
  if (raw.coupon_rate < 0.0) {
    return Error{ErrorCode::InvalidCouponRate, "coupon rate must be >= 0"};
  }
  if (!valid_frequency(raw.frequency)) {
    return Error{ErrorCode::InvalidFrequency,
                 "frequency " + std::to_string(raw.frequency) + " not in {1, 2, 4, 12}"};
  }
  auto issue = Date::create(raw.issue.year, raw.issue.month, raw.issue.day);
  if (!issue.ok()) return with_field(issue.error(), "issue date");
  auto maturity = Date::create(raw.maturity.year, raw.maturity.month, raw.maturity.day);
  if (!maturity.ok()) return with_field(maturity.error(), "maturity date");
  if (!(issue.value() < maturity.value())) {
    return Error{ErrorCode::InvalidDateOrder, "maturity " + to_string(maturity.value()) +
                                                  " must be after issue " + to_string(issue.value())};
  }
  if (!valid_currency(raw.currency)) {
    return Error{ErrorCode::InvalidCurrency, "currency label must be 1-8 ASCII letters/digits"};
  }
  if (raw.kind == BondKind::ZeroCoupon && raw.coupon_rate != 0.0) {
    return Error{ErrorCode::InconsistentBondType, "zero-coupon bond must have coupon rate 0"};
  }
  return BondFactory::create(raw, issue.value(), maturity.value());
}

Result<Date> validate_settlement(const Bond& bond, const CivilDate& s) {
  auto date = Date::create(s.year, s.month, s.day);
  if (!date.ok()) return with_field(date.error(), "settlement date");
  if (date.value() < bond.issue()) {
    return Error{ErrorCode::SettlementBeforeIssue, "settlement " + to_string(date.value()) +
                                                       " is before issue " + to_string(bond.issue())};
  }
  if (!(date.value() < bond.maturity())) {
    return Error{ErrorCode::MaturedBond, "settlement " + to_string(date.value()) +
                                             " is on or after maturity " + to_string(bond.maturity()) +
                                             ": no cash flow remains"};
  }
  return date.value();
}

Result<double> validate_price(double price) {
  if (!std::isfinite(price)) return Error{ErrorCode::NonFinite, "price is NaN or infinite"};
  if (price <= 0.0) return Error{ErrorCode::InvalidPrice, "price must be > 0"};
  return price;
}

Result<double> validate_yield(double yield, int frequency) {
  if (!valid_frequency(frequency)) {
    return Error{ErrorCode::InvalidFrequency, "frequency not in {1, 2, 4, 12}"};
  }
  if (!std::isfinite(yield)) return Error{ErrorCode::NonFinite, "yield is NaN or infinite"};
  if (!(1.0 + yield / frequency > 0.0)) {
    return Error{ErrorCode::InvalidYield, "yield must satisfy 1 + y/m > 0"};
  }
  return yield;
}

}  // namespace yubi::validation
