#!/usr/bin/env python3
"""Independent reference implementation for YubiBond Engine tests.

Python 3 standard library only (datetime, fractions, decimal). It shares no
code and no algorithm structure with the C++ engine:

  * dates use datetime.date (ordinal arithmetic), not days-from-civil;
  * ACT/ACT ISDA is computed as a per-calendar-year sum of fractions, not with
    the C++ closed form;
  * "last day of February" is detected by "tomorrow is in March", not by a
    days-in-month table.

Contents so far: day-count functions (Phase 1), coupon schedule and cash flows
(Phase 2), dirty/accrued/clean pricer (Phase 3). The yield solver arrives in Phase 4.

Usage:
  python scripts/reference_pricer.py selftest
  python scripts/reference_pricer.py daycount-fixtures tests/data/daycount_reference.csv
  python scripts/reference_pricer.py schedule-fixtures tests/data/schedule_reference.csv
  python scripts/reference_pricer.py cashflow-fixtures tests/data/cashflow_reference.csv
  python scripts/reference_pricer.py pricing-fixtures tests/data/pricing_reference.csv
  python scripts/reference_pricer.py analytics-fixtures tests/data/analytics_reference.csv
  python scripts/reference_pricer.py cli-sample data/sample_bonds.json tests/data/sample_expected.json

Day-count definitions implemented (see include/yubi/conventions/day_count.hpp
for the C++ contract; the formulas are restated here from the ISDA 2006
Definitions section 4.16 and the 30/360 US rules, as summarised in Wikipedia's "Day count convention"
article, which cites ISDA 2006 s.4.16 and Mayle 1993; the primary ISDA/SIFMA texts were not consulted):

  ACT/365F     actual_days / 365
  ACT/360      actual_days / 360
  ACT/ACT ISDA sum over calendar years y of (days of [d1, d2) in y) / len(y)
  30/360 US    360*dY + 30*dM + dD with the February and 31st rules below
  30E/360      same, D1 = min(D1, 30), D2 = min(D2, 30)

Values are exact Fractions; they are converted to decimal text only for output.
"""
import calendar
import os
import sys
from datetime import date, timedelta
from decimal import Decimal, getcontext
from fractions import Fraction

getcontext().prec = 40


# ---------------------------------------------------------------- day counts
def actual_days(d1: date, d2: date) -> int:
    return (d2 - d1).days


def act_365f(d1: date, d2: date) -> Fraction:
    return Fraction(actual_days(d1, d2), 365)


def act_360(d1: date, d2: date) -> Fraction:
    return Fraction(actual_days(d1, d2), 360)


def _year_len(y: int) -> int:
    return (date(y + 1, 1, 1) - date(y, 1, 1)).days


def act_act_isda(d1: date, d2: date) -> Fraction:
    """Sum over each calendar year of (days of [d1, d2) inside that year)/len(year)."""
    total = Fraction(0)
    for y in range(d1.year, d2.year + 1):
        seg_start = max(d1, date(y, 1, 1))
        seg_end = min(d2, date(y + 1, 1, 1))
        if seg_end > seg_start:
            total += Fraction((seg_end - seg_start).days, _year_len(y))
    return total


def _is_last_day_of_feb(d: date) -> bool:
    return d.month == 2 and (d + timedelta(days=1)).month == 3


def _thirty_360(d1: date, d2: date, dd1: int, dd2: int) -> int:
    return 360 * (d2.year - d1.year) + 30 * (d2.month - d1.month) + (dd2 - dd1)


def days_30_360_us(d1: date, d2: date) -> int:
    dd1, dd2 = d1.day, d2.day
    if _is_last_day_of_feb(d1) and _is_last_day_of_feb(d2):
        dd2 = 30
    if _is_last_day_of_feb(d1):
        dd1 = 30
    if dd2 == 31 and dd1 >= 30:
        dd2 = 30
    if dd1 == 31:
        dd1 = 30
    return _thirty_360(d1, d2, dd1, dd2)


def days_30e_360(d1: date, d2: date) -> int:
    return _thirty_360(d1, d2, min(d1.day, 30), min(d2.day, 30))


