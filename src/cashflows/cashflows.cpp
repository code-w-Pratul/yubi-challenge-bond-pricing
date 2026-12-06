#include "yubi/cashflows/cashflows.hpp"

namespace yubi {

Result<std::vector<CashFlow>> generate_cash_flows(const Bond& bond, const Schedule& schedule,
                                                  const Date& settlement) {
  if (schedule.dates.size() < 2 || schedule.dates.front() != bond.issue() ||
      schedule.dates.back() != bond.maturity() || schedule.frequency != bond.frequency()) {
    return Error{ErrorCode::InvalidInput, "schedule does not match the bond's issue, maturity or frequency"};
  }
  auto period = locate_period(schedule, settlement);
  if (!period.ok()) return period.error();

  const bool zero = bond.kind() == BondKind::ZeroCoupon;
  const double coupon = zero ? 0.0 : bond.coupon_per_period();
  const std::size_t last = schedule.dates.size() - 1;

  std::vector<CashFlow> flows;
  if (zero) {
    flows.push_back(CashFlow{schedule.dates[last], 0.0, bond.face_value(), last});
    return flows;
  }
  flows.reserve(last - period.value().next_index + 1);
  for (std::size_t i = period.value().next_index; i <= last; ++i) {
    flows.push_back(CashFlow{schedule.dates[i], coupon, i == last ? bond.face_value() : 0.0, i});
  }
  return flows;
}

}  // namespace yubi
