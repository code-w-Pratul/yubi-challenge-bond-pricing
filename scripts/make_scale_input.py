#!/usr/bin/env python3
"""Writes a large, varied request file for end-to-end CLI scale tests. Standard library only.

Usage: python scripts/make_scale_input.py N out.json

Bonds are generated deterministically (fixed seed): random issue year, tenor 1-30 years, all four
frequencies, all five day counts, coupon 0-12%, 10% zero-coupon, settlement anywhere in the bond's
life, and every third request gives a clean or dirty price instead of a yield (so the solver runs).
Issue and maturity share month and day (day <= 28), so most bonds are regular. Exception: a maturity on
28 February of a non-leap year is a month end, which turns on the end-of-month rule and makes such bonds
stubs (rejected by design). This is a workload generator, not a test oracle.
"""
import json
import random
import sys
from datetime import date, timedelta

DAY_COUNTS = ["ACT/365F", "ACT/360", "ACT/ACT ISDA", "30/360 US", "30E/360"]


def main(n: int, path: str) -> None:
    rng = random.Random(20261206)
    requests = []
    for i in range(n):
        month, day = rng.randint(1, 12), rng.randint(1, 28)
        issue_year, tenor = rng.randint(1995, 2030), rng.randint(1, 30)
        issue, maturity = date(issue_year, month, day), date(issue_year + tenor, month, day)
        settle = issue + timedelta(days=rng.randrange((maturity - issue).days))
        zero = i % 10 == 9
        bond = {"type": "zero_coupon" if zero else "fixed",
                "face_value": rng.choice([100, 1000, 1000000]),
                "frequency": rng.choice([1, 2, 4, 12]),
                "issue_date": issue.isoformat(), "maturity_date": maturity.isoformat(),
                "day_count": rng.choice(DAY_COUNTS), "currency": "INR"}
        if not zero:
            bond["coupon_rate"] = round(rng.uniform(0.0, 0.12), 4)
        req = {"id": f"scale-{i}", "bond": bond, "settlement_date": settle.isoformat()}
        if i % 3 == 2:
            # A plausible quote: roughly face * 0.6 .. 1.4 (may be unreachable for some bonds, which
            # then report Unbracketed: a legitimate, explicit outcome).
            req["price"] = {"value": round(bond["face_value"] * rng.uniform(0.6, 1.4), 6),
                            "kind": rng.choice(["clean", "dirty"])}
        else:
            req["yield"] = round(rng.uniform(-0.01, 0.15), 6)
        requests.append(req)
    with open(path, "w", newline="\n") as out:
        json.dump({"requests": requests}, out)
    print(f"wrote {n} requests to {path}")


if __name__ == "__main__":
    main(int(sys.argv[1]), sys.argv[2])
