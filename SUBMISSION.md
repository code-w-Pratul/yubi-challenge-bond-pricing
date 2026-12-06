# Submission

**Problem Number & Title:** Problem 1 – High-Precision Bond Pricing Engine

**Candidate Name:** Pratul Santosh Singh

**Institution & Roll Identifier:** Vellore Institute of Technology | 23BCE10290

**GitHub Repository Link:** https://github.com/code-w-Pratul/yubi-challenge-bond-pricing

**Target Commit Hash:** submitted to the campus coordinator (a commit cannot contain its own hash)

## 1. Problem Definition

Deterministically price fixed-rate and zero-coupon bonds (dirty, accrued, clean), solve yield from a quote, and report duration and convexity. Conventions must be exact; invalid input must fail explicitly, never with a plausible wrong number.

## 2. Solution Approach with usecase

1. The user writes JSON requests: bond terms, a settlement date, and either a yield or a clean/dirty price.
2. `yubi_cli` validates the request, builds the schedule backward from maturity, then prices or solves.
3. It prints one JSON result per request, with either a status or an explicit error code.

Use case: a 5% semiannual bond (30E/360, maturity 2031-05-15) quoted at clean 97.208466 for settlement 2024-08-20 returns yield 5.49999997%, dirty 98.52791044, accrued 1.31944444 and modified duration 5.557, `Converged` in 43 iterations.

Trade-offs: stub periods are rejected, not guessed. Bisection trades speed for guaranteed convergence. Arithmetic is double precision, rounded only at output.

## 3. User Interface Design

A JSON command-line tool that rejects unknown fields. Exit codes: 0 = all succeeded, 1 = some failed (all results printed), 2 = unusable input. The one command is `docker build -t yubibond . && docker run --rm yubibond`; natively it is `./run.sh`.

## 4. System Architecture & Technical Approach

The model: `w = DC(settle,next)/DC(prev,next)`, `dirty = Σ CF_k/(1+y/m)^(k+w)`, `accrued = coupon·(1−w)` and `clean = dirty − accrued`, under five day counts (ACT/365F, ACT/360, ACT/ACT ISDA, 30/360 US, 30E/360).

There are ten C++20 modules, each with a contract comment. Failures return `Result<T>` or a status enum, never exceptions.
- `Date` and `Bond` exist only through validating factories.
- Schedule dates derive from the maturity anchor, so month-end clamping cannot drift.
- Date work happens once in `PricingSetup`; the solver only repeats arithmetic.
- Bisection is valid because price strictly decreases in yield. The bracket expands to fixed bounds, and the solver stops on relative tolerances.

## 5. Invariants, Concurrency & Edge Conditions

There are 181 tests. Expected values come from closed forms or an independent Python pricer (exact fractions), never from the C++. The C++ matches 7,988 reference rows (worst price difference 3.6e-15 relative).

Invariants: price strictly decreasing in yield; dirty = clean + accrued; principal paid once; price→yield→price round trips; zero-coupon duration equals maturity; analytics match finite differences; output is deterministic across runs.

Edge cases: leap days, month ends, coupon-date settlement, matured bonds, stubs, extreme yields, unreachable prices, and an invalid-input matrix. All tests also pass under ASan and UBSan.

Concurrency: none; the engine is single-threaded by design.

## 6. Empirical Benchmarks & Performance Metrics

Intel i5-1135G7, Windows 11, GCC 16.2 `-O3`, Google Benchmark, 10 repetitions, synthetic bonds, mean wall-clock:

| Workload | Mean | CV |
|---|---|---|
| Price one 10-flow bond | 197.9 ns | 3.2% |
| Plus schedule generation | 742.8 ns | 3.0% |
| 1,000 mixed bonds | 2.062 ms | 4.8% |
| 100 bonds, 40–99 years | 1.812 ms | 6.2% |

End to end, on randomized out-of-sample requests: 10,000 requests took 0.43–0.58 s (44 MB peak); 100,000 took 4.15–4.93 s (389 MB). A clean-checkout `./run.sh` took 68 s. Only min/median/max were measured, not latency percentiles.

## 7. Trade-Off Analysis & Scalability Limits

Time grows linearly: about 43 µs per request end to end versus about 2 µs for pricing alone, so JSON handling likely dominates (inferred, not profiled).

At 10× scale the bottleneck is memory: the whole input and output are held as JSON documents, about 3.9 KB per request. The fix would be to stream NDJSON one request at a time, then use a thread pool, since requests are independent and the engine has no shared state.

## 8. AI Assistance Audit Log

Engine: Kiro IDE agent (model "Auto", chosen by the service); it wrote most code, tests and docs under my rules, which I reviewed.

Flawed outputs:
- **NaN pricing bug (fixed):** its pricing loop produced `0/0 = NaN` for zero-coupon-rate bonds once `pow` underflowed at extreme bracket yields, so a valid quote failed. A 100,000-request out-of-sample run exposed it. Zero-amount flows are now skipped, with a regression test.
- **Tolerance too tight (fixed):** its convexity finite-difference tolerance failed on a 355-period bond. The cause was round-off, so the tolerance now follows a noise model.
- **Convention presented as standard (documented):** it presented an unconditional 30/360 US February rule as standard. This is now documented as a deviation.

More entries are in `AI_AUDIT.md`.
