// yubi/domain/result.hpp
//
// CONTRACT
//   Result<T> carries either a value of type T or an Error. It is the library's
//   only mechanism for reporting expected failures (invalid input, solver
//   failure). Library code never throws for expected failures.
//   C++20 has no std::expected, so this is a minimal stand-in.
//
//   Precondition: value() may only be called when ok() is true, and error()
//   only when ok() is false. Violating this calls std::terminate(); it is a
//   programming error, never a data error.
#pragma once

#include <exception>
#include <string>
#include <utility>
#include <variant>

namespace yubi {

enum class ErrorCode {
  // Generic
  InvalidDate,   // year/month/day do not form a real calendar date in range
  InvalidInput,  // argument violates a documented precondition (incl. unknown enum value)
  OutOfRange,    // result would leave the supported range (years 1..9999)
  NonFinite,     // NaN or +/-infinity where a finite number is required
  // Bond terms
  InvalidFaceValue,      // face value <= 0
  InvalidCouponRate,     // coupon rate < 0
  InvalidFrequency,      // frequency not one of 1, 2, 4, 12
  InvalidDateOrder,      // maturity <= issue
  InvalidCurrency,       // currency label empty, too long, or not alphanumeric
  InconsistentBondType,  // e.g. zero-coupon bond with a non-zero coupon rate
  // Settlement / pricing inputs
  SettlementBeforeIssue,  // settlement < issue date (when-issued trading unsupported)
  MaturedBond,            // settlement >= maturity: no cash flow remains
  InvalidPrice,           // price <= 0
  InvalidYield,           // 1 + y/m <= 0
  // Schedule
  UnsupportedStub,  // issue date is not on the regular grid anchored at maturity
  // Numerics
  NumericalFailure,  // overflow, underflow or non-finite intermediate in a computation
};

struct Error {
  ErrorCode code;
  std::string message;
};

// Stable names used in JSON output and messages.
inline const char* to_string(ErrorCode code) {
  switch (code) {
    case ErrorCode::InvalidDate: return "InvalidDate";
    case ErrorCode::InvalidInput: return "InvalidInput";
    case ErrorCode::OutOfRange: return "OutOfRange";
    case ErrorCode::NonFinite: return "NonFinite";
    case ErrorCode::InvalidFaceValue: return "InvalidFaceValue";
    case ErrorCode::InvalidCouponRate: return "InvalidCouponRate";
    case ErrorCode::InvalidFrequency: return "InvalidFrequency";
    case ErrorCode::InvalidDateOrder: return "InvalidDateOrder";
    case ErrorCode::InvalidCurrency: return "InvalidCurrency";
    case ErrorCode::InconsistentBondType: return "InconsistentBondType";
    case ErrorCode::SettlementBeforeIssue: return "SettlementBeforeIssue";
    case ErrorCode::MaturedBond: return "MaturedBond";
    case ErrorCode::InvalidPrice: return "InvalidPrice";
    case ErrorCode::InvalidYield: return "InvalidYield";
    case ErrorCode::UnsupportedStub: return "UnsupportedStub";
    case ErrorCode::NumericalFailure: return "NumericalFailure";
  }
  return "Unknown";
}

template <class T>
class Result {
 public:
  Result(T value) : v_(std::move(value)) {}  // NOLINT: implicit by design
  Result(Error error) : v_(std::move(error)) {}  // NOLINT: implicit by design

  bool ok() const { return std::holds_alternative<T>(v_); }
  explicit operator bool() const { return ok(); }

  const T& value() const {
    if (!ok()) std::terminate();
    return std::get<T>(v_);
  }
  const Error& error() const {
    if (ok()) std::terminate();
    return std::get<Error>(v_);
  }

 private:
  std::variant<T, Error> v_;
};

}  // namespace yubi
