# YubiBond Engine

A small, deterministic, convention-aware bond pricing engine in C++20, built for the Yubi Engineering Campus
Challenge, Problem 1 (High-Precision Bond Pricing Engine).

Status: everything below was built and run on one Windows 11 machine (MSYS2 GCC 16.2.0 and Clang 23.1.3).
Linux and the Docker image are exercised by the GitHub Actions workflow (`.github/workflows/ci.yml`), which
passed on commit `0610dbf`; see the Actions tab. See [Limitations](#limitations) and
[What has and has not been verified](#what-has-and-has-not-been-verified) before relying on any claim.

## What it does

Given a fixed-rate bullet bond or a zero-coupon bond, a settlement date, and either a yield or a market price:

1. validates every input and rejects bad ones with an explicit error (never a guessed number);
2. generates the coupon schedule backward from maturity (irregular first periods are rejected);
3. lists the future cash flows after settlement;
4. prices the bond: `w`, dirty price, accrued interest, clean price;
5. if given a price, solves for the yield by bracketed bisection and reports a status, iteration count and residual;
6. computes Macaulay duration, modified duration and convexity.

A command-line program, `yubi_cli`, reads a JSON file of requests and prints a JSON result per request.

### The pricing formula

For settlement date `s`, yield `y`, frequency `m`, `i = y/m`:

```
w       = DC(s, next coupon) / DC(previous coupon, next coupon)
dirty   = SUM_k CF_k / (1 + i)^(k + w)          k = 0 is the next coupon
accrued = coupon * (1 - w)                      coupon = face * rate / m
clean   = dirty - accrued
```

A coupon falling on the settlement date is excluded (so `w = 1` and accrued is 0). Details, assumptions and three
worked examples with hand arithmetic are in [docs/pricing.md](docs/pricing.md); duration and convexity are in
[docs/analytics.md](docs/analytics.md).

## The one command

With Docker (the intended evaluation path):

```
docker build -t yubibond . && docker run --rm yubibond
```

The image build configures, compiles and runs all tests (a failing test fails the build); `docker run` then
re-runs the tests and prices `data/sample_bonds.json`. To price your own file:
`docker run --rm -v "$PWD/my:/data" yubibond ./run.sh /data/requests.json`.
**Verification:** Docker was not available on the development machine. The image is built and run by the `docker`
job in `.github/workflows/ci.yml` on GitHub's `ubuntu-24.04` runners. Workflow run #1 (commit `0610dbf`) completed
successfully, including that job, the native GCC and Clang builds and the ASan/UBSan jobs, in 2 min 1 s
for the whole workflow (jobs run in parallel). See the repository's Actions tab for the logs of later commits.

Without Docker, from a clean checkout:

```
./run.sh                 # or: ./run.sh path/to/requests.json
```

It configures the `release` preset, builds the library, CLI and tests, runs all tests with `ctest`, then runs
`yubi_cli` on the sample (or the given file) and prints the result. It exits non-zero if any step fails.

**Verified:** from a fresh copy of the repository files (no `build/` directory) in MSYS2's UCRT64 shell on
Windows 11, with CMake 4.5.1, Ninja 1.13.2 and GCC 16.2.0: all tests passed and the sample printed 8 of 8 requests
OK in **68 seconds** end to end (configure 18 s, including downloading the three pinned archives). The invocation was
`C:\msys64\usr\bin\bash.exe -lc "./run.sh"` with `MSYSTEM=UCRT64`, `MSYS2_PATH_TYPE=inherit`, `CHERE_INVOKING=1`
and the directory containing `cmake` and `ninja` on `PATH`. Git Bash does not work with this MSYS2 GCC on the test
machine (its bundled DLLs shadow the compiler's). Linux is run only by the CI workflow (`native` job, GCC and Clang).

## Sample input and output

Two of the eight requests in `data/sample_bonds.json`, run with `build/dev/yubi_cli` (exit code 0). The first
prices a bond at a given yield; the second solves the yield from a clean price.

Input:

```json
{
  "requests": [
    {
      "id": "fixed-semiannual-mid-period",
      "bond": {
        "type": "fixed",
        "face_value": 100,
        "coupon_rate": 0.05,
        "frequency": 2,
        "issue_date": "2020-01-15",
        "maturity_date": "2025-01-15",
        "day_count": "30/360 US",
        "currency": "USD"
      },
      "settlement_date": "2023-03-15",
      "yield": 0.06
    },
    {
      "id": "solve-from-clean-price",
      "bond": {
        "type": "fixed",
        "face_value": 100,
        "coupon_rate": 0.05,
        "frequency": 2,
        "issue_date": "2021-05-15",
        "maturity_date": "2031-05-15",
        "day_count": "30E/360",
        "currency": "USD"
      },
      "settlement_date": "2024-08-20",
      "price": { "value": 97.208466, "kind": "clean" }
    }
  ]
}
```

Output:

```json
{
  "results": [
    {
      "id": "fixed-semiannual-mid-period",
      "status": "ok",
      "currency": "USD",
      "settlement_date": "2023-03-15",
      "cash_flow_count": 4,
      "pricing": { "w": 0.666666666667, "dirty": 99.11321153, "accrued": 0.83333333, "clean": 98.2798782 },
      "yield": { "value": 0.06, "source": "input" },
      "analytics": { "macaulay_duration": 1.76056904, "modified_duration": 1.70929033, "convexity": 3.82701308 }
    },
    {
      "id": "solve-from-clean-price",
      "status": "ok",
      "currency": "USD",
      "settlement_date": "2024-08-20",
      "cash_flow_count": 14,
      "pricing": { "w": 0.472222222222, "dirty": 98.52791044, "accrued": 1.31944444, "clean": 97.208466 },
      "yield": { "value": 0.0549999997, "source": "solved" },
      "analytics": { "macaulay_duration": 5.70981492, "modified_duration": 5.55699749, "convexity": 37.08967613 },
      "solver": { "status": "Converged", "iterations": 43, "expansions": 0, "residual": 5.945821612840518e-11 }
    }
  ],
  "summary": { "total": 2, "ok": 2, "failed": 0 }
}
```

(The real output is pretty-printed over more lines; objects are shown compactly here for length. The values are
copied from a real run.) The solved yield `0.0549999997` differs slightly from the 5.5% used to generate the
sample price; that is consistent with the price having been rounded to 6 decimals.

### Input format

Top level: `{ "requests": [ ... ] }`, a non-empty array. Each request has `id` (optional), `bond`,
`settlement_date`, and exactly one of `yield` or `price` (`{ "value": number, "kind": "clean" | "dirty" }`),
plus an optional `solver` object. Bond fields: `type` (`fixed` or `zero_coupon`), `face_value`, `coupon_rate`
(a decimal: 0.05 means 5%; required for `fixed`), `frequency` (1, 2, 4 or 12), `issue_date`, `maturity_date`
(`YYYY-MM-DD`), `day_count` (`ACT/365F`, `ACT/360`, `ACT/ACT ISDA`, `30/360 US`, `30E/360`), `currency`.
Unknown fields, wrong types and malformed dates are rejected (`InvalidRequest`), never ignored. The full
contract is in the header comment of `include/yubi/io/json_io.hpp`.

### CLI exit codes

| Code | Meaning |
|---|---|
| 0 | every request succeeded |
| 1 | the file was read and results printed, but at least one request failed (see each result's `error`) |
| 2 | fatal: wrong usage, unreadable file, or invalid top-level JSON; nothing is printed on stdout |

Error codes that appear in results: `InvalidRequest`, `InvalidDate`, `InvalidInput`, `NonFinite`,
`InvalidFaceValue`, `InvalidCouponRate`, `InvalidFrequency`, `InvalidDateOrder`, `InvalidCurrency`,
`InconsistentBondType`, `SettlementBeforeIssue`, `MaturedBond`, `InvalidPrice`, `InvalidYield`,
`UnsupportedStub`, `NumericalFailure`, `OutOfRange`, and the solver statuses `Unbracketed` and
`MaxIterations`. Every name above appears in at least one test assertion (checked with a text search of
`tests/`). That shows a test mentions the code, not that each one is reachable from the CLI: for example
JSON cannot carry NaN or infinity, so `NonFinite` is exercised only by library-level tests.

## Supported and unsupported conventions

| Area | Supported | Not supported (rejected or absent) |
|---|---|---|
| Instruments | fixed-rate bullet, zero-coupon | floating rate, amortizing, callable, inflation-linked |
| Frequency | 1, 2, 4, 12 | anything else (`InvalidFrequency`) |
| Day count | ACT/365F, ACT/360, ACT/ACT ISDA, 30/360 US, 30E/360 | ACT/ACT ICMA, ACT/ACT AFB, 30E/360 ISDA, ACT/365L, others |
| Schedule | regular periods, generated backward from maturity | stub (short/long) first or last periods: rejected as `UnsupportedStub` |
| End of month | if maturity is the last day of its month, every coupon date is a month end; otherwise the maturity day is kept, clamped in short months | a per-bond end-of-month flag |
| Settlement | on a coupon date or inside a period; coupon on the settlement date is excluded | before issue (`SettlementBeforeIssue`), on or after maturity (`MaturedBond`), ex-coupon periods |
| Yield | one flat periodic-compounding yield, compounding frequency = coupon frequency | other compounding conventions, yield curves, spreads |
| Calendars | none: dates are unadjusted | business-day calendars, holidays, date rolling |
| Dates | proleptic Gregorian, years 1 to 9999 | time zones, times of day |

## Limitations

**Conventions and scope**

1. Only fixed-rate bullet and zero-coupon bonds; no other instruments, no yield curves, no calendars.
2. Stub periods are rejected. The issue date must lie exactly on the grid anchored at maturity. A zero-coupon
   bond's issue date must also be on that grid (it supplies the period grid for the exponent `k + w`).
3. The end-of-month rule is fixed. A bond maturing on 30 June whose coupons fall on the 30th (30 June / 30
   December) is rejected, because its grid is 30 June / 31 December.
4. Settlement on the maturity date is an error (`MaturedBond`), not only settlement after it. This goes one step
   beyond the requirement ("settlement after maturity") and is a documented assumption.
5. No ex-coupon period. Settlement before the issue date is rejected (no when-issued trading).
6. **30/360 US February rules are applied unconditionally.** Wikipedia's summary of the convention makes the two
   February rules conditional on the bond paying on month ends (EOM). `year_fraction` sees only two dates, so it
   applies them always. For a bond with coupons on the 28th and a period starting on 28 February of a non-leap
   year, this differs from the EOM-conditional reading (by 2 days in the simple case; worked by hand, not
   checked against another implementation). The primary ISDA and SIFMA texts were not consulted.
7. For ACT/ACT ISDA, `w` is a ratio of year fractions, not of raw day counts. For 30/360 conventions the day
   count is not additive around month ends, so `accrued = coupon * (1 - w)` can differ from
   `coupon * DC(prev, settle) / DC(prev, next)` (example in `docs/pricing.md`). The `coupon * (1 - w)` form is
   the one implemented.
8. Duration `tau_k = (k + w) / m` is measured on the coupon-period grid, not as a day-count year fraction from
   settlement. Analytics are derivatives of the dirty price with respect to the periodic yield; clean-price
   sensitivity, DV01 and key-rate measures are not provided.
9. The coupon rate has no upper bound: `5` instead of `0.05` is accepted as 500%. A fixed bond with coupon rate 0
   is accepted and produces zero-valued coupons.
10. Currency is a label (1 to 8 letters or digits). There is no currency list and no conversion.

**Numerics**

11. All arithmetic is IEEE double, not decimal. Results are repeatable for the same binary (tested by repeated
    runs) but are not guaranteed bit-identical across compilers, optimization levels or platforms, because
    `std::pow` and summation order can differ.
12. Summation is plain left to right with no compensation. Round-off grows with the number of periods (see the
    finite-difference tolerances in `tests/test_analytics.cpp`).
13. The yield solver is bisection only (Newton was optional and is not implemented). It searches yields from
    `-m * (1 - 1e-12)` up to 1000 (100,000%). `Unbracketed` means no yield in that range reproduces the price,
    not that none exists. A clean price at or below 0 is invalid input, which can happen at extreme yields when
    the dirty price is smaller than the accrued interest.
14. Output is rounded only when printed (8 decimals for prices and analytics, 12 for `w`, 10 for yield); the solver
    `residual` is printed unrounded and may differ in its last digits between platforms.

**Process and verification**

15. Tested locally on one machine and operating system (Windows 11) with two compilers. Linux and the Docker image
    are exercised only by the GitHub Actions workflow; macOS and MSVC are not tested anywhere. The Docker image's
    apt packages are not version-pinned (the base image is pinned by digest). The `release` preset (used by
    `./run.sh` and Docker) does not treat warnings as errors, so an unfamiliar compiler cannot fail the build on a
    new warning; `dev` and `asan` keep `-Werror`.
16. ASan and UBSan ran only with Clang 23.1.3 on Windows. LeakSanitizer is unavailable there, so memory leaks were
    not checked. The sanitizer build is not part of `./run.sh`.
17. The Python reference pricer is independent code (different language, exact fractions, 40-digit decimals, no
    shared logic), but it was written under the same reading of the specification as the C++. A shared
    misreading of a convention would not be caught by comparing the two.
18. Benchmarks come from one unpinned run on one machine. The CPU clock during the run was not measured. The
    environment-capture script (`scripts/collect_env.ps1`) and the run script (`scripts/run_benchmarks.ps1`) are
    Windows PowerShell only.
19. There is no fuzzing and no property-based testing framework. During development I checked that tests catch
    bugs by deliberately editing the source (dozens of edits across the phases, each followed by a test run;
    a few did not compile or turned out to be no-ops and were redone). This was manual, is not an automated
    mutation test, and the temporary scripts were not kept in the repository, so it cannot be reproduced from it.
20. No concurrency or parallelism (out of scope). The first configure needs network access (it downloads three
    SHA-256-checked archives from github.com).
21. The whole input file and all results are held in memory as JSON documents: about 3.9 KB per request (389 MB
    peak for 100,000 requests; see [Scale run](#scale-run-end-to-end)). Very large batches need more memory, not just
    more time.
22. A maturity on 28 February of a non-leap year is a month end, so the end-of-month rule puts all coupons on month
    ends; an issue date on the 28th of another month is then rejected as a stub. In the 100,000-request scale run,
    60 requests were rejected for exactly this reason.

## Pinned versions

| Item | Version | Exact pin | How the pin was resolved |
|---|---|---|---|
| GoogleTest | v1.15.2 | archive of commit `b514bdc8…` , SHA-256 `9257316d…8baa64` | `git ls-remote --tags`; hash computed from the download |
| nlohmann/json | v3.11.3 | release asset `json.tar.xz`, SHA-256 `d6c65aca…81757d` | release page; hash computed from the download |
| Google Benchmark (benchmarks only) | v1.9.4 | archive of commit `eddb0241…`, SHA-256 `55808319…aa6122` | `git ls-remote --tags` (peeled); hash computed from the download |
| Docker base image | `ubuntu:24.04` | index digest `sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391` | Docker Hub API, 2026-12-06 |
| CI checkout action | `actions/checkout` v4.2.2 | commit `11bd71901bbe5b1630ceea73d27597364c9af683` | `git ls-remote --tags` |
| Language | C++20 | `CMAKE_CXX_STANDARD 20` | |
| CMake | declared minimum 3.20 | tested with 4.5.1 only | |
| Python (reference pricer, report script) | 3.x, standard library only | tested with 3.12.2 | |

Full hashes are in `CMakeLists.txt`; CMake refuses a download whose SHA-256 differs. Tested toolchains: GCC 16.2.0
(MSYS2 UCRT64), Clang 23.1.3 (MSYS2 CLANG64), Ninja 1.13.2. No other dependencies.

## Build, test, run

Presets (`CMakePresets.json`): `dev` (Debug), `release`, `asan` (Debug with ASan and UBSan), `bench` (Release with
benchmarks, tests off). All use Ninja and `-Wall -Wextra -Wpedantic`; all except `release` add `-Werror`.

```
cmake --preset dev
cmake --build --preset dev
ctest --preset dev                       # 181 tests
build/dev/yubi_cli data/sample_bonds.json
```

Verified on Windows with `PATH` containing the compiler's `bin` directory, CMake and Ninja. If the default compiler
is older than C++20, set `-DCMAKE_CXX_COMPILER=...`.

### Sanitizers

```
cmake --preset asan -DCMAKE_CXX_COMPILER=C:/msys64/clang64/bin/clang++.exe -DCMAKE_C_COMPILER=C:/msys64/clang64/bin/clang.exe
cmake --build --preset asan
ctest --preset asan
```

Verified with Clang 23.1.3 (MSYS2 `clang64`, whose `bin` directory must be on `PATH` for the runtime DLLs): all 181
tests pass with no findings. The MSYS2 GCC has no sanitizer runtimes and cannot build this preset. These commands
were run with the dependency sources reused from an earlier build via `-DFETCHCONTENT_SOURCE_DIR_*`, which only
avoids the download.

### Reference data and the Python pricer

`scripts/reference_pricer.py` (standard library only) is the independent oracle. `python scripts/reference_pricer.py selftest`
runs its own hand-derived checks. It regenerates the fixtures in `tests/data/` and the sample:

```
python scripts/reference_pricer.py daycount-fixtures  tests/data/daycount_reference.csv    # 2,480 rows
python scripts/reference_pricer.py schedule-fixtures  tests/data/schedule_reference.csv    # 1,680 rows
python scripts/reference_pricer.py cashflow-fixtures  tests/data/cashflow_reference.csv    #   168 rows
python scripts/reference_pricer.py pricing-fixtures   tests/data/pricing_reference.csv     # 2,440 rows
python scripts/reference_pricer.py analytics-fixtures tests/data/analytics_reference.csv   # 1,220 rows
python scripts/reference_pricer.py cli-sample data/sample_bonds.json tests/data/sample_expected.json
```

Each of these was regenerated and compared byte for byte with the committed file (identical). Day-count, schedule,
cash-flow, pricing and analytics fixtures are compared with the C++ in `tests/test_*_reference.cpp`; the pricing
fixture is also fed back into the yield solver (4,880 solves).

### Benchmarks

```
cmake --preset bench
cmake --build --preset bench
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/run_benchmarks.ps1
```

The script captures the environment by running commands, runs the four workloads (10 repetitions, 0.5 s warm-up,
1.0 s minimum time), and writes `docs/benchmark-results.md` from the raw JSON. Results and environment are in
[docs/benchmark-results.md](docs/benchmark-results.md). On this machine: pricing one 10-flow bond 197.9 ns mean
wall-clock; including schedule generation 742.8 ns; a batch of 1,000 mixed bonds 2.062 ms; 100 long monthly bonds
1.812 ms (details, spread and caveats in that file). Workloads are defined in the header comment of
`bench/bench_pricing.cpp`.

### Scale run (end to end)

`python scripts/make_scale_input.py N file.json` writes N randomized, out-of-sample requests (fixed seed; random
issue year, tenor 1 to 30 years, all frequencies and day counts, 10% zero-coupon, every third request solves the
yield from a clean or dirty price). Timed with the Release `yubi_cli` on the benchmark machine, 3 runs each:

| Requests | Input size | Wall time | Per request | Peak working set | Results |
|---|---|---|---|---|---|
| 10,000 | 2.7 MB | 0.43 to 0.58 s | 43 to 58 us | 44.5 MB | 9,991 ok; 5 `UnsupportedStub`, 4 `Unbracketed` |
| 100,000 | 27.4 MB | 4.15 to 4.93 s | 41 to 49 us | 388.9 MB | 99,898 ok; 60 `UnsupportedStub`, 42 `Unbracketed` |

Every failure was inspected: all `UnsupportedStub` requests mature on 28 February of a non-leap year (limitation
22), and all `Unbracketed` ones settle days before maturity at 60 to 80% of face, which needs a yield above the
search cap of 1000. The first scale run also produced one `NumericalFailure`, a real bug (NaN from zero-amount flows
when `pow` underflowed; see AI_AUDIT.md incident 1), fixed with a regression test before the numbers above were taken.
Per-request time is about 20 times the benchmarked pricing cost, so JSON input and output most likely dominate; this
is inferred from the two measurements, not profiled.

## Architecture

See [docs/architecture.md](docs/architecture.md). In short: `domain`, `conventions`, `validation`, `schedule`,
`cashflows`, `pricing`, `yield_solver`, `analytics`, `engine` (wiring, no formulas) and `io` (JSON only, no
financial formulas), one header-plus-source pair of directories per module under `include/yubi/` and `src/`.
Pricing never generates dates, the schedule never discounts, and `io` contains no financial formulas; these were
checked with text searches (not proofs).

## Numerical and rounding policy

- No intermediate value is rounded anywhere in the library. Dates and day counts are exact integers; the only
  floating-point operations are the final day-count divisions, the discount powers and the sums.
- Rounding happens once, in `io::render_results`, for display: prices (dirty, accrued, clean) and analytics to 8
  decimals, `w` to 12, yield to 10. The solver `residual` is not rounded.
- Tolerances used in tests are documented in each test file's header comment. No test compares floating-point
  numbers with `==`; determinism checks compare raw bytes.
- On failure (invalid input, overflow, solver failure) no price, yield or analytics value is returned.

## What has and has not been verified

Verified by commands run on the development machine: the builds and 181 tests in the `dev`, `release` and `asan`
presets; the clean-checkout `./run.sh` (68 s); the fixture and sample regeneration; the benchmark run; the scale run;
the separation text searches. Verified by GitHub Actions run #1 on commit `0610dbf` (passed): Linux (GCC, Clang, ASan/UBSan with leak
detection) and the Docker image build and run. Not verified anywhere: macOS, MSVC, minimum compiler
and CMake versions, and the primary ISDA and SIFMA definitions. [AI_AUDIT.md](AI_AUDIT.md) holds the AI incidents,
drafted from the working log for the candidate to confirm.

## Repository layout

The required top-level items are present: `README.md`, `SUBMISSION.md`, `Dockerfile`, `src/`, `tests/`.
Public headers live in `include/` beside `src/`, which is the usual C++ library layout.

```
include/yubi/<module>/   public headers, each starting with a CONTRACT comment
src/<module>/            implementations;  src/cli/main.cpp is yubi_cli
.github/workflows/ci.yml Linux CI: docker build + run, native ./run.sh, dev (-Werror) and asan, GCC and Clang
tests/                   GoogleTest suites, tests/data/ reference fixtures
bench/                   Google Benchmark workloads
scripts/                 reference_pricer.py, benchmark scripts
data/sample_bonds.json   sample requests (generated by the reference script)
docs/                    architecture, pricing, analytics, benchmark results
run.sh  Dockerfile  CMakeLists.txt  CMakePresets.json
```
