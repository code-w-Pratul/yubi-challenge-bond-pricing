// yubi/engine/engine.hpp
//
// CONTRACT
//   Thin orchestration of one pricing request. It contains NO financial formulas;
//   it only calls, in order:
//     validation::make_bond -> validation::validate_settlement -> generate_schedule
//     -> prepare_pricing -> (price_from_yield | solve_yield + price_from_yield)
//     -> compute_analytics
//   and converts every failure into Evaluation::error with a stable code string.
//   It never throws and never returns prices after a failure.
//
//   A Request holds EXACTLY ONE of: a yield (price it) or a market price with an
//   explicit kind (solve the yield, then price at the solved yield). The io layer
//   enforces "exactly one".
//
//   Evaluation fields:
//     error          set => nothing else except `solved`/`solver` is meaningful.
//     price          dirty/accrued/clean/w at `yield` (given or solved).
//     cash_flow_count  number of FUTURE cash flows (strictly after settlement).
//     solver         diagnostics, valid when `solved` is true (also on solver failure).
//   Error code strings: any yubi::ErrorCode name, or a SolverStatus name
//   (Unbracketed, MaxIterations, NumericalFailure, InvalidInput) for solver failures.
#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include "yubi/analytics/analytics.hpp"
#include "yubi/domain/bond.hpp"
#include "yubi/pricing/pricing.hpp"
#include "yubi/yield_solver/yield_solver.hpp"

namespace yubi {

struct MarketPrice {
  double value = 0.0;
  PriceKind kind = PriceKind::Clean;
};

struct Request {
  std::string id;
  RawBondTerms bond;
  CivilDate settlement{0, 0, 0};
  std::optional<double> yield;         // price this yield ...
  std::optional<MarketPrice> price;    // ... or solve the yield for this price
  SolverOptions solver;
};

struct EvalError {
  std::string code;
  std::string message;
};

struct Evaluation {
  std::string id;
  std::optional<EvalError> error;
  std::string currency;
  std::string settlement;  // ISO date, set once the settlement validated
  std::optional<Price> price;
  std::optional<Analytics> analytics;  // at `yield`, on the dirty price (see analytics.hpp)
  std::optional<double> yield;
  bool yield_was_solved = false;
  SolverResult solver;
  std::size_t cash_flow_count = 0;
};

Evaluation evaluate(const Request& request);

}  // namespace yubi
