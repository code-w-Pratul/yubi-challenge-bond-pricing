
# Analytics: duration and convexity

Implemented in `include/yubi/analytics/analytics.hpp`. They use the same inputs as pricing: `m` =
frequency, `y` = periodic-compounding yield, `w` = remaining fraction of the current period,
`k` = whole periods after the next coupon date, `e_k = k + w`, `base = 1 + y/m`.

## Formulas (master formulas)

- `tau_k = e_k / m` (years)
- `PV_k = CF_k / base^(e_k)`, `dirty = SUM PV_k`
- `Macaulay = SUM tau_k * PV_k / dirty`
- `Modified = Macaulay / base`
- `Convexity = (1/dirty) * SUM CF_k * tau_k * (tau_k + 1/m) / base^(m*tau_k + 2)`, with `m*tau_k = e_k`

With `P(y) = SUM CF_k * base^(-e_k)` these are `Modified = -P'/P` and `Convexity = P''/P`:

- `dP/dy = SUM CF_k * (-e_k/m) * base^(-e_k - 1)`, so `-P'/P = SUM tau_k PV_k / (base * P)`.
- `d2P/dy2 = SUM CF_k * e_k*(e_k + 1)/m^2 * base^(-e_k - 2)`, and `e_k(e_k+1)/m^2 = tau_k (tau_k + 1/m)`.

## Assumptions (each affects results)

1. **`tau` is on the coupon-period grid**, `tau_k = (k + w)/m`. It is not a day-count year fraction
   from the settlement date. For ACT/365F or ACT/ACT a coupon period is not exactly `1/m` years, so
   `tau` differs slightly from `DC(settle, date_k)`. This follows the specified formulas.
2. **Derivatives are of the dirty price** with respect to the periodic-compounding yield `y` (not a
   continuously compounded yield). Clean-price sensitivity is not reported.
3. **Zero-coupon on a coupon date:** one flow at `tau = n/m`, so `Macaulay = n/m` = time to maturity.
4. **Units:** years and years squared. Unrounded in the library. The CLI prints 8 decimals.
5. **Failure is explicit:** invalid yield, malformed setup or overflow returns an error, never a number.

## Worked example (hand arithmetic)

5% semiannual coupon, face 100, two years left, settlement on a coupon date (`w = 1`), `y = 6%`.
`m = 2`, `i = y/m = 0.03`, coupon `= 2.50`, flows `2.5, 2.5, 2.5, 102.5` at `k = 0..3`.

`e_k = k + 1 = 1, 2, 3, 4`, so `tau_k = 0.5, 1.0, 1.5, 2.0`.

Powers of `1.03`: `1.03^1 = 1.03`, `^2 = 1.0609`, `^3 = 1.092727`, `^4 = 1.12550881`,
`^5 = 1.1592740743`, `^6 = 1.194052296529`.

Present values (same as pricing example 1):

| k | CF | PV = CF / 1.03^e | tau | tau * PV |
|---|-------|-----------|-----|-----------|
| 0 | 2.5   | 2.427184  | 0.5 | 1.213592  |
| 1 | 2.5   | 2.356490  | 1.0 | 2.356490  |
| 2 | 2.5   | 2.287854  | 1.5 | 3.431781  |
| 3 | 102.5 | 91.069922 | 2.0 | 182.139845 |

- `dirty = 98.141451`, `SUM tau*PV = 189.141708`.
- `Macaulay = 189.141708 / 98.141451 = 1.927236` years. It is below 2 (maturity) because coupons arrive earlier.
- `Modified = 1.927236 / 1.03 = 1.871103`.

Convexity terms `CF * tau * (tau + 0.5) / 1.03^(e+2)`:

| k | tau*(tau+0.5) | CF * that | / 1.03^(e+2) | term |
|---|------|--------|-------------|----------|
| 0 | 0.5  | 1.25   | / 1.092727  | 1.143927 |
| 1 | 1.5  | 3.75   | / 1.12550881 | 3.331826 |
| 2 | 3.0  | 7.5    | / 1.1592740743 | 6.469566 |
| 3 | 5.0  | 512.5  | / 1.194052296529 | 429.210682 |

- Sum `= 440.156001`. `Convexity = 440.156001 / 98.141451 = 4.484914` years squared.

A zero-coupon check on the same grid: 2 years left, one flow at `tau = 2`, so `Macaulay = 2.000000`,
`Modified = 2/1.03 = 1.941748`, `Convexity = 2 * 2.5 / 1.03^2 = 4.713...` (`tau*(tau+0.5) = 5`).

## How the numbers were checked

The arithmetic was done by hand and the digits checked against Python `Decimal` in a throwaway
script. The same example is asserted in `tests/test_analytics.cpp` (`WorkedExampleFromDocs`) with the
values typed from this page (tolerance 5e-6, the table shows 6 decimals).

## Verification summary

- **Closed forms** (`tests/test_analytics.cpp`): zero-coupon Macaulay equals time to maturity on a
  coupon date for every frequency and day count; mid-period zero-coupon `tau = (k + w)/m`; par-bond
  modified duration `(1 - (1 + y/m)^-n) / y`; single-flow bond.
- **Central finite differences of the pricer, `dy = 1e-5`:**
  `Modified ~ -(P(y+dy) - P(y-dy)) / (2 dy P)` and
  `Convexity ~ (P(y+dy) - 2P(y) + P(y-dy)) / (dy^2 P)`.
  Tolerances are documented in the test header: modified `1e-6 * max(1, D)`; convexity
  `1e-4 + 1e-6*C + 4*(N/2 + 2)*eps/dy^2`, where the last term is a round-off bound that grows with the
  number of periods `N` (the second difference divides price noise by `dy^2 = 1e-10`).
- **Independent reference:** `scripts/reference_pricer.py` computes the same quantities with exact `Fraction`
  `w` and 40-digit `Decimal`; `tests/data/analytics_reference.csv` has 1,220 rows over all five day counts.
