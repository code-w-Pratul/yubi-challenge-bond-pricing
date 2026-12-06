# YubiBond Engine: Submission

## 1 Submission Header

- Project: YubiBond Engine, a deterministic bond pricing engine in C++20.
- Challenge: Yubi Engineering Campus Challenge, Problem 1 (High-Precision Bond Pricing Engine).
- Author / team: (to be filled in by the submitter)
- Run: `./run.sh` builds, tests and runs the sample. Dependencies (GoogleTest, nlohmann/json, Google Benchmark) are pinned by commit.
- Status: no git commits yet. Everything below was run on one Windows 11 machine with MSYS2 GCC 16.2.0 and Clang 23.1.3. Linux and Docker are untested.

## 2 Problem Definition

Price fixed-rate bullet and zero-coupon bonds under five day-count conventions, return explicit errors instead of guessed numbers, invert a market price to a yield, and report duration and convexity. Not covered: stub periods, business-day calendars, yield curves, other instruments, concurrency. The README lists 20 limitations.

## 3 Solution Approach with use case

One master formula: `w` = remaining fraction of the coupon period, `dirty = sum CF_k / (1+y/m)^(k+w)`, `accrued = coupon(1-w)`, `clean = dirty - accrued`. Yield comes from bracketed bisection on that same function.

Use case: an analyst holds a clean quote of 97.208466 for a 5% semiannual bond maturing 2031-05-15 (30E/360), settling 2024-08-20. The CLI returns yield 5.49999997%, dirty 98.52791044, accrued 1.31944444, modified duration 5.55699749, with solver status `Converged` in 43 iterations.

## 4 User Interface Design

`yubi_cli <input.json>` reads requests (a bond, a settlement date, and either a yield or a price with an explicit clean/dirty kind) and prints JSON. Unknown fields and malformed values are rejected, not ignored. Exit code 0: all succeeded; 1: some request failed (all results still printed); 2: unusable file. Output is rounded only when printed.

## 5 System Architecture and Technical Approach

Ten modules (domain, conventions, validation, schedule, cashflows, pricing, yield_solver, analytics, engine, io), each with a contract comment. Expected failures return `Result` or a status enum, never exceptions. Schedules are generated backward from maturity, with every date derived from the maturity anchor so month-end clamping cannot drift. Date work is done once in `prepare_pricing`; the solver only repeats arithmetic.

An independent Python pricer (exact fractions, 40-digit decimals, standard library only) generates 7,988 reference rows for day counts, schedules, cash flows, pricing and analytics. The C++ matches them (worst relative difference 3.6e-15 for prices).

## 6 Invariants, Concurrency and Edge Conditions

Tested: price strictly decreasing in yield, increasing in coupon; dirty = clean + accrued; principal paid once; zero-coupon has no coupon flows; price-to-yield-to-price round trips, including yields from -199.99% to 90,000%; zero-coupon Macaulay duration equals time to maturity on a coupon date; analytics agree with central finite differences (dy = 1e-5); bit-identical repeated runs.

Edge cases: leap days, month ends, settlement on a coupon date, matured bonds, stubs, and an invalid-input matrix, each with a distinct error code. All 180 tests pass, also under ASan and UBSan (Clang, Windows).

Concurrency: none; the engine is single-threaded by design.

## 7 Empirical Benchmarks and Performance Metrics

Release build, GCC 16.2.0, `-O3`, Intel i5-1135G7, Windows 11, 10 repetitions after warm-up. Mean wall-clock time (full data in `docs/benchmark-results.md`):

| Workload | Mean | CV |
|---|---|---|
| Price one 10-flow bond | 197.9 ns | 3.2% |
| Same, including schedule generation | 742.8 ns | 3.0% |
| Batch of 1,000 mixed bonds | 2.062 ms | 4.8% |
| 100 monthly bonds, 40-99 years | 1.812 ms | 6.2% |

The process was not pinned and the real CPU clock was not measured.

## 8 Trade-off Analysis and Scalability Limits

- Double precision, not decimal arithmetic: fast, but results are not guaranteed bit-identical across compilers.
- Bisection only: robust and bracketed, slower than Newton.
- Stubs are rejected and the end-of-month rule is fixed, which keeps the schedule simple and explainable.
- Known deviation: 30/360 US February rules are applied without an end-of-month condition.
- Scale was measured only up to 1,000 bonds per batch and 1,188 periods per bond on one machine; no scaling beyond that is claimed.

## 9 AI Assistance Audit Log

This project was built with an AI assistant. `AI_AUDIT.md` is an empty template for the author to complete with real incidents; no entries are pre-filled here.