def thirty_360_us(d1: date, d2: date) -> Fraction:
    return Fraction(days_30_360_us(d1, d2), 360)


def thirty_e_360(d1: date, d2: date) -> Fraction:
    return Fraction(days_30e_360(d1, d2), 360)


CONVENTIONS = {
    "ACT365F": act_365f,
    "ACT360": act_360,
    "ACTACTISDA": act_act_isda,
    "30360US": thirty_360_us,
    "30E360": thirty_e_360,
}


# ------------------------------------------------------------------ fixtures
# Dates chosen around leap days, February month-ends, 30/31 day months and
# century non-leap years (1900, 2100) and leap century (2000).
FIXTURE_DATES = sorted(
    date(*t)
    for t in [
        (1900, 2, 28), (1900, 3, 1),
        (2000, 2, 28), (2000, 2, 29), (2000, 3, 31),
        (2019, 12, 31),
        (2020, 1, 30), (2020, 1, 31), (2020, 2, 28), (2020, 2, 29),
        (2020, 3, 1), (2020, 3, 31), (2020, 12, 31),
        (2021, 1, 31), (2021, 2, 28), (2021, 3, 1), (2021, 3, 30), (2021, 3, 31),
        (2023, 2, 28), (2023, 3, 31),
        (2024, 1, 31), (2024, 2, 28), (2024, 2, 29), (2024, 3, 1),
        (2024, 3, 31), (2024, 4, 30), (2024, 12, 31),
        (2025, 2, 28), (2025, 3, 31),
        (2100, 2, 28), (2100, 3, 1),
    ]
)


def _dec(f: Fraction) -> str:
    return format(Decimal(f.numerator) / Decimal(f.denominator), ".20f")


def write_daycount_fixtures(path: str) -> int:
    """CSV: convention,y1,m1,d1,y2,m2,d2,year_fraction (all pairs d1 <= d2)."""
    rows = 0
    with open(path, "w", newline="\n") as out:
        out.write("# Generated by scripts/reference_pricer.py daycount-fixtures. Do not edit.\n")
        out.write("convention,y1,m1,d1,y2,m2,d2,year_fraction\n")
        for name, fn in CONVENTIONS.items():
            for i, d1 in enumerate(FIXTURE_DATES):
                for d2 in FIXTURE_DATES[i:]:
                    out.write(
                        f"{name},{d1.year},{d1.month},{d1.day},"
                        f"{d2.year},{d2.month},{d2.day},{_dec(fn(d1, d2))}\n"
                    )
                    rows += 1
    return rows


# ----------------------------------------------------- schedule and cash flows
# Rules restated independently from the spec (not copied from the C++):
#   step = 12 / freq months. Grid date k (k = 0 is maturity) is built from the
#   maturity anchor by month-index arithmetic. If maturity is the last day of
#   its month, every grid date is the last day of its month; otherwise the
#   maturity day is kept, clamped to the month length. The issue date must be
#   one of the grid dates, otherwise the schedule is an (unsupported) stub.
def _last_dim(y: int, m: int) -> int:
    return calendar.monthrange(y, m)[1]


def grid_date(maturity: date, freq: int, k: int) -> date:
    step = 12 // freq
    eom = maturity.day == _last_dim(maturity.year, maturity.month)
    y, m0 = divmod(maturity.year * 12 + (maturity.month - 1) - k * step, 12)
    m = m0 + 1
    dim = _last_dim(y, m)
    return date(y, m, dim if eom else min(maturity.day, dim))


def schedule(issue: date, maturity: date, freq: int):
    """Dates issue..maturity ascending, or None when issue is off-grid (stub)."""
    out = [maturity]
    k = 1
    while True:
        d = grid_date(maturity, freq, k)
        if d < issue:
            return None
        out.append(d)
        if d == issue:
            return out[::-1]
        k += 1


def cash_flows(kind: str, face: Fraction, rate: Fraction, freq: int,
               issue: date, maturity: date, settle: date):
    """[(date, coupon, principal)] strictly after settle. kind: FIXED or ZERO."""
    sched = schedule(issue, maturity, freq)
    assert sched is not None, "stub schedule"
    assert issue <= settle < maturity
    if kind == "ZERO":
        return [(maturity, Fraction(0), face)]
    coupon = face * rate / freq
    return [(d, coupon, face if d == maturity else Fraction(0))
            for d in sched[1:] if d > settle]


