# AI Assistance Audit Log

**Status: drafted by the AI assistant from its own working log, for the candidate to verify.**
Every incident below happened in this project and has evidence (a test, a file, or a command result)
you can check. Delete any entry you cannot confirm, and add your own. Nothing here is invented.

## 1. Declaration

| Question | Answer |
|---|---|
| AI tool(s) and model(s) | Kiro IDE agent. Model setting "Auto": the service selects the model; the underlying model name was not shown. |
| Used for | Nearly all C++ code, tests, the Python reference pricer, CMake/Docker/CI files, benchmarks and documentation, written phase by phase under rules set by the candidate. |
| Written by the candidate without AI | Phase plan, rules and acceptance criteria; the decisions on conventions; review. *(Candidate: correct this row.)* |
| Review | *(Candidate: describe how you reviewed each phase.)* |
| AI output used without running it | `Dockerfile` and `.github/workflows/ci.yml` were written without Docker or Linux available; they are verified only by the GitHub Actions run after pushing. |

## 2. Incident log

| # | What the AI produced | What was wrong | How it was found | Evidence | Fix |
|---|---|---|---|---|---|
| 1 | `discounted_sum` in `src/pricing/pricing.cpp` (and the same loop in `analytics.cpp`) | For a fixed bond with coupon rate 0, zero-amount flows gave `0 / pow(0.01, e)`; `pow` underflowed to 0 at the solver's lowest bracket point, so `0/0 = NaN` and a valid price (647.23 on face 1000, ~3% yield) returned `NumericalFailure`. | An out-of-sample run of 100,000 generated requests (`scripts/make_scale_input.py`) produced one `NumericalFailure`; the failing request was isolated and reproduced. | Test `YieldSolver.ZeroRateFixedBondDoesNotProduceNaNAtExtremeLowYield` (failed before the fix, passes after; checks the yield against a closed form). | Skip zero-amount flows in both sums (they contribute exactly 0). |
| 2 | Finite-difference convexity check with a fixed tolerance of 1e-4 (`tests/test_analytics.cpp`) | Failed on a 30-year monthly bond (355 periods) by 4.8e-4. The analytics were correct (they match the independent Python reference to <1e-15); the tolerance ignored round-off, which grows with the number of periods and is divided by `dy^2 = 1e-10`. | The test failed; the AI printed per-case differences and diagnosed noise rather than widening blindly. | Header comment and `ConvexityFdTolerance` in `tests/test_analytics.cpp`; Python selftest checks the same bond at 40 digits. | Tolerance derived from a round-off model. |
| 3 | 30/360 US day count in `src/conventions/day_count.cpp`, described as the standard convention | The February rules are applied unconditionally; the source checked (Wikipedia, citing ISDA 2006 and Mayle 1993) makes them conditional on an end-of-month bond. | Found when sourcing claims while writing the README. | "KNOWN DEVIATION" comment in `include/yubi/conventions/day_count.hpp`; README limitation 6. | Documented, not changed (needs a convention decision). |
| 4 | Test named `PublishedIsdaExample` | No published source for the example could be found; the claim was unsupported. | Checking sources for the docs. | Now `ActActIsda.HandDerivedTwoYearSpanExample` in `tests/test_day_count.cpp`. | Relabelled as hand-derived. |
| 5 | Benchmark workload described as pricing "10 cash flows" | The bond actually had 4 remaining flows; the report would have mis-described what was measured. | The first generated benchmark report printed the counter `cash_flows = 4`. | `bench/bench_pricing.cpp` reference bond settlement moved to 2020-03-15; counters `coupon_periods` and `cash_flows` now in the report. | Fixed the workload, discarded the first run's numbers. |
| 6 | `ASAN_OPTIONS=detect_leaks=1` in the `asan` preset | LeakSanitizer does not exist on Windows; every test aborted. | `ctest --preset asan` failed while the test binary run directly passed. | `CMakePresets.json` `asan` test preset. | Option removed. |
| 7 | First-run `./run.sh` relied on `git clone` of dependencies | First configure took 6 to 8 minutes, breaking the 3-minute one-command rule. | Timed clean-checkout runs (394 to 497 s). | `CMakeLists.txt` now uses `URL` + `URL_HASH SHA256`; clean run 68 s. | Switched to hash-verified archives. |

## 3. Claims verified or refuted

| Claim | Verified how | Result |
|---|---|---|
| Day-count section letters (ISDA 2006 s.4.16 b, d, e, f, g) | Compared with Wikipedia's "Day count convention" citations | consistent; primary ISDA text not read |
| `days_from_civil` follows Hinnant's published algorithm | Compared code with howardhinnant.github.io/date_algorithms.html | true |
| Date constants (e.g. 2000-01-01 = 10957) | Python `date.toordinal() - 719163` | true |
| "GCC >= 11 / Clang >= 14 work" (earlier comment) | never tested | removed |

## 4. Instructions that mattered

| Instruction | Effect |
|---|---|
| "Tests must not use the implementation as its own oracle" | Led to the independent Python pricer and 7,988 reference rows. |
| "Never invent benchmark numbers" | Report is generated from raw JSON; caught incident 5. |
| "Stop after each phase and report honestly" | Mistakes were surfaced phase by phase instead of at the end. |

## 5. Not delegated / not possible for the AI

Running Docker or Linux locally; choosing between convention readings that change results (incident 3); creating
the GitHub repository and pushing.

## 6. Sign-off

I confirm the entries above are accurate. Name: ____________________ Date: ____________________
