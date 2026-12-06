# Pricing: formula, assumptions, worked examples

This file documents the Phase 3 pricing module (`include/yubi/pricing/pricing.hpp`).

## Master formula

Settlement date `s`, yield `y` (periodic compounding), compounding frequency `m` equal to the
coupon frequency, `i = y/m`.

- `prev` = last schedule date `<= s`; `next` = first schedule date `> s`.
- `w = DC(s, next) / DC(prev, next)`: the remaining fraction of the current coupon period.
- `dirty = SUM_k CF_k / (1 + i)^(k + w)`, `k = 0` at `next`.
- `accrued = coupon * (1 - w)`, `coupon = face * rate / m`.
- `clean = dirty - accrued`.

Settlement exactly on a coupon date: that coupon is excluded (no ex-coupon period), so
`prev = s`, `w = 1`, `accrued = 0`.

Zero-coupon: the only flow is `face` at maturity, with `k` equal to the number of schedule
periods between `next` and maturity. The exponent `k + w` equals `m * T`, so
`dirty = face / (1 + y/m)^(m*T)`.

## Assumptions (each one changes results)

1. **`DC` is the year fraction** from `year_fraction()` for all five conventions. For ACT/ACT ISDA,
   `w` is therefore a ratio of year fractions (per-calendar-year sums), not of raw day counts.
   For ACT/365F, ACT/360, 30/360 US and 30E/360 the divisor cancels and `w` is a ratio of integer
   day counts.
2. **Accrued uses the literal form `coupon * (1 - w)`.** It matches the day-count form
   `coupon * DC(prev, s) / DC(prev, next)` only when `DC` is additive over `prev, s, next`.
   ACT/365F, ACT/360 and ACT/ACT ISDA are additive. 30/360 US and 30E/360 are not always.
   Concrete case (30/360 US, monthly, 12% on face 1200, so coupon = 12):
   `prev = 2024-02-29`, `s = 2024-03-15`, `next = 2024-03-31`.
   `DC(prev, s) = 15`, `DC(s, next) = 16`, `DC(prev, next) = 30`.
   So `w = 16/30` and accrued is `12 * 14/30 = 5.60`. The other form would give `12 * 15/30 = 6.00`.
   The literal form was chosen so that `w`, `accrued` and `dirty` stay consistent with each other
   and `accrued = 0` exactly when `w = 1`. A test (`Pricing.AccruedUsesOneMinusW_...`) pins this.
3. **No rounding of intermediate values.** Round only when displaying.
4. **Summation** is plain left to right (k ascending) in IEEE double. No compensated summation.
5. **A price is never returned silently when numerics fail.** If `dirty` overflows or is not
   a positive finite number the result is `NumericalFailure`.

## Worked example 1: discount bond on a coupon date

Face 100, coupon 5% semiannual, issue 2023-01-15, maturity 2025-01-15, settlement 2023-01-15,
yield 6%.

- Schedule: 2023-01-15, 2023-07-15, 2024-01-15, 2024-07-15, 2025-01-15. Settlement is on the
  first date, so `prev = s`, `next = 2023-07-15`, `w = 1`, `accrued = 0`.
- Coupon `= 100 * 0.05 / 2 = 2.50`. `i = 0.06 / 2 = 0.03`. Four flows, `k = 0..3`; exponent `k + 1`.
- Discount factors: `1.03`, `1.03^2 = 1.0609`, `1.03^3 = 1.092727`, `1.03^4 = 1.12550881`.
- Present values:
  - `2.5 / 1.03 = 2.427184`
  - `2.5 / 1.0609 = 2.356490`
  - `2.5 / 1.092727 = 2.287854`
  - `102.5 / 1.12550881 = 91.069922`
- `dirty = 2.427184 + 2.356490 + 2.287854 + 91.069922 = 98.1415` (to 4 d.p.).
- `accrued = 0`, so `clean = 98.1415`. Below par, as expected for yield 6% > coupon 5%.

## Worked example 2: mid-period settlement (30/360 US)

Face 100, coupon 4% semiannual, issue 2025-03-15, maturity 2026-03-15, 30/360 US,
settlement 2025-07-01, yield 5%.

- Schedule: 2025-03-15, 2025-09-15, 2026-03-15. `prev = 2025-03-15`, `next = 2025-09-15`.
- `DC(s, next)`: `30*(9-7) + (15-1) = 74` days. `DC(prev, next) = 30*6 = 180` days.
  `w = 74/180 = 0.411111`.
- Coupon `= 100 * 0.04 / 2 = 2`. `accrued = 2 * (1 - 0.411111) = 2 * 106/180 = 1.177778`.
- `i = 0.025`. Flows: `2` at `k = 0`, `102` at `k = 1`.
- `1.025^w`: `ln(1.025) = 0.025 - 0.025^2/2 + 0.025^3/3 - 0.025^4/4 + ... = 0.0246926`.
  `w * ln(1.025) = 0.411111 * 0.0246926 = 0.0101514`.
  `e^0.0101514 = 1 + 0.0101514 + 0.0000515 + 0.0000002 = 1.0102031`.
- `1.025^(1 + w) = 1.025 * 1.0102031 = 1.0354582`.
- `PV_0 = 2 / 1.0102031 = 1.97980`, `PV_1 = 102 / 1.0354582 = 98.50712`.
- `dirty = 1.97980 + 98.50712 = 100.48692`.
- `clean = 100.48692 - 1.17778 = 99.30914`.

## Worked example 3: zero-coupon closed form

Face 1000, zero-coupon, annual (`m = 1`), issue 2022-06-30, maturity 2025-06-30, settlement
2023-06-30, yield 4%.

- 30 June is a month end, so the annual grid is 2022-06-30, 2023-06-30, 2024-06-30, 2025-06-30.
- Settlement is on a grid date: `prev = 2023-06-30`, `next = 2024-06-30`, `w = 1`.
- The only flow is at maturity, which is one grid period after `next`, so `k = 1`, exponent `k + w = 2`.
  This equals `m * T = 1 * 2`.
- `1.04^2 = 1.0816`. `dirty = 1000 / 1.0816 = 924.5562`. `accrued = 0`, `clean = 924.5562`.

## How the numbers were checked

The arithmetic above was written by hand. The digits were then checked against Python `Decimal`
(30 digits) in a throwaway script, which agreed to the digits shown. The same three cases are
asserted as tests in `tests/test_pricing.cpp` (`WorkedExample1/2/3`), with the expected values
typed in from this document, not computed by the C++ code.

The independent reference pricer is `scripts/reference_pricer.py`. It uses exact `Fraction` for
dates, day counts and `w`, and 40-digit `Decimal` for the fractional power. Its fixtures
(`tests/data/pricing_reference.csv`) cover all five day counts, coupon-date and mid-period
settlements, and four yields.