SCHEDULE_MATURITIES = sorted(
    date(*t)
    for t in [
        (2000, 2, 29), (2023, 12, 31), (2024, 1, 31), (2024, 2, 28), (2024, 2, 29),
        (2024, 3, 31), (2024, 4, 30), (2024, 5, 31), (2024, 6, 30), (2024, 7, 15),
        (2024, 8, 31), (2024, 11, 30), (2025, 1, 29), (2025, 1, 30), (2025, 2, 28),
        (2025, 8, 30), (2026, 2, 28), (2028, 2, 29), (2100, 2, 28), (2100, 3, 31),
    ]
)
SCHEDULE_PERIOD_COUNTS = (1, 2, 3, 4, 7, 12, 25)


def write_schedule_fixtures(path: str) -> int:
    """CSV: SCHEDULE,freq,issue,maturity,result  (result = dates joined by ' ' or STUB)."""
    rows = 0
    with open(path, "w", newline="\n") as out:
        out.write("# Generated by scripts/reference_pricer.py schedule-fixtures. Do not edit.\n")
        out.write("freq,issue,maturity,result\n")
        for mat in SCHEDULE_MATURITIES:
            for freq in (1, 2, 4, 12):
                for n in SCHEDULE_PERIOD_COUNTS:
                    on_grid = grid_date(mat, freq, n)
                    for issue in (on_grid, on_grid + timedelta(days=1), on_grid - timedelta(days=1)):
                        s = schedule(issue, mat, freq)
                        if issue == on_grid:
                            assert s is not None and len(s) == n + 1
                        else:
                            assert s is None  # off-grid by one day is always a stub
                        res = "STUB" if s is None else " ".join(d.isoformat() for d in s)
                        out.write(f"{freq},{issue.isoformat()},{mat.isoformat()},{res}\n")
                        rows += 1
    return rows


CASHFLOW_BONDS = [
    # kind, face, rate, freq, issue, maturity
    ("FIXED", "100", "0.05", 2, date(2020, 1, 15), date(2025, 1, 15)),
    ("FIXED", "1000", "0.0725", 1, date(2019, 2, 28), date(2024, 2, 28)),
    ("FIXED", "100", "0.06", 4, date(2023, 3, 31), date(2025, 3, 31)),
    ("FIXED", "250000", "0.045", 12, date(2023, 8, 31), date(2024, 8, 31)),
    ("FIXED", "100", "0.03", 2, date(2024, 2, 29), date(2027, 2, 28)),
    ("ZERO", "100", "0", 2, date(2020, 6, 30), date(2025, 6, 30)),
    ("ZERO", "1000", "0", 1, date(2024, 2, 29), date(2029, 2, 28)),
]


def write_cashflow_fixtures(path: str) -> int:
    """CSV rows: kind,face,rate,freq,issue,maturity,settle,result.
    result = 'date:coupon:principal' items joined by ' '. Settlements: every grid
    date, and the day before / after it, wherever issue <= settle < maturity."""
    rows = 0
    with open(path, "w", newline="\n") as out:
        out.write("# Generated by scripts/reference_pricer.py cashflow-fixtures. Do not edit.\n")
        out.write("kind,face,rate,freq,issue,maturity,settle,result\n")
        for kind, face, rate, freq, issue, mat in CASHFLOW_BONDS:
            sched = schedule(issue, mat, freq)
            assert sched is not None
            settles = sorted({d + timedelta(days=k) for d in sched for k in (-1, 0, 1)
                              if issue <= d + timedelta(days=k) < mat})
            for st in settles:
                flows = cash_flows(kind, Fraction(Decimal(face)), Fraction(Decimal(rate)), freq, issue, mat, st)
                res = " ".join(f"{d.isoformat()}:{_dec(c)}:{_dec(p)}" for d, c, p in flows)
                out.write(f"{kind},{face},{rate},{freq},{issue.isoformat()},{mat.isoformat()},"
                          f"{st.isoformat()},{res}\n")
                rows += 1
    return rows


