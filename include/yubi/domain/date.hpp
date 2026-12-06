// yubi/domain/date.hpp
//
// CONTRACT
//   Date is a validated civil (calendar) date in the proleptic Gregorian
//   calendar. No time zone, no time of day, no business-day logic.
//
//   Supported range: 0001-01-01 .. 9999-12-31 (ISO 8601 four-digit years).
//   A Date can only be obtained through Date::create or Date::from_days_since_epoch,
//   so every Date value in the program is valid. Invalid input yields an Error,
//   never a clamped or "closest" date.
//
//   Leap years (Gregorian): divisible by 4, except centuries not divisible by 400.
//   1900 and 2100 are not leap years; 2000 and 2024 are.
//
//   days-from-civil: the integer count of days since 1970-01-01 (day 0).
//   Uses the closed-form era-based algorithm published by Howard Hinnant at
//   https://howardhinnant.github.io/date_algorithms.html (days_from_civil / civil_from_days;
//   the code was compared with that page). Dates before 1970 give negative values.
//
//   add_months(n): moves n calendar months (n may be negative) keeping the day of
//   month, and CLAMPS to the last day of the target month when that day does not
//   exist (2024-01-31 + 1 month = 2024-02-29). This is a pure calendar operation.
//   It is NOT the schedule end-of-month rule: clamping is not reversible
//   (2024-02-29 - 1 month = 2024-01-29), so schedule generation (Phase 2) must
//   derive every date from the anchor date, not by chaining add_months calls.
//   Result outside years 1..9999 yields ErrorCode::OutOfRange.
#pragma once

#include <compare>
#include <cstdint>
#include <iosfwd>
#include <string>

#include "yubi/domain/result.hpp"

namespace yubi {

// True for Gregorian leap years. Any int is accepted.
constexpr bool is_leap_year(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

// Days in the month (28..31). Precondition: 1 <= month <= 12 (not checked).
constexpr int days_in_month(int year, int month) {
  constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return (month == 2 && is_leap_year(year)) ? 29 : kDays[month - 1];
}

// Unchecked conversions. Precondition: (y, m, d) is a valid Gregorian date.
// Prefer the Date class unless you already hold validated components.
std::int64_t days_from_civil(int year, int month, int day);

struct CivilDate {
  int year;
  int month;
  int day;
};
CivilDate civil_from_days(std::int64_t days_since_epoch);

class Date {
 public:
  static constexpr int kMinYear = 1;
  static constexpr int kMaxYear = 9999;

  // Validates ranges and calendar correctness (e.g. 2023-02-29 is rejected).
  static Result<Date> create(int year, int month, int day);

  // Inverse of days_since_epoch(). OutOfRange if outside years 1..9999.
  static Result<Date> from_days_since_epoch(std::int64_t days);

  int year() const { return year_; }
  int month() const { return month_; }
  int day() const { return day_; }

  // Days since 1970-01-01 (negative before).
  std::int64_t days_since_epoch() const { return days_from_civil(year_, month_, day_); }

  bool is_last_day_of_month() const { return day_ == days_in_month(year_, month_); }

  // See CONTRACT above (clamps to month end; OutOfRange outside years 1..9999).
  Result<Date> add_months(int months) const;

  // Chronological ordering (lexicographic on year, month, day is chronological).
  friend auto operator<=>(const Date&, const Date&) = default;

 private:
  Date(int y, int m, int d) : year_(y), month_(m), day_(d) {}
  int year_;
  int month_;
  int day_;
};

// end - start in whole days (negative if end is before start).
inline std::int64_t days_between(const Date& start, const Date& end) {
  return end.days_since_epoch() - start.days_since_epoch();
}

// ISO 8601, "YYYY-MM-DD".
std::string to_string(const Date& d);
std::ostream& operator<<(std::ostream& os, const Date& d);

}  // namespace yubi
