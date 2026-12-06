#include "yubi/conventions/day_count.hpp"

namespace yubi {
namespace {

bool is_last_day_of_february(const Date& d) { return d.month() == 2 && d.is_last_day_of_month(); }

std::int64_t thirty_360_days(int y1, int m1, int d1, int y2, int m2, int d2) {
  return 360LL * (y2 - y1) + 30LL * (m2 - m1) + (d2 - d1);
}

int year_length(int year) { return is_leap_year(year) ? 366 : 365; }

}  // namespace

std::int64_t actual_days(const Date& start, const Date& end) { return days_between(start, end); }

std::int64_t days_30_360_us(const Date& start, const Date& end) {
  int d1 = start.day();
  int d2 = end.day();
  if (is_last_day_of_february(start) && is_last_day_of_february(end)) d2 = 30;  // step 1
  if (is_last_day_of_february(start)) d1 = 30;                                  // step 2
  if (d2 == 31 && d1 >= 30) d2 = 30;                                            // step 3
  if (d1 == 31) d1 = 30;                                                        // step 4
  return thirty_360_days(start.year(), start.month(), d1, end.year(), end.month(), d2);
}

std::int64_t days_30e_360(const Date& start, const Date& end) {
  const int d1 = start.day() == 31 ? 30 : start.day();
  const int d2 = end.day() == 31 ? 30 : end.day();
  return thirty_360_days(start.year(), start.month(), d1, end.year(), end.month(), d2);
}

Result<double> year_fraction(DayCount convention, const Date& start, const Date& end) {
  if (end < start) {
    return Error{ErrorCode::InvalidInput,
                 "day count requires start <= end, got " + to_string(start) + " > " + to_string(end)};
  }
  switch (convention) {
    case DayCount::Act365F:
      return static_cast<double>(actual_days(start, end)) / 365.0;
    case DayCount::Act360:
      return static_cast<double>(actual_days(start, end)) / 360.0;
    case DayCount::Thirty360US:
      return static_cast<double>(days_30_360_us(start, end)) / 360.0;
    case DayCount::Thirty360E:
      return static_cast<double>(days_30e_360(start, end)) / 360.0;
    case DayCount::ActActIsda: {
      const int y1 = start.year();
      const int y2 = end.year();
      if (y1 == y2) {
        return static_cast<double>(actual_days(start, end)) / year_length(y1);
      }
      // y1 < y2 here, so y1 + 1 <= 9999 and the Jan-1 day numbers are valid.
      const std::int64_t jan1_after_start = days_from_civil(y1 + 1, 1, 1);
      const std::int64_t jan1_of_end = days_from_civil(y2, 1, 1);
      return static_cast<double>(jan1_after_start - start.days_since_epoch()) / year_length(y1) +
             static_cast<double>(y2 - y1 - 1) +
             static_cast<double>(end.days_since_epoch() - jan1_of_end) / year_length(y2);
    }
  }
  return Error{ErrorCode::InvalidInput, "unknown day-count convention"};
}

}  // namespace yubi