# -------------------------------------------------------------------- pricer
# Master formula, restated from the spec (independent of the C++):
#   w       = DC(settle, next) / DC(prev, next)            (exact Fraction)
#   dirty   = sum_k CF_k / (1 + y/m) ** (k + w)            (40-digit Decimal)
#   accrued = coupon * (1 - w)
#   clean   = dirty - accrued
# prev = last grid date <= settle, next = first grid date > settle, k = 0 at next.
# A ZERO bond has one flow (face at maturity) whose k counts the grid dates
# between `next` and maturity. DC is the year fraction of the chosen convention.
def _to_decimal(f: Fraction) -> Decimal:
    return Decimal(f.numerator) / Decimal(f.denominator)


def price(kind: str, face: Fraction, rate: Fraction, freq: int, dc: str,
          issue: date, maturity: date, settle: date, y: Decimal) -> dict:
    sched = schedule(issue, maturity, freq)
    assert sched is not None, "stub schedule"
    assert issue <= settle < maturity
    nxt_i = next(i for i, d in enumerate(sched) if d > settle)
    prev, nxt = sched[nxt_i - 1], sched[nxt_i]
    day_count = CONVENTIONS[dc]
    w = day_count(settle, nxt) / day_count(prev, nxt)
    assert 0 < w <= 1, f"w out of range: {w}"
    coupon = Fraction(0) if kind == "ZERO" else face * rate / freq
    if kind == "ZERO":
        flows = [(len(sched) - 1 - nxt_i, face)]
    else:
        last = len(sched) - 1
        flows = [(i - nxt_i, coupon + (face if i == last else Fraction(0)))
                 for i in range(nxt_i, last + 1)]
    base = Decimal(1) + y / Decimal(freq)
    w_dec = _to_decimal(w)
    dirty = sum(_to_decimal(amount) / base ** (Decimal(k) + w_dec) for k, amount in flows)
    accrued = coupon * (1 - w)
    return {"w": w_dec, "dirty": dirty, "accrued": _to_decimal(accrued),
            "clean": dirty - _to_decimal(accrued), "flows": flows}


# Analytics, restated from the spec (independent of the C++). With e_k = k + w, m = freq:
#   tau_k      = e_k / m                                    (years on the period grid)
#   Macaulay   = sum tau_k * PV_k / dirty,   PV_k = CF_k / (1 + y/m) ** e_k
#   Modified   = Macaulay / (1 + y/m)
#   Convexity  = (1/dirty) * sum CF_k * tau_k * (tau_k + 1/m) / (1 + y/m) ** (e_k + 2)
# (m * tau_k = e_k, so the convexity exponent m*tau_k + 2 is e_k + 2.)
def analytics(kind: str, face: Fraction, rate: Fraction, freq: int, dc: str,
              issue: date, maturity: date, settle: date, y: Decimal) -> dict:
    r = price(kind, face, rate, freq, dc, issue, maturity, settle, y)
    m = Decimal(freq)
    base = Decimal(1) + y / m
    mac_sum = Decimal(0)
    conv_sum = Decimal(0)
    for k, amount in r["flows"]:
        e = Decimal(k) + r["w"]
        tau = e / m
        cf = _to_decimal(amount)
        mac_sum += tau * (cf / base ** e)
        conv_sum += cf * tau * (tau + 1 / m) / base ** (e + 2)
    macaulay = mac_sum / r["dirty"]
    return {"macaulay": macaulay, "modified": macaulay / base, "convexity": conv_sum / r["dirty"],
            "dirty": r["dirty"]}


PRICING_BONDS = CASHFLOW_BONDS + [
    # 30/360-US non-additivity case: monthly EOM period 2024-02-29 -> 2024-03-31.
    ("FIXED", "1200", "0.12", 12, date(2024, 2, 29), date(2024, 3, 31)),
    # Semiannual bond whose periods straddle the 2024-02-29 leap day.
    ("FIXED", "100", "0.0525", 2, date(2023, 6, 30), date(2025, 6, 30)),
]
PRICING_YIELDS = ("-0.01", "0.03", "0.05", "0.09")
ANALYTICS_YIELDS = ("-0.01", "0.05")


