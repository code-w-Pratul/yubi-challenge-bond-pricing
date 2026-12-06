#include "yubi/engine/engine.hpp"

#include "yubi/schedule/schedule.hpp"
#include "yubi/validation/validation.hpp"

namespace yubi {

Evaluation evaluate(const Request& req) {
  Evaluation ev;
  ev.id = req.id;
  const auto fail = [&ev](const char* code, std::string message) {
    ev.error = EvalError{code, std::move(message)};
    ev.price.reset();
    ev.analytics.reset();
    ev.yield.reset();
    return ev;
  };

  if (req.yield.has_value() == req.price.has_value()) {
    return fail("InvalidInput", "request must contain exactly one of yield or price");
  }

  auto bond = validation::make_bond(req.bond);
  if (!bond.ok()) return fail(to_string(bond.error().code), bond.error().message);
  ev.currency = bond.value().currency();

  auto settlement = validation::validate_settlement(bond.value(), req.settlement);
  if (!settlement.ok()) return fail(to_string(settlement.error().code), settlement.error().message);
  ev.settlement = to_string(settlement.value());

  auto schedule = generate_schedule(bond.value().issue(), bond.value().maturity(), bond.value().frequency());
  if (!schedule.ok()) return fail(to_string(schedule.error().code), schedule.error().message);

  auto setup = prepare_pricing(bond.value(), schedule.value(), settlement.value());
  if (!setup.ok()) return fail(to_string(setup.error().code), setup.error().message);
  ev.cash_flow_count = setup.value().flows.size();

  double y = 0.0;
  if (req.yield) {
    y = *req.yield;
  } else {
    ev.yield_was_solved = true;
    ev.solver = solve_yield(setup.value(), req.price->value, req.price->kind, req.solver);
    if (ev.solver.status != SolverStatus::Converged) {
      return fail(to_string(ev.solver.status), ev.solver.message);
    }
    y = ev.solver.yield;
  }

  auto price = price_from_yield(setup.value(), y);
  if (!price.ok()) return fail(to_string(price.error().code), price.error().message);
  auto analytics = compute_analytics(setup.value(), y);
  if (!analytics.ok()) return fail(to_string(analytics.error().code), analytics.error().message);
  ev.price = price.value();
  ev.analytics = analytics.value();
  ev.yield = y;
  return ev;
}

}  // namespace yubi
