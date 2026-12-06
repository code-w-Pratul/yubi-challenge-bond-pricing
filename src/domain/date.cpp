#include "yubi/domain/date.hpp"

#include <cstdio>
#include <ostream>

namespace yubi {

std::int64_t days_from_civil(int year, int month, int day) {
  // Era-based algorithm. Shift the year so it starts on 1 March; the leap day
  // then falls at the end of the "year" and day-of-year is a closed form.
  const std::int64_t y = year - (month <= 2 ? 1 : 0);
  const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
  const std::int64_t yoe = y - era * 400;                                    // [0, 399]
  const std::int64_t mp = month > 2 ? month - 3 : month + 9;                 // Mar=0 .. Feb=11
  const std::int64_t doy = (153 * mp + 2) / 5 + day - 1;                     // [0, 365]
  const std::int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;            // [0, 146096]
  return era * 146097 + doe - 719468;  // 719468 = days from 0000-03-01 to 1970-01-01
}

CivilDate civil_from_days(std::int64_t z) {
  z += 719468;
  const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const std::int64_t doe = z - era * 146097;                                          // [0, 146096]
  const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;     // [0, 399]
  const std::int64_t y = yoe + era * 400;
  const std::int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);                   // [0, 365]
  const std::int64_t mp = (5 * doy + 2) / 153;                                        // [0, 11]
  const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);                       // [1, 31]
  const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);                          // [1, 12]
  return CivilDate{static_cast<int>(y + (m <= 2 ? 1 : 0)), m, d};
}

Result<Date> Date::create(int year, int month, int day) {
  if (year < kMinYear || year > kMaxYear) {
    return Error{ErrorCode::InvalidDate, "year " + std::to_string(year) + " outside 1..9999"};
  }
  if (month < 1 || month > 12) {
    return Error{ErrorCode::InvalidDate, "month " + std::to_string(month) + " outside 1..12"};
  }
  if (day < 1 || day > days_in_month(year, month)) {
    return Error{ErrorCode::InvalidDate,
                 "day " + std::to_string(day) + " does not exist in " + std::to_string(year) +
                     "-" + std::to_string(month)};
  }
  return Date(year, month, day);
}

Result<Date> Date::from_days_since_epoch(std::int64_t days) {
  // 0001-01-01 = -719162, 9999-12-31 = 2932896 (days since 1970-01-01).
  constexpr std::int64_t kMinDays = -719162;
  constexpr std::int64_t kMaxDays = 2932896;
  if (days < kMinDays || days > kMaxDays) {
    return Error{ErrorCode::OutOfRange, "day number " + std::to_string(days) + " outside years 1..9999"};
  }
  const CivilDate c = civil_from_days(days);
  return Date(c.year, c.month, c.day);
}

Result<Date> Date::add_months(int months) const {
  // Month index counted from year 0, January = 0. Floor division keeps negatives correct.
  const std::int64_t total = static_cast<std::int64_t>(year_) * 12 + (month_ - 1) + months;
  std::int64_t ny = total / 12;
  std::int64_t nm = total % 12;
  if (nm < 0) {
    nm += 12;
    ny -= 1;
  }
  if (ny < kMinYear || ny > kMaxYear) {
    return Error{ErrorCode::OutOfRange, "add_months result year " + std::to_string(ny) + " outside 1..9999"};
  }
  const int year = static_cast<int>(ny);
  const int month = static_cast<int>(nm) + 1;
  const int dim = days_in_month(year, month);
  return Date(year, month, day_ < dim ? day_ : dim);  // clamp to month end
}

std::string to_string(const Date& d) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", d.year(), d.month(), d.day());
  return buf;
}

std::ostream& operator<<(std::ostream& os, const Date& d) { return os << to_string(d); }

}  // namespace yubi