def write_analytics_fixtures(path: str) -> int:
    """CSV: kind,face,rate,freq,dc,issue,maturity,settle,yield,macaulay,modified,convexity.
    Same bonds and settlement dates as the pricing fixtures, two yields."""
    rows = 0
    with open(path, "w", newline="\n") as out:
        out.write("# Generated by scripts/reference_pricer.py analytics-fixtures. Do not edit.\n")
        out.write("kind,face,rate,freq,dc,issue,maturity,settle,yield,macaulay,modified,convexity\n")
        for kind, face, rate, freq, issue, mat in PRICING_BONDS:
            sched = schedule(issue, mat, freq)
            assert sched is not None
            settles = sorted({s for d in sched[:-1] for s in (d, d + timedelta(days=17)) if s < mat})
            for dc in CONVENTIONS:
                for st in settles:
                    for ys in ANALYTICS_YIELDS:
                        a = analytics(kind, Fraction(Decimal(face)), Fraction(Decimal(rate)), freq, dc,
                                      issue, mat, st, Decimal(ys))
                        out.write(f"{kind},{face},{rate},{freq},{dc},{issue.isoformat()},{mat.isoformat()},"
                                  f"{st.isoformat()},{ys},{format(a['macaulay'], '.15f')},"
                                  f"{format(a['modified'], '.15f')},{format(a['convexity'], '.15f')}\n")
                        rows += 1
    return rows


def write_pricing_fixtures(path: str) -> int:
    """CSV: kind,face,rate,freq,dc,issue,maturity,settle,yield,w,dirty,accrued,clean.
    Settlements: every grid date except maturity (coupon-date case, w = 1) and
    grid date + 17 days (mid-period case). Every convention, every yield."""
    rows = 0
    with open(path, "w", newline="\n") as out:
        out.write("# Generated by scripts/reference_pricer.py pricing-fixtures. Do not edit.\n")
        out.write("kind,face,rate,freq,dc,issue,maturity,settle,yield,w,dirty,accrued,clean\n")
        for kind, face, rate, freq, issue, mat in PRICING_BONDS:
            sched = schedule(issue, mat, freq)
            assert sched is not None
            settles = sorted({s for d in sched[:-1] for s in (d, d + timedelta(days=17)) if s < mat})
            for dc in CONVENTIONS:
                for st in settles:
                    for ys in PRICING_YIELDS:
                        r = price(kind, Fraction(Decimal(face)), Fraction(Decimal(rate)), freq, dc,
                                  issue, mat, st, Decimal(ys))
                        out.write(f"{kind},{face},{rate},{freq},{dc},{issue.isoformat()},{mat.isoformat()},"
                                  f"{st.isoformat()},{ys},"
                                  f"{format(r['w'], '.20f')},{format(r['dirty'], '.15f')},"
                                  f"{format(r['accrued'], '.15f')},{format(r['clean'], '.15f')}\n")
                        rows += 1
    return rows


# ---------------------------------------------------- CLI sample + expected output
# data/sample_bonds.json and tests/data/sample_expected.json are generated together
# here, so the expected values come from the independent pricer above and not from
# the C++ CLI. Requests that carry a market price get that price from the Python
# pricer at a chosen yield y0 (rounded to 6 decimals); the expected solved yield is
# y0, and the integration test allows for the rounding of the price.
_JSON_DAY_COUNT = {"ACT/365F": "ACT365F", "ACT/360": "ACT360", "ACT/ACT ISDA": "ACTACTISDA",
                   "30/360 US": "30360US", "30E/360": "30E360"}

