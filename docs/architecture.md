# Architecture

Everything here was checked against the source: the dependency list comes from the `#include "yubi/..."`
lines (a script listed them per module), and the separation rules were checked with `Select-String`
searches (results at the end).

## Modules

Each module has a public header in `include/yubi/<module>/` that starts with a CONTRACT comment, and an
implementation in `src/<module>/`.

| Module | Responsibility | Depends on (from `#include`) |
|---|---|---|
| `domain` | `Date` (civil date, days-from-civil, add-months), `Result<T>`/`Error`/`ErrorCode`, validated `Bond` | `conventions` (only for the `DayCount` enum) |
| `conventions` | Five day-count conventions | `domain` |
| `validation` | Every input check; the only way to build a `Bond` | `domain` |
| `schedule` | Backward coupon-date generation, stub rejection, period lookup | `domain` |
| `cashflows` | Future coupon and principal flows after settlement | `domain`, `schedule` |
| `pricing` | `w`, accrued, dirty/clean price from a yield | `cashflows`, `conventions`, `domain`, `schedule`, `validation` |
| `yield_solver` | Bracketed bisection from price to yield | `pricing`, `validation` |
| `analytics` | Macaulay/modified duration, convexity | `domain`, `pricing`, `validation` |
| `engine` | Wires the modules for one request; no formulas | `analytics`, `domain`, `pricing`, `schedule`, `validation`, `yield_solver` |
| `io` | JSON text to `Request`, `Evaluation` to JSON text; decimal rounding for output | `domain`, `engine` |

`yubi_cli` (`src/cli/main.cpp`) includes only `engine` and `io`.

Known wart: `domain` and `conventions` include each other at header level (`bond.hpp` needs the `DayCount`
enum, `day_count.hpp` needs `Date`). It builds and is documented in `bond.hpp`, but it is not a clean layering.

## Data flow for one request

```
JSON text --io::parse_requests--> Request
Request --validation::make_bond--> Bond            (rejects bad terms)
        --validation::validate_settlement--> Date  (rejects before issue / on or after maturity)
        --generate_schedule--> Schedule            (rejects stubs)
        --prepare_pricing--> PricingSetup          (w, accrued, flows with k)
        --price_from_yield | solve_yield--> yield and Price
        --compute_analytics--> Analytics
Evaluation --io::render_results--> JSON text
```

`prepare_pricing` does all date and day-count work once. `price_from_yield`, `solve_yield` and
`compute_analytics` are pure arithmetic on the resulting `PricingSetup`, so the solver can call the pricer
many times without regenerating dates.

## Error handling

Expected failures return `Result<T>` (an `Error` with an `ErrorCode` and a message) or, for the solver, a
`SolverStatus`. Library code does not throw. The only exceptions in the program come from third-party code
(the standard library, nlohmann/json); the JSON parser is called with exceptions disabled and values are type
checked before access. `Result::value()` on an error calls `std::terminate()`, which is a programming error
and not a data error. On any failure no price, yield or analytics value is returned.

## Separation rules and how they were checked

| Rule | Check run | Result |
|---|---|---|
| Pricing, analytics and the solver do not generate dates | search `src/pricing`, `src/analytics`, `src/yield_solver` and their headers for `Date::create`, `add_months`, `days_in_month`, `from_days_since_epoch`, `generate_schedule` | no matches |
| The schedule does not discount | search `src/schedule` and its header for `std::pow`, `std::exp`, `std::log`, `discount`, `yield` | one match, a comment saying it never discounts |
| `io` contains no financial formulas | search `src/io` for `std::pow`, `std::exp`, `std::log`, `std::round`, `year_fraction`, `price_from_yield`, `discounted_sum` | `std::pow` and `std::round` only, in `round_dp` (decimal rounding of output) |

These are text searches, not proofs. They show that the named calls are absent, not that no formula is hidden
elsewhere.

## Build targets

`yubi` (static library of all modules above), `yubi_cli`, `yubi_tests` (GoogleTest, built when `YUBI_BUILD_TESTS`
is ON, the default), `yubi_bench` (Google Benchmark, built only with `YUBI_BUILD_BENCHMARKS=ON`, preset `bench`).
