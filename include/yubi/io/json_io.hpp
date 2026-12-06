// yubi/io/json_io.hpp
//
// CONTRACT
//   JSON in, JSON out. This module contains NO financial formulas: it maps text
//   to Request structs and Evaluation structs to text. The only arithmetic is
//   decimal rounding of numbers for display (see ROUNDING).
//
//   INPUT FORMAT (UTF-8 JSON object)
//     { "requests": [ <request>, ... ] }          (non-empty array)
//     <request> = {
//       "id": "string"                    optional; default "request-N" (1-based)
//       "bond": {
//         "type": "fixed" | "zero_coupon",
//         "face_value": number,
//         "coupon_rate": number           decimal, 0.05 = 5%; required for "fixed",
//                                         optional for "zero_coupon" (default 0)
//         "frequency": integer            1, 2, 4 or 12
//         "issue_date": "YYYY-MM-DD",
//         "maturity_date": "YYYY-MM-DD",
//         "day_count": "ACT/365F" | "ACT/360" | "ACT/ACT ISDA" | "30/360 US" | "30E/360",
//         "currency": "string"
//       },
//       "settlement_date": "YYYY-MM-DD",
//       EXACTLY ONE OF:
//       "yield": number                   price the bond at this yield, or
//       "price": { "value": number, "kind": "clean" | "dirty" }   solve the yield
//       "solver": { optional overrides: lower_fraction, initial_upper_yield,
//                   max_upper_yield, min_discount_base, price_tolerance,
//                   yield_tolerance (numbers), max_iterations (integer) }
//     }
//   STRICTNESS: unknown keys, wrong JSON types, malformed dates and missing required
//   fields are request errors (code "InvalidRequest"), never ignored. Calendar validity
//   of dates (e.g. 2023-02-29) is checked by the validation module, not here.
//   JSON itself cannot carry NaN/Infinity; numbers that overflow double make the
//   whole file unparseable (fatal).
//
//   FATAL (whole-file) errors: invalid JSON, top level not an object, missing or
//   empty "requests". Per-request problems do not stop other requests.
//
//   OUTPUT FORMAT
//     { "results": [ <result>, ... ], "summary": { "total": n, "ok": k, "failed": n-k } }
//     ok result:    { "id", "status": "ok", "currency", "settlement_date",
//                     "cash_flow_count",
//                     "pricing": { "w", "dirty", "accrued", "clean" },
//                     "yield": { "value", "source": "input" | "solved" },
//                     "analytics": { "macaulay_duration", "modified_duration", "convexity" },
//                     "solver": { "status", "iterations", "expansions", "residual" }  (only if solved) }
//     error result: { "id", "status": "error", "error": { "code", "message" },
//                     "solver": { ... } (only if a solve was attempted) }
//   Key order is fixed. Output is deterministic for a given build.
//
//   ROUNDING POLICY (output only; no value is rounded before this point)
//     dirty, accrued, clean : 8 decimal places
//     w                     : 12 decimal places
//     yield.value           : 10 decimal places (decimal fraction, 0.05 = 5%)
//     analytics fields      : 8 decimal places (years / years^2)
//     solver.residual       : NOT rounded (diagnostic, printed as a double)
//   Rounding is std::round (half away from zero) applied to x * 10^decimals on the binary
//   double, divided back, and printed with nlohmann/json's default double formatting. Because
//   the rounded value is a binary double, the printed digits can differ from the exact decimal
//   in the last place for some inputs; this was not tested exhaustively.
//
//   ANALYTICS: duration and convexity per yubi/analytics/analytics.hpp, computed at the
//   given or solved yield.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "yubi/domain/result.hpp"
#include "yubi/engine/engine.hpp"

namespace yubi::io {

struct ParsedRequest {
  std::string id;
  std::optional<Request> request;   // set when the request parsed
  std::optional<EvalError> error;   // set (code "InvalidRequest") when it did not
};

// Fatal errors are returned as Error (ErrorCode::InvalidInput).
Result<std::vector<ParsedRequest>> parse_requests(const std::string& json_text);

// Renders results in the output format above (pretty-printed, 2-space indent, trailing newline).
std::string render_results(const std::vector<Evaluation>& results);

}  // namespace yubi::io