# id, type, face, coupon, freq, day_count, issue, maturity, settle, ("yield"|"clean"|"dirty", y)
SAMPLE_CASES = [
    ("fixed-semiannual-mid-period", "fixed", "100", "0.05", 2, "30/360 US",
     date(2020, 1, 15), date(2025, 1, 15), date(2023, 3, 15), ("yield", "0.06")),
    ("premium-quarterly-act-act-eom", "fixed", "1000", "0.06", 4, "ACT/ACT ISDA",
     date(2023, 3, 31), date(2027, 3, 31), date(2024, 2, 15), ("yield", "0.04")),
    ("discount-monthly-eom-act365f", "fixed", "250000", "0.04", 12, "ACT/365F",
     date(2023, 8, 31), date(2024, 8, 31), date(2023, 11, 15), ("yield", "0.07")),
    ("zero-coupon-semiannual-act360", "zero_coupon", "100", "0", 2, "ACT/360",
     date(2022, 6, 30), date(2027, 6, 30), date(2024, 9, 10), ("yield", "0.05")),
    ("annual-act-act-leap-settlement", "fixed", "100", "0.0475", 1, "ACT/ACT ISDA",
     date(2016, 12, 31), date(2026, 12, 31), date(2024, 2, 29), ("yield", "0.0425")),
    ("solve-from-clean-price", "fixed", "100", "0.05", 2, "30E/360",
     date(2021, 5, 15), date(2031, 5, 15), date(2024, 8, 20), ("clean", "0.055")),
    ("solve-from-dirty-zero-coupon", "zero_coupon", "1000", "0", 1, "ACT/ACT ISDA",
     date(2020, 2, 29), date(2030, 2, 28), date(2026, 7, 4), ("dirty", "0.045")),
    ("par-bond-on-coupon-date", "fixed", "100", "0.05", 2, "30/360 US",
     date(2020, 1, 15), date(2025, 1, 15), date(2023, 1, 15), ("clean", "0.05")),
]


def write_cli_sample(sample_path: str, expected_path: str) -> int:
    import json
    requests, expected = [], {}
    for rid, typ, face, coupon, freq, dcname, issue, mat, settle, (mode, ys) in SAMPLE_CASES:
        kind = "ZERO" if typ == "zero_coupon" else "FIXED"
        dc = _JSON_DAY_COUNT[dcname]
        face_f, rate_f = Fraction(Decimal(face)), Fraction(Decimal(coupon))
        r = price(kind, face_f, rate_f, freq, dc, issue, mat, settle, Decimal(ys))
        flows = cash_flows(kind, face_f, rate_f, freq, issue, mat, settle)
        bond = {"type": typ, "face_value": float(Decimal(face)) if "." in face else int(face)}
        if typ == "fixed":
            bond["coupon_rate"] = float(Decimal(coupon))
        bond.update({"frequency": freq, "issue_date": issue.isoformat(),
                     "maturity_date": mat.isoformat(), "day_count": dcname, "currency": "USD"})
        req = {"id": rid, "bond": bond, "settlement_date": settle.isoformat()}
        an = analytics(kind, face_f, rate_f, freq, dc, issue, mat, settle, Decimal(ys))
        exp = {"cash_flow_count": len(flows), "w": float(r["w"]), "dirty": float(r["dirty"]),
               "accrued": float(r["accrued"]), "clean": float(r["clean"]), "yield": float(Decimal(ys)),
               "macaulay_duration": float(an["macaulay"]), "modified_duration": float(an["modified"]),
               "convexity": float(an["convexity"])}
        if mode == "yield":
            req["yield"] = float(Decimal(ys))
            exp["source"] = "input"
        else:
            req["price"] = {"value": round(float(r[mode]), 6), "kind": mode}
            exp["source"] = "solved"
        requests.append(req)
        expected[rid] = exp
    for target in (sample_path, expected_path):
        os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
    with open(sample_path, "w", newline="\n") as out:
        json.dump({"requests": requests}, out, indent=2)
        out.write("\n")
    with open(expected_path, "w", newline="\n") as out:
        json.dump({"expected": expected}, out, indent=2)
        out.write("\n")
    return len(requests)


