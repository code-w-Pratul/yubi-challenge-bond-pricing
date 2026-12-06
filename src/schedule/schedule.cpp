#include "yubi/schedule/schedule.hpp"

#include <algorithm>
#include <string>

namespace yubi {

Result<Schedule> generate_schedule(const Date& issue, const Date& maturity, int frequency) {
  if (frequency != 1 && frequency != 2 && frequency != 4 && frequency != 12) {
    return Error{ErrorCode::InvalidFrequency,
                 "frequency " + std::to_string(frequency) + " not in {1, 2, 4, 12}"};
  }
  if (!(issue < maturity)) {
    return Error{ErrorCode::InvalidDateOrder, "schedule requires issue < maturity"};
  }

  const int step = 12 / frequency;
  const bool end_of_month = maturity.is_last_day_of_month();

  const auto stub_error = [&]() {
    return Error{ErrorCode::UnsupportedStub,
                 "issue date " + to_string(issue) + " is not on the regular grid anchored at maturity " +
                     to_string(maturity) + " (frequency " + std::to_string(frequency) +
                     ", end-of-month rule " + (end_of_month ? "on" : "off") +
                     "): the first period would be a stub, which is unsupported"};
  };

  std::vector<Date> reversed{maturity};
  for (int i = 1;; ++i) {
    auto shifted = maturity.add_months(-i * step);  // anchored on maturity, never chained
    if (!shifted.ok()) return stub_error();         // walked past year 1: issue was not hit
    Date d = shifted.value();
    if (end_of_month) {
      // add_months clamps downward only; the EOM rule needs the true last day.
      d = Date::create(d.year(), d.month(), days_in_month(d.year(), d.month())).value();
    }
    if (d < issue) return stub_error();
    reversed.push_back(d);
    if (d == issue) break;
  }
  std::reverse(reversed.begin(), reversed.end());
  return Schedule{std::move(reversed), frequency};
}

Result<Period> locate_period(const Schedule& schedule, const Date& settlement) {
  const auto& dates = schedule.dates;
  if (dates.size() < 2) return Error{ErrorCode::InvalidInput, "schedule has fewer than two dates"};
  if (settlement < dates.front()) {
    return Error{ErrorCode::SettlementBeforeIssue,
                 "settlement " + to_string(settlement) + " is before issue " + to_string(dates.front())};
  }
  if (!(settlement < dates.back())) {
    return Error{ErrorCode::MaturedBond, "settlement " + to_string(settlement) +
                                             " is on or after maturity " + to_string(dates.back())};
  }
  // First date strictly after settlement; exists and is >= index 1 by the checks above.
  const auto it = std::upper_bound(dates.begin(), dates.end(), settlement);
  const std::size_t idx = static_cast<std::size_t>(it - dates.begin());
  return Period{dates[idx - 1], dates[idx], idx};
}

}  // namespace yubi