# ------------------------------------------------------------------ selftest
def selftest() -> None:
    """Hand-derived checks of the reference itself (independent of C++)."""
    D = date
    # Actual-day arithmetic across leap day.
    assert actual_days(D(2024, 2, 28), D(2024, 3, 1)) == 2
    assert actual_days(D(2023, 2, 28), D(2023, 3, 1)) == 1
    assert act_365f(D(2024, 1, 1), D(2025, 1, 1)) == Fraction(366, 365)
    assert act_360(D(2024, 2, 29), D(2024, 3, 31)) == Fraction(31, 360)
    # Hand-derived: 2003-11-01 -> 2004-05-01 = 61/365 + 121/366 (not matched to a published example).
    assert act_act_isda(D(2003, 11, 1), D(2004, 5, 1)) == Fraction(61, 365) + Fraction(121, 366)
    # Whole years inside the span count as exactly 1 each.
    assert act_act_isda(D(2021, 1, 1), D(2023, 1, 1)) == 2
    # Same year, leap: 29 days in a 366-day year.
    assert act_act_isda(D(2024, 1, 31), D(2024, 2, 29)) == Fraction(29, 366)
    # 30/360 US.
    assert days_30_360_us(D(2024, 1, 31), D(2024, 2, 29)) == 29
    assert days_30_360_us(D(2023, 2, 28), D(2023, 3, 31)) == 30
    assert days_30_360_us(D(2023, 2, 28), D(2024, 2, 29)) == 360
    assert days_30_360_us(D(2024, 1, 29), D(2024, 3, 31)) == 62
    assert days_30_360_us(D(2024, 2, 28), D(2024, 3, 31)) == 33  # 28 Feb 2024 is not month-end
    # 30E/360.
    assert days_30e_360(D(2024, 1, 29), D(2024, 3, 31)) == 61
    assert days_30e_360(D(2023, 2, 28), D(2023, 3, 31)) == 32
    assert days_30e_360(D(2024, 2, 29), D(2024, 3, 31)) == 31
    # Schedules (hand-derived).
    assert schedule(D(2022, 2, 28), D(2024, 2, 29), 2) == [
        D(2022, 2, 28), D(2022, 8, 31), D(2023, 2, 28), D(2023, 8, 31), D(2024, 2, 29)]
    assert schedule(D(2024, 2, 29), D(2025, 8, 30), 2) == [
        D(2024, 2, 29), D(2024, 8, 30), D(2025, 2, 28), D(2025, 8, 30)]
    assert schedule(D(2023, 12, 30), D(2024, 6, 30), 2) is None  # EOM grid has 31 Dec
    assert schedule(D(2020, 1, 20), D(2022, 1, 15), 2) is None
    assert schedule(D(2023, 12, 30), D(2024, 3, 30), 12) == [
        D(2023, 12, 30), D(2024, 1, 30), D(2024, 2, 29), D(2024, 3, 30)]
    # Cash flows: 5% semiannual, face 100, settle on a coupon date excludes it.
    f = cash_flows("FIXED", Fraction(100), Fraction(5, 100), 2, D(2020, 1, 15), D(2025, 1, 15), D(2023, 1, 15))
    assert [x[0] for x in f] == [D(2023, 7, 15), D(2024, 1, 15), D(2024, 7, 15), D(2025, 1, 15)]
    assert all(x[1] == Fraction(5, 2) for x in f) and [x[2] for x in f] == [0, 0, 0, 100]
    # Pricer, closed-form checks (independent of the pricer's own sum).
    five = dict(freq=2, dc="30360US", issue=D(2020, 1, 15), maturity=D(2025, 1, 15))
    # Par: coupon == yield, on a coupon date -> price = face, accrued 0.
    r = price("FIXED", Fraction(100), Fraction(5, 100), settle=D(2023, 1, 15), y=Decimal("0.05"), **five)
    assert abs(r["dirty"] - 100) < Decimal("1e-30") and r["accrued"] == 0 and r["w"] == 1
    # Par bond mid-period: dirty = face * (1 + i) ** (1 - w); here w = 120/180 = 2/3.
    r = price("FIXED", Fraction(100), Fraction(5, 100), settle=D(2023, 3, 15), y=Decimal("0.05"), **five)
    assert r["w"] == Decimal(2) / Decimal(3)
    assert abs(r["dirty"] - 100 * Decimal("1.025") ** (Decimal(1) / Decimal(3))) < Decimal("1e-30")
    assert abs(r["accrued"] - Decimal("2.5") / 3) < Decimal("1e-30")
    # Zero-coupon on a grid date: face / (1 + y/m) ** (m*T), T = 2.0 years remaining.
    r = price("ZERO", Fraction(1000), Fraction(0), 2, "30360US", D(2020, 1, 15), D(2025, 1, 15),
              D(2023, 1, 15), Decimal("0.06"))
    assert abs(r["dirty"] - 1000 / Decimal("1.03") ** 4) < Decimal("1e-30")
    # 30/360 US non-additivity: accrued uses coupon*(1-w) = 12 * 14/30.
    r = price("FIXED", Fraction(1200), Fraction(12, 100), 12, "30360US", D(2024, 2, 29), D(2024, 3, 31),
              D(2024, 3, 15), Decimal("0.05"))
    assert r["w"] == Decimal(16) / Decimal(30) and abs(r["accrued"] - Decimal("5.6")) < Decimal("1e-30")
    # Analytics: zero-coupon Macaulay duration on a coupon date equals time to maturity.
    z = analytics("ZERO", Fraction(1000), Fraction(0), 2, "30360US", D(2020, 1, 15), D(2025, 1, 15),
                  D(2023, 1, 15), Decimal("0.06"))
    assert abs(z["macaulay"] - Decimal(2)) < Decimal("1e-30")                    # 4 periods / m = 2 years
    assert abs(z["modified"] - 2 / Decimal("1.03")) < Decimal("1e-30")
    assert abs(z["convexity"] - Decimal(2) * Decimal("2.5") / Decimal("1.03") ** 2) < Decimal("1e-30")
    # Central finite differences (dy = 1e-5) of the pricer agree with the closed-form analytics.
    for kind_, rate_ in (("FIXED", Fraction(5, 100)), ("ZERO", Fraction(0))):
        args = (kind_, Fraction(100), rate_, 2, "30360US", D(2020, 1, 15), D(2025, 1, 15), D(2022, 5, 20))
        h = Decimal("0.00001")
        p0 = price(*args, Decimal("0.06"))["dirty"]
        up, dn = price(*args, Decimal("0.06") + h)["dirty"], price(*args, Decimal("0.06") - h)["dirty"]
        a = analytics(*args, Decimal("0.06"))
        assert abs(-(up - dn) / (2 * h * p0) - a["modified"]) < Decimal("1e-8")
        assert abs((up - 2 * p0 + dn) / (h * h * p0) - a["convexity"]) < Decimal("1e-6")
    # Long bond (355 periods): at 40 digits there is no round-off, so finite differences differ from
    # the closed form only by truncation error (~(dy^2/12) * T^4-scale terms).
    args = ("FIXED", Fraction(100), Fraction(4, 100), 12, "30360US", D(2020, 1, 15), D(2050, 1, 15), D(2020, 7, 4))
    h = Decimal("0.00001")
    y0 = Decimal("0.03")
    p0, up, dn = (price(*args, y)["dirty"] for y in (y0, y0 + h, y0 - h))
    a = analytics(*args, y0)
    assert abs(-(up - dn) / (2 * h * p0) - a["modified"]) < Decimal("1e-6")
    assert abs((up - 2 * p0 + dn) / (h * h * p0) - a["convexity"]) < Decimal("1e-5")
    print("reference selftest OK")


def main(argv) -> int:
    if len(argv) >= 2 and argv[1] == "selftest":
        selftest()
        return 0
    writers = {
        "daycount-fixtures": write_daycount_fixtures,
        "schedule-fixtures": write_schedule_fixtures,
        "cashflow-fixtures": write_cashflow_fixtures,
        "pricing-fixtures": write_pricing_fixtures,
        "analytics-fixtures": write_analytics_fixtures,
    }
    if len(argv) == 4 and argv[1] == "cli-sample":
        n = write_cli_sample(argv[2], argv[3])
        print(f"wrote {n} requests to {argv[2]} and expectations to {argv[3]}")
        return 0
    if len(argv) == 3 and argv[1] in writers:
        n = writers[argv[1]](argv[2])
        print(f"wrote {n} rows to {argv[2]}")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
