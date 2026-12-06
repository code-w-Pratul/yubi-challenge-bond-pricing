# PREP: understand, re-create and defend YubiBond Engine

This file is a study guide. Its goal is that **you** can explain every file, re-type the project yourself, and
answer questions in a live technical defense. Everything in it was taken from the real code in this repository
(file paths and snippets are real; where a snippet is shortened, it says so).

## Contents

0. [How to use this guide](#0-how-to-use-this-guide)
1. [The project in plain English](#1-the-project-in-plain-english) (finance primer + one worked number)
2. [The big picture](#2-the-big-picture)
3. [File map](#3-file-map)
4. [Reading order: which file to open, in which order](#4-reading-order)
5. [How many .cpp files work together](#5-how-many-cpp-files-work-together)
6. [Namespaces and classes the way real projects use them](#6-namespaces-and-classes-in-real-projects)
7. [C++ you rarely see in DSA/competitive code](#7-c-you-rarely-see-in-dsacompetitive-code)
8. [CMake explained](#8-cmake-explained)
9. [Python and C++ working in sync](#9-python-and-c-working-in-sync)
10. [One request traced end to end](#10-one-request-traced-end-to-end)
11. [Hand-coding it from scratch: milestones](#11-hand-coding-it-from-scratch-milestones)
12. [Break it on purpose (exercises)](#12-break-it-on-purpose)
13. [Defense questions with answers](#13-defense-questions-with-answers)
14. [Gotchas hit while building this](#14-gotchas-hit-while-building-this)
15. [Command cheat sheet and honest gaps](#15-command-cheat-sheet-and-honest-gaps)

---

## 0. How to use this guide

Do not read the whole repo top to bottom. Use three passes:

1. **Read pass** (about 1 day): follow [section 4](#4-reading-order) in order. After each stage, close the files and
   answer the "you should be able to explain" questions out loud.
2. **Predict pass**: before running any test or command, write down what you expect to happen. Then run it.
   Mismatch = something to learn.
3. **Re-type pass** (several days): in a **scratch folder outside this repo** (for example `D:\Yubi_handcoded\`),
   follow [section 11](#11-hand-coding-it-from-scratch-milestones). Type the code yourself, milestone by milestone,
   writing the test first. Use the repo only to compare after you have your own version passing.

Rule that makes the learning real: **never paste, always type.** When your version differs from the repo, find out
why; do not just copy.

Mark yourself on each file: `[ ] read`, `[ ] can explain`, `[ ] re-typed`.

---

## 1. The project in plain English

### 1.1 What problem it solves

A **bond** is a loan you buy. The issuer promises to pay a fixed **coupon** (interest) on fixed dates and to repay
the **face value** at **maturity**. This program answers two questions, exactly and reproducibly:

1. *Given a yield, what is the bond worth?* (**pricing**)
2. *Given a market price, what yield does that imply?* (**yield to maturity, YTM**, found by a numerical **solver**)

It also reports how sensitive the price is to yield (**duration** and **convexity**). It is a command-line tool:
JSON in, JSON out. The challenge being solved (Yubi Campus Challenge, Problem 1) scores **correctness, tests,
reproducibility, honest benchmarks and a live defense**, so the project favours "small, correct, explainable".

### 1.2 Finance vocabulary you must be fluent in

| Term | Meaning | Where it appears in code |
|---|---|---|
| Face value | amount repaid at maturity (e.g. 100) | `Bond::face_value()` |
| Coupon rate | yearly interest as a decimal (0.05 = 5%) | `Bond::coupon_rate()` |
| Frequency `m` | coupons per year: 1, 2, 4 or 12 | `Bond::frequency()` |
| Coupon per period | `face * rate / m` (100 * 0.05 / 2 = 2.50) | `Bond::coupon_per_period()` |
| Issue / maturity date | first and last date of the bond's life | `Bond::issue()`, `maturity()` |
| Settlement date | the day the trade settles; flows after it still belong to the buyer | `Date` passed to pricing |
| Coupon schedule | list of coupon dates, generated **backward from maturity** | `generate_schedule` |
| Day count convention | rule for measuring time between dates (ACT/365F, 30/360 US ...) | `year_fraction` |
| `w` | fraction of the current coupon period still to run | `PricingSetup::w` |
| Dirty price | what you actually pay: PV of all future flows | `Price::dirty` |
| Accrued interest | interest earned since the last coupon: `coupon * (1 - w)` | `Price::accrued` |
| Clean price | quoted price = dirty - accrued | `Price::clean` |
| Yield `y` | a single discount rate; periodic compounding at frequency `m` | the `double yield` parameters |
| YTM solve | find `y` such that `dirty(y)` = market price | `solve_yield` |
| Macaulay duration | PV-weighted average time of the cash flows (years) | `Analytics::macaulay` |
| Modified duration | `Macaulay / (1 + y/m)`; ~ percent price change per 1 unit of yield | `Analytics::modified` |
| Convexity | curvature of price vs yield (second derivative / price) | `Analytics::convexity` |

### 1.3 The master formula (memorise this)

For settlement date `s`, `i = y/m`, `prev` = last coupon date `<= s`, `next` = first coupon date `> s`:

```
w       = DC(s, next) / DC(prev, next)          DC = year fraction under the bond's day count
dirty   = SUM over future flows k = 0,1,2,... of   CF_k / (1 + i)^(k + w)
accrued = coupon * (1 - w)
clean   = dirty - accrued
```

`k = 0` is the next coupon. A flow dated exactly on `s` is excluded (no "ex-coupon" modelling), so then `prev = s`,
`w = 1`, `accrued = 0`.

### 1.4 One number you can verify by hand

Bond: face 100, 5% coupon, semiannual, issued 2020-01-15, maturing 2025-01-15, day count 30/360 US.
Settlement 2023-03-15, yield 6% (`i = 0.03`).

- Schedule: 2020-01-15, 2020-07-15, ..., 2023-01-15, 2023-07-15, 2024-01-15, 2024-07-15, 2025-01-15.
- `prev = 2023-01-15`, `next = 2023-07-15`. 30/360 days: settle to next = 120, prev to next = 180, so `w = 120/180 = 2/3`.
- Coupon = 2.50. Future flows: 2.5, 2.5, 2.5, 102.5 (the last includes face value), with `k = 0..3`.

| k | cash flow | exponent `k + w` | `1.03^exponent` | present value |
|---|---|---|---|---|
| 0 | 2.50 | 0.666667 | 1.019901 | 2.451218 |
| 1 | 2.50 | 1.666667 | 1.050498 | 2.379823 |
| 2 | 2.50 | 2.666667 | 1.082013 | 2.310508 |
| 3 | 102.50 | 3.666667 | 1.114474 | 91.971663 |

`dirty = 99.113212`, `accrued = 2.5 * (1 - 2/3) = 0.833333`, `clean = 98.279878`. The CLI prints
`99.11321153`, `0.83333333`, `98.2798782` for this request (`fixed-semiannual-mid-period` in `data/sample_bonds.json`).
Redo this on a calculator before moving on. If you can, you understand 60% of the project.

---

## 2. The big picture

### 2.1 The pipeline (data flow for one request)

```
 JSON text
    | io::parse_requests            (src/io/json_io.cpp)        text -> Request struct
    v
 Request
    | validation::make_bond         (src/validation)            raw numbers -> valid Bond  (or Error)
    | validation::validate_settlement                            settlement date checks
    | generate_schedule             (src/schedule)              dates, backward from maturity (or stub Error)
    | prepare_pricing               (src/pricing)               w, accrued, flows with k
    v
 PricingSetup  ---- price_from_yield(setup, y)  ---->  Price (dirty, accrued, clean)
        |  \----- solve_yield(setup, price, kind) --->  yield (bisection)
        \-------- compute_analytics(setup, y) ------>  durations, convexity
    v
 Evaluation
    | io::render_results            (src/io/json_io.cpp)        struct -> JSON text (rounding happens here)
    v
 JSON text on stdout, exit code 0/1/2
```

`src/engine/engine.cpp` is the glue that calls these in order. `src/cli/main.cpp` only reads the file, calls the
engine and io, prints, and picks the exit code.

### 2.2 Two languages, one specification

```
            specification (docs + header CONTRACT comments)
                 /                                   \
   C++ engine (src/, include/)              Python reference (scripts/reference_pricer.py)
   fast, what ships                          slow, exact, independent "oracle"
                 \                                   /
                  tests (tests/*.cpp) compare them through data files (tests/data/*.csv, *.json)
```

The Python code exists only to produce **expected answers that were not computed by the C++**. That is what
"tests must not use the implementation as its own oracle" means. Section 9 explains the mechanics.

### 2.3 Layers (who may call whom)

```
 io -> engine -> {analytics, yield_solver, pricing, cashflows, schedule, validation, conventions, domain}

 domain      : Date, Result/Error, Bond            (the vocabulary)
 conventions : day counts                          (time measurement)
 validation  : every input check                   (the only way to make a Bond)
 schedule    : dates only                          (never discounts)
 cashflows   : amounts + dates after settlement
 pricing     : discounting                         (never creates dates)
 yield_solver: price -> yield
 analytics   : durations, convexity
 engine      : wiring, no formulas
 io          : JSON <-> structs, no financial formulas
```

Rules to be able to state: *pricing must not generate dates; the schedule must not discount; io contains no
financial formulas.* (They were checked with text searches; see `docs/architecture.md`.)

---

## 3. File map

Legend: **★★★** read line by line, **★★** read and understand the idea, **★** skim, **skip** only if curious.

```
D:\Yubi
├── README.md                    ★★  what/how/limitations (read the Limitations list fully)
├── SUBMISSION.md                ★   the 9-section submission summary (<800 words)
├── AI_AUDIT.md                  skip  empty template for you to fill
├── prep.md                      this file
├── CMakeLists.txt               ★★★ how the project is built (section 8)
├── CMakePresets.json            ★★  named build configurations: dev, release, asan, bench
├── run.sh                       ★★★ the one command: configure, build, test, run sample
├── Dockerfile / .dockerignore   ★   never built or run; just read once
├── .gitignore .gitattributes    skip
│
├── include/yubi/                PUBLIC HEADERS: the contract of each module
│   ├── domain/
│   │   ├── result.hpp           ★★★ Result<T>, Error, ErrorCode
│   │   ├── date.hpp             ★★★ Date class, days-from-civil
│   │   └── bond.hpp             ★★★ RawBondTerms (unvalidated) and Bond (validated)
│   ├── conventions/day_count.hpp  ★★★ the 5 day counts, formal definitions in the comment
│   ├── validation/validation.hpp  ★★★ the invalid-input matrix
│   ├── schedule/schedule.hpp    ★★★ grid rule, end-of-month rule, stub rejection
│   ├── cashflows/cashflows.hpp  ★★
│   ├── pricing/pricing.hpp      ★★★ master formula + assumptions A1..A5
│   ├── yield_solver/yield_solver.hpp ★★★ bracket policy, tolerances, status codes
│   ├── analytics/analytics.hpp  ★★  duration/convexity formulas + assumptions
│   ├── engine/engine.hpp        ★★  Request / Evaluation structs
│   └── io/json_io.hpp           ★★  JSON input/output format and rounding policy
│
├── src/                         IMPLEMENTATIONS (one folder per module, same names as include/)
│   ├── domain/date.cpp          ★★★
│   ├── conventions/day_count.cpp ★★★
│   ├── validation/validation.cpp ★★★
│   ├── schedule/schedule.cpp    ★★★
│   ├── cashflows/cashflows.cpp  ★★★ (25 lines)
│   ├── pricing/pricing.cpp      ★★★ (57 lines: the heart of the project)
│   ├── yield_solver/yield_solver.cpp ★★★
│   ├── analytics/analytics.cpp  ★★★ (37 lines)
│   ├── engine/engine.cpp        ★★★ (49 lines)
│   ├── io/json_io.cpp           ★   (299 lines; mostly repetitive parsing helpers; read the top 60 and render_results)
│   └── cli/main.cpp             ★★★ (51 lines)
│
├── tests/                       GoogleTest. Rule: expected values are NOT produced by the code under test
│   ├── CMakeLists.txt           ★★★ how tests find data files and the CLI binary
│   ├── test_util.hpp            ★★★ shared helpers (D(), ValidRaw(), Split(), ParseIso())
│   ├── test_date.cpp            ★★  hand-derived constants
│   ├── test_day_count.cpp       ★★  hand-checked month-end / leap-year cases
│   ├── test_validation.cpp      ★★  the invalid-input matrix, one row per rule
│   ├── test_schedule.cpp        ★★
│   ├── test_cashflows.cpp       ★
│   ├── test_pricing.cpp         ★★★ closed-form tests (par, premium, discount, zero-coupon)
│   ├── test_yield_solver.cpp    ★★  round trips, Unbracketed, MaxIterations
│   ├── test_analytics.cpp       ★★  finite-difference cross-check and its tolerance reasoning
│   ├── test_io.cpp              ★
│   ├── test_cli_integration.cpp ★★  runs the real yubi_cli program as a separate process
│   ├── test_*_reference.cpp     ★★★ (5 files) compare C++ against the Python-made CSV files
│   └── data/*.csv, sample_expected.json   GENERATED by Python. Never edit by hand.
│
├── scripts/
│   ├── reference_pricer.py      ★★★ (494 lines) the independent Python implementation + fixture generator
│   ├── run_benchmarks.ps1, collect_env.ps1, make_benchmark_report.py   ★ benchmark tooling
│
├── bench/bench_pricing.cpp      ★★  Google Benchmark workloads (4 of them)
├── data/sample_bonds.json       ★★★ the sample input (generated by Python)
└── docs/
    ├── pricing.md               ★★★ formula, assumptions, 3 hand-worked examples
    ├── analytics.md             ★★  duration/convexity with hand arithmetic
    ├── architecture.md          ★★  module dependency table
    └── benchmark-results.md     ★   measured numbers (generated from raw JSON)
```

Why headers and sources are in two parallel trees (`include/yubi/<m>/` and `src/<m>/`): everything in `include/`
is the **public interface** (other modules include it as `#include "yubi/<m>/<file>.hpp"`); everything in `src/` is
**private implementation**. The compiler is told about `include/` only (section 8), so nobody can accidentally include
a `.cpp`'s private helper.

---

## 4. Reading order

Each stage lists: files in order, what to look for, what you should be able to explain afterwards, and a command to
run. **Always read the header's CONTRACT comment first** (every public header starts with one), then the test, then
the implementation. Reading the test before the implementation tells you *what* is promised before you see *how*.

### Stage 0: orientation (about 45 min)

1. `README.md`: skim top to "Sample input and output", then read **Limitations** completely.
2. `docs/pricing.md`: read everything. Redo example 1 on a calculator.
3. `data/sample_bonds.json`: open it; see a request has `bond`, `settlement_date`, and `yield` **or** `price`.
4. Run the program on it (needs a build; see section 15):
   `build\dev\yubi_cli.exe data\sample_bonds.json`. Find the request `fixed-semiannual-mid-period` in the output
   and match its `dirty` to your hand calculation.

*Explain afterwards:* what a request is, what the three output prices mean, what `w` is.

### Stage 1: foundations (domain)

1. `CMakeLists.txt` (83 lines): just find the list of `.cpp` files in `add_library(yubi ...)`. That list is the
   map of modules.
2. `include/yubi/domain/result.hpp`: **the most important idea in the codebase**. `Result<T>` holds either a `T` or an
   `Error`. Every function that can fail returns it.
3. `include/yubi/domain/date.hpp` then `src/domain/date.cpp`: a calendar date type, with
   `days_from_civil` (date -> integer day number), `civil_from_days`, `add_months` that clamps to month end.
4. `tests/test_date.cpp`: see how expected values are hand-derived (`D(2000, 1, 1).days_since_epoch() == 10957`).

*Explain afterwards:* why `Date` has a private constructor; what `add_months(1)` gives for 31 Jan; why we need
`Result` and not exceptions.

### Stage 2: conventions and validation

1. `include/yubi/conventions/day_count.hpp`: read the formal definitions in the comment. Then `src/conventions/day_count.cpp`.
2. `tests/test_day_count.cpp`: month-end and leap-year cases.
3. `include/yubi/domain/bond.hpp` (the `RawBondTerms` vs `Bond` split), `include/yubi/validation/validation.hpp`
   (the matrix of invalid inputs), `src/validation/validation.cpp` (read `BondFactory` and `make_bond` slowly).
4. `tests/test_validation.cpp`: one test per matrix row.

*Explain afterwards:* difference between `RawBondTerms` and `Bond`; why `friend class BondFactory`; why
30/360 US has four ordered rules; what happens with `face_value = NaN`.

### Stage 3: schedule and cash flows

1. `include/yubi/schedule/schedule.hpp` (grid rule + end-of-month rule + stub rejection), `src/schedule/schedule.cpp`.
2. `tests/test_schedule.cpp`: read `ExpectSchedule` and the leap-day / month-end tests.
3. `include/yubi/cashflows/cashflows.hpp` + `src/cashflows/cashflows.cpp` + `tests/test_cashflows.cpp`.

*Explain afterwards:* why dates are derived from the maturity "anchor" instead of stepping from one date to the
next; what a stub is and why it is rejected; why a coupon on the settlement date is excluded.

### Stage 4: pricing (the heart)

1. `include/yubi/pricing/pricing.hpp`: the formula and assumptions A1 to A5.
2. `src/pricing/pricing.cpp`: only 57 lines. `prepare_pricing` does date work once; `price_from_yield` is arithmetic.
3. `tests/test_pricing.cpp`: first the `AnnuityPrice` helper and the par/premium/discount tests (closed forms), then
   the three `WorkedExample` tests (they match `docs/pricing.md`).

*Explain afterwards:* why `k` is computed from `schedule_index - next_index`; why a zero-coupon bond still has `k`;
why `price_from_yield` returns an error on overflow instead of `inf`.

### Stage 5: the Python reference (read it now, before the solver)

Open `scripts/reference_pricer.py` and read the `def` lines in this order (they are in this order in the file):
day counts, `schedule()`, `cash_flows()`, `price()`, `analytics()`, `write_*_fixtures()`, `write_cli_sample()`,
`selftest()`, `main()`. Then open one CSV in `tests/data/` and one `tests/test_*_reference.cpp`.
Read section 9 of this file at the same time.

*Explain afterwards:* what each fixture file contains, who writes it, who reads it, and what happens if they disagree.

### Stage 6: solver and analytics

1. `include/yubi/yield_solver/yield_solver.hpp`: **the CONTRACT is the explanation** (why bisection works, bracket
   expansion policy, termination rule, status codes).
2. `src/yield_solver/yield_solver.cpp`, then `tests/test_yield_solver.cpp` (round trips, `Unbracketed`, `MaxIterations`).
3. `include/yubi/analytics/analytics.hpp`, `src/analytics/analytics.cpp`, `docs/analytics.md`, and in
   `tests/test_analytics.cpp` read the header comment about finite-difference tolerances.

*Explain afterwards:* why price is monotone in yield (so bisection is safe); what `Unbracketed` means and does not
mean; why modified duration = `-P'/P`.

### Stage 7: engine, io, CLI, integration

1. `include/yubi/engine/engine.hpp`, `src/engine/engine.cpp`, `src/cli/main.cpp`.
2. `include/yubi/io/json_io.hpp` (input/output format), the top of `src/io/json_io.cpp` and `render_results` at the bottom.
3. `tests/test_cli_integration.cpp`: see how a test launches the real executable and checks the exit code.

*Explain afterwards:* the three exit codes; why per-request errors don't stop other requests; where rounding happens.

### Stage 8: build, tooling and evidence

`CMakePresets.json`, `run.sh`, `tests/CMakeLists.txt`, `bench/bench_pricing.cpp`, `docs/benchmark-results.md`
(skim), `Dockerfile` (never built; know that).

---

## 5. How many .cpp files work together

### 5.1 The compile-and-link model (what really happens)

In DSA you write one `main.cpp`. A real project has many **translation units** (TUs): each `.cpp` file is compiled
**separately** into an object file; then the **linker** joins object files and resolves names.

```
 src/domain/date.cpp ------compile--> date.o ----\
 src/conventions/day_count.cpp ---> day_count.o --\
 src/validation/validation.cpp ---> validation.o ---+--archive--> libyubi.a  (static library "yubi")
 src/schedule/schedule.cpp -------> schedule.o ----/                  |
 ... (10 .cpp files in total) ...                                      |
                                                                       +--link--> yubi_cli      (src/cli/main.cpp)
                                                                       +--link--> yubi_tests    (tests/*.cpp + GoogleTest)
                                                                       +--link--> yubi_bench    (bench/*.cpp + Google Benchmark)
```

The same library is linked into three different programs. That is the point of building a library: write once, reuse.

### 5.2 Declaration vs definition

- A **header** (`.hpp`) *declares* names: "there is a function `Result<Date> Date::create(int,int,int)`".
- A **source** (`.cpp`) *defines* them: the body.
- Another `.cpp` that does `#include "yubi/domain/date.hpp"` can *call* `Date::create` without seeing the body. The
  linker later connects the call to the definition in `date.o`.

Why not put everything in headers? Compile time (every includer would recompile every body), and hiding private
helpers (anonymous namespace in the `.cpp`).

### 5.3 What belongs in a header

- Declarations, class definitions, `enum class`, `struct`s.
- Templates (`Result<T>`): the compiler needs the full body to instantiate for each `T`, so they live in the header.
- `inline` and `constexpr` functions. Example: `is_leap_year` (`constexpr`), `to_string(ErrorCode)` (`inline`).
  Without `inline`, defining a normal function in a header that two `.cpp` files include gives the linker two
  copies of the same name: an **ODR (One Definition Rule) violation**, reported as "multiple definition".

### 5.4 `#pragma once`

Every header starts with `#pragma once`: "include this file at most once per translation unit". Without it, a header
reachable by two include paths (e.g. `engine.hpp` includes `pricing.hpp` and `analytics.hpp`, and
`analytics.hpp` includes `pricing.hpp`) would define `struct PricingSetup` twice and fail to compile.

### 5.5 Include paths

`target_include_directories(yubi PUBLIC include)` in CMake means every file that links the library can write
`#include "yubi/pricing/pricing.hpp"`. The `yubi/` directory under `include/` is a deliberate **namespace-like
prefix** so names can't clash with other libraries' headers (`#include "date.hpp"` could mean anything).

### 5.6 The module dependency graph (from the real `#include` lines)

```
analytics    -> domain, pricing, validation
cashflows    -> domain, schedule
conventions  -> domain
domain       -> conventions      (only for the DayCount enum; domain and conventions include each other: a known wart)
engine       -> analytics, domain, pricing, schedule, validation, yield_solver
io           -> domain, engine
pricing      -> cashflows, conventions, domain, schedule, validation
schedule     -> domain
validation   -> domain
yield_solver -> pricing, validation
```

Use it as a map: when a function misbehaves, you know which modules it can possibly depend on.

---

## 6. Namespaces and classes in real projects

### 6.1 Namespaces

```cpp
namespace yubi {                 // everything public lives here
class Date { ... };
}

namespace yubi::validation {     // C++17 nested form; a sub-namespace for a group of functions
Result<Bond> make_bond(const RawBondTerms& raw);
}
```

How this project uses them, and why:

| Pattern | Example in repo | Why |
|---|---|---|
| One top-level namespace per project | `namespace yubi` | avoids clashes with other libraries (`Date`, `Result` are common names) |
| Sub-namespace for a function group | `yubi::validation::make_bond`, `yubi::io::parse_requests` | reads like a module name at the call site, and keeps `validate_price` from colliding with other `validate_*` |
| Anonymous namespace in a `.cpp` | `namespace { bool valid_frequency(int f) {...} }` in `validation.cpp` | gives helpers **internal linkage**: private to that file, invisible to the linker, cannot clash across files |
| `using` declaration in tests | `using yubi::Date;` at top of `test_date.cpp` | brings one name in; tests are not headers, so this is safe |
| Never in a header | no `using namespace ...` in any `.hpp` | it would leak names into every file that includes the header |
| Qualified std calls | `std::pow`, `std::isfinite` | always explicit; `using namespace std;` (common in DSA) is not used anywhere |

**Argument-dependent lookup (ADL), a real gotcha here.** Inside `namespace yubi` the code calls
`to_string(date)` unqualified. The compiler finds `yubi::to_string(const Date&)` because the argument type `Date`
lives in `yubi`. But `std::to_string(int)` also exists; where we mean the standard one the code writes
`std::to_string(...)` explicitly, e.g. `"frequency " + std::to_string(raw.frequency)`.

### 6.2 Classes: what real projects do differently from DSA

In DSA a class is usually a bag of public fields (`struct Node { int val; Node* next; };`). In this project there
are **three kinds of types**, and knowing which is which is half of understanding the design:

**(a) Plain data structs, public fields, no rules.** They just carry data between modules.

```cpp
struct CashFlow  { Date date; double coupon; double principal; std::size_t schedule_index; };
struct Schedule  { std::vector<Date> dates; int frequency = 0; };
struct Request   { std::string id; RawBondTerms bond; CivilDate settlement{0,0,0};
                   std::optional<double> yield; std::optional<MarketPrice> price; SolverOptions solver; };
```

**(b) Validated value types: the invariant is enforced by the type.** `Date` and `Bond` cannot be constructed in an
invalid state, because the constructor is private and the only way in is a function that validates.

```cpp
// (shortened) from include/yubi/domain/date.hpp
class Date {
 public:
  static Result<Date> create(int year, int month, int day);   // validated factory
  int year() const { return year_; }
  Result<Date> add_months(int months) const;
  friend auto operator<=>(const Date&, const Date&) = default;
 private:
  Date(int y, int m, int d) : year_(y), month_(m), day_(d) {} // nobody outside can call this
  int year_; int month_; int day_;
};
```

So everywhere else in the program, **if you hold a `Date`, it is a real calendar date**. You never re-check. This
idea is called *"parse, don't validate"*: validate once at the boundary and encode the result in the type.

**(c) Function-only modules.** `pricing`, `schedule`, `cashflows`, `yield_solver`, `analytics` have no classes at
all: just a few structs and free functions. Pure functions of their inputs are easy to test and to reason about.

**Why no inheritance / virtual functions?** A textbook design might make an abstract `DayCount` base class with five
subclasses (the Strategy pattern). Here a closed set of five conventions is handled with `enum class DayCount` plus a
`switch`. Reasons: no heap allocation, no pointers to manage, the compiler warns if you forget an enum value, and the
set is fixed. *You should be able to say when virtual would be better:* when third parties must add new
conventions without editing the library.

### 6.3 The "friend factory" trick in this repo (read slowly)

`Bond` must be creatable **only** after validation. `bond.hpp`:

```cpp
class BondFactory;                       // forward declaration: "a class with this name exists"

class Bond {
 public:
  double face_value() const { return face_value_; }   // const getters
  // ... more getters ...
 private:
  friend class BondFactory;              // only this class may call the private constructor
  Bond(BondKind kind, double face, double rate, int frequency, Date issue, Date maturity,
       DayCount day_count, std::string currency)
      : kind_(kind), face_value_(face), /* ... */ currency_(std::move(currency)) {}
  BondKind kind_; double face_value_; /* ... */
};
```

`validation.cpp` defines the factory, and `make_bond` is the only caller:

```cpp
class BondFactory {
 public:
  static Bond create(const RawBondTerms& raw, Date issue, Date maturity) {
    return Bond(raw.kind, raw.face_value, raw.coupon_rate, raw.frequency, issue, maturity,
                raw.day_count, raw.currency);
  }
};
// ... inside make_bond, after every check passed:
return BondFactory::create(raw, issue.value(), maturity.value());
```

Alternative without `friend`: make `make_bond` itself a friend (needs a forward declaration of a function returning
`Result<Bond>` of an incomplete type, which is awkward). The factory class is the tidy workaround.

---

## 7. C++ you rarely see in DSA/competitive code

For each item: what it is, a snippet from this repo, what you would write in DSA instead, and why the project
needs it. Snippets are real code; where lines were omitted to keep them short they are marked "(shortened)".

### 7.1 `enum class` (scoped, strongly typed enums)

```cpp
enum class DayCount { Act365F, Act360, ActActIsda, Thirty360US, Thirty360E };
...
case DayCount::Thirty360US: return static_cast<double>(days_30_360_us(start, end)) / 360.0;
```

DSA habit: `const int MON = 1;` or plain `enum`. Plain enums leak names into the enclosing scope and convert to int
silently. `enum class` needs `DayCount::` and does not convert implicitly. A `switch` over it **without a `default`**
makes the compiler warn (`-Wswitch`) when you add a value and forget a case.

### 7.2 Aggregate initialisation of structs

```cpp
return Error{ErrorCode::InvalidInput, "unknown bond kind"};      // struct with two fields, braces
CivilDate issue{2020, 1, 15};
```

### 7.3 `Result<T>`: a hand-made `std::expected` using `std::variant` and templates

C++23 has `std::expected<T, E>`; this project is C++20, so the file `result.hpp` builds a small one:

```cpp
template <class T>
class Result {
 public:
  Result(T value) : v_(std::move(value)) {}        // implicit: lets you `return date;`
  Result(Error error) : v_(std::move(error)) {}    // implicit: lets you `return Error{...};`

  bool ok() const { return std::holds_alternative<T>(v_); }
  const T& value() const { if (!ok()) std::terminate(); return std::get<T>(v_); }
  const Error& error() const { if (ok()) std::terminate(); return std::get<Error>(v_); }
 private:
  std::variant<T, Error> v_;      // a type-safe union: holds exactly one of the two
};
```

How callers use it everywhere:

```cpp
auto bond = validation::make_bond(req.bond);
if (!bond.ok()) return fail(to_string(bond.error().code), bond.error().message);
use(bond.value());
```

DSA habit: return `-1`, a sentinel, or `bool` plus an out-parameter, or throw. Why this project avoids exceptions
for expected failures: bad user input is not exceptional; it must be reported with a precise code; and it must be
impossible to forget to check (you cannot get at the `T` without calling `.value()`, and calling it on an error
terminates the program, so a missed check fails loudly in tests instead of silently returning garbage).

Concepts packed in here: **class templates** (`template <class T>`), **`std::variant`**, **converting constructors**
(two implicit single-argument constructors let `return Error{...}` and `return value` both compile),
**move semantics** (`std::move` avoids copying a `std::string`).

### 7.4 `const` everywhere

```cpp
bool is_last_day_of_month() const { return day_ == days_in_month(year_, month_); }   // method promises not to modify the object
Result<Bond> make_bond(const RawBondTerms& raw);                                     // parameter: no copy, no modification
```

DSA habit: pass `vector<int>& v` or by value without thinking. Here `const T&` is the default for anything bigger
than a `double`; it documents intent and lets the compiler reject accidental writes.

### 7.5 `constexpr` and `inline` functions in a header

```cpp
constexpr bool is_leap_year(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}
```
`constexpr` lets the compiler evaluate it at compile time when arguments are constants, and it is implicitly
`inline`, so it is legal in a header (see 5.3).

### 7.6 The C++20 defaulted comparison operator `<=>`

```cpp
friend auto operator<=>(const Date&, const Date&) = default;
```
One line gives `<`, `<=`, `>`, `>=`, `==`, `!=` by comparing the members in declaration order (`year_`, `month_`,
`day_`), which happens to be chronological order. DSA habit: write a comparator lambda or `operator<` by hand.

### 7.7 Error handling without exceptions, and `std::terminate`

No library code `throw`s. Failure travels as a value (`Result<T>`, or a `SolverStatus` plus a message). The only
"crash" paths are `Result::value()` on an error: a **programmer** mistake, not a data error.

JSON parsing (nlohmann/json) can throw by default; the project avoids it:

```cpp
const json root = json::parse(text, nullptr, /*allow_exceptions=*/false);
if (root.is_discarded()) return Error{ErrorCode::InvalidInput, "input is not valid JSON"};
```

and checks `is_number()` / `is_string()` before every `.get<...>()`.

### 7.8 `std::optional`

```cpp
std::optional<double> yield;            // present or absent
if (req.yield) { y = *req.yield; }      // test with `if`, read with `*`
ev.price.reset();                       // make it absent again
```
Instead of a magic value like `-1` or a separate `bool has_yield`. `Request` uses it to express "exactly one of
`yield` or `price`".

### 7.9 Lambdas that capture state

```cpp
const auto fail = [&ev](const char* code, std::string message) {   // [&ev] = capture ev by reference
  ev.error = EvalError{code, std::move(message)};
  ev.price.reset();
  ev.analytics.reset();
  ev.yield.reset();
  return ev;
};
...
if (!bond.ok()) return fail(to_string(bond.error().code), bond.error().message);
```
The lambda is a tiny local function that remembers `ev`, so each of the ~8 failure exits in `evaluate` is one line.

### 7.10 Fixed-width integers and explicit casts

```cpp
std::int64_t days_from_civil(int year, int month, int day);
const std::int64_t total = static_cast<std::int64_t>(year_) * 12 + (month_ - 1) + months;
```
`std::int64_t` (from `<cstdint>`) is exactly 64 bits everywhere; `long` is 32 bits on Windows and 64 on Linux.
`static_cast` is the explicit, greppable conversion. It is not just style: sanitizer checks (`implicit-conversion`)
flag silent narrowing, and one such flag in this repo led to an explicit cast in `valid_currency`.

### 7.11 Structured bindings and range-for over structs (in tests)

```cpp
const std::pair<const char*, yubi::DayCount> names[] = { {"ACT/365F", yubi::DayCount::Act365F}, ... };
for (const auto& [name, want] : names) { ... }       // unpack the pair into two names
```

### 7.12 `static` local variables and `[[noreturn]]` (in the benchmark)

```cpp
static const std::vector<Case> cases = MakeMixedCases(1000);   // built once, on first call, thread-safe in C++11+
[[noreturn]] void Die(const char* what) { std::fprintf(stderr, "..."); std::exit(1); }   // tells the compiler "never returns"
```

### 7.13 Preprocessor values injected by the build system

Tests need to find `tests/data/*.csv` regardless of the current directory. CMake passes the absolute path as a macro:

```cmake
target_compile_definitions(yubi_tests PRIVATE
  YUBI_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
  YUBI_CLI_PATH="$<TARGET_FILE:yubi_cli>")     # $<...> is a generator expression: the built exe's path
```

and the C++ uses it as a string literal:

```cpp
std::ifstream in(std::string(YUBI_TEST_DATA_DIR) + "/pricing_reference.csv");
```
This is the glue that lets C++ test code and Python-made data files meet (section 9).

### 7.14 Running another program from a test

```cpp
std::string cmd = std::string("\"") + YUBI_CLI_PATH + "\" " + args + " > \"" + out_path + "\"";
const int raw = std::system(cmd.c_str());           // launches yubi_cli as a separate process
run.exit_code = WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;   // POSIX: decode the wait status; Windows returns the code directly
```

### 7.15 Testing frameworks: GoogleTest and Google Benchmark

```cpp
TEST(Schedule, LeapDayMaturitySemiannualIsEndOfMonth) {          // suite name, test name
  ExpectSchedule(D(2022, 2, 28), D(2024, 2, 29), 2, {D(2022, 2, 28), D(2022, 8, 31), ...});
}
EXPECT_NEAR(p.dirty, AnnuityPrice(100.0, 3.0, 0.025, 4), kClosedForm);   // floating point: NEVER ==; documented tolerance
ASSERT_TRUE(r.ok()) << r.error().message;     // ASSERT_ aborts this test on failure; EXPECT_ continues
```

```cpp
// (shortened) from bench/bench_pricing.cpp
void BM_PricingOnly(benchmark::State& state) {
  /* setup done once, outside the timed loop */
  for (auto _ : state) {                       // the library runs this loop as many times as it decides
    double dirty = price.value().dirty;
    benchmark::DoNotOptimize(dirty);           // stops the optimiser deleting "unused" work
  }
}
BENCHMARK(BM_PricingOnly)->Name("1_PricingOnly");
```

### 7.16 Compiler warnings as a design tool and sanitizers

`-Wall -Wextra -Wpedantic -Werror` (every warning is an error) and, in the `asan` preset,
`-fsanitize=address,undefined`: AddressSanitizer catches memory errors (out-of-bounds, use-after-free), UBSan catches
undefined behaviour (signed overflow, bad shifts). In DSA you compile with a lenient setup; in a real project the
compiler is a reviewer that never gets tired.

### 7.17 DSA habit vs project habit, in one table

| DSA habit | Project habit here | Why |
|---|---|---|
| `using namespace std;` | explicit `std::` and `yubi::` | no name clashes, safe in headers |
| everything in `main.cpp` | headers + sources + a library target | reuse, compile time, hiding internals |
| global variables / arrays | value types, passed explicitly | testability, no hidden state |
| `int` for everything | `std::int64_t`, `std::size_t`, `double` chosen deliberately | overflow and portability |
| `return -1` / `exit()` | `Result<T>` / status enums | failures carry a reason |
| `==` on doubles sometimes | tolerance-based comparisons, documented | floating point is inexact |
| no tests, or `assert` | 181 automated tests with independent expected values | correctness is the product |
| compile with default flags | warnings-as-errors + sanitizers | find bugs before users do |
| `#include <bits/stdc++.h>` | include exactly what a file uses | faster builds, clear dependencies |

---

## 8. CMake explained

CMake does not compile anything itself. It **generates build instructions** (here for Ninja), which then run the
compiler. Read `CMakeLists.txt` with these ideas:

```cmake
cmake_minimum_required(VERSION 3.20)
project(YubiBondEngine VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)            # use -std=c++20 ; REQUIRED means fail if unsupported

add_library(yubi_options INTERFACE)   # an INTERFACE library holds no code: only flags that others inherit
target_compile_options(yubi_options INTERFACE -Wall -Wextra -Wpedantic -Werror)

add_library(yubi
  src/domain/date.cpp  src/conventions/day_count.cpp  src/validation/validation.cpp
  src/schedule/schedule.cpp  src/cashflows/cashflows.cpp  src/pricing/pricing.cpp
  src/yield_solver/yield_solver.cpp  src/analytics/analytics.cpp  src/engine/engine.cpp  src/io/json_io.cpp)
target_include_directories(yubi PUBLIC include)             # PUBLIC: users of yubi also get this include path
target_include_directories(yubi SYSTEM PRIVATE "${YUBI_NLOHMANN_INCLUDE}")   # SYSTEM: third-party warnings are not errors
target_link_libraries(yubi PUBLIC yubi_options)             # PUBLIC: every user of yubi also gets the warning flags

add_executable(yubi_cli src/cli/main.cpp)
target_link_libraries(yubi_cli PRIVATE yubi)
```

| Keyword | Meaning |
|---|---|
| `PUBLIC` | needed to build this target **and** by anything that links it |
| `PRIVATE` | needed only to build this target |
| `INTERFACE` | needed only by those who link it (this target has no code) |

**FetchContent** downloads third-party code at configure time, pinned to an **exact commit** so builds are
reproducible (a tag like `v1.15.2` could be moved; a commit hash cannot):

```cmake
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        b514bdc898e2951020cbdca1304b75f5950d1f59)     # = v1.15.2
```

**Presets** (`CMakePresets.json`) name configurations so you type `cmake --preset dev` and not ten `-D` flags:
`dev` (Debug), `release`, `asan` (adds `-fsanitize=address,undefined`), `bench` (Release + benchmarks, tests off).
`build/<preset>/` is where each one builds, so presets do not overwrite each other.

**CTest**: `enable_testing()` plus `gtest_discover_tests(yubi_tests)` registers every `TEST(...)` as a separate
CTest entry, so `ctest` shows 181 individual results.

The three steps you always run: **configure** (`cmake --preset dev`: read `CMakeLists.txt`, generate Ninja files),
**build** (`cmake --build --preset dev`: compile and link), **test** (`ctest --preset dev`).

---

## 9. Python and C++ working in sync

This is the part most people find confusing, so read it twice.

### 9.1 Why Python at all?

If you test `price_from_yield` by calling `price_from_yield` and comparing with itself, you prove nothing. We need
expected answers that come from **somewhere else**. The "somewhere else" is `scripts/reference_pricer.py`:

- a different language and different libraries (`datetime`, `fractions.Fraction`, `decimal.Decimal`),
- different algorithms (e.g. it computes ACT/ACT ISDA as a *sum over calendar years*, the C++ uses the closed form;
  it detects "last day of February" as "tomorrow is in March", the C++ uses a days-in-month table),
- exact arithmetic for dates and day counts (`Fraction`), 40-digit decimals for the fractional power.

If both programs agree on thousands of cases, a bug would have to be present in both, in the same way.
(Limit: both were written under the same reading of the spec, so a shared misreading would not be caught.)

### 9.2 The data hand-off: the files are the contract

Python and C++ **never run together**. They communicate only through files on disk:

```
 scripts/reference_pricer.py  --(run by you, by hand)-->  tests/data/*.csv  and  data/sample_bonds.json
                                                                   |
 CMake: YUBI_TEST_DATA_DIR macro points at tests/data              |  read at test time
                                                                   v
 tests/test_*_reference.cpp  (inside yubi_tests.exe)  parse the CSV, call the C++ engine, compare
```

| Python command (run from repo root) | File it writes | Rows | C++ test that reads it | What is compared, tolerance |
|---|---|---|---|---|
| `daycount-fixtures` | `tests/data/daycount_reference.csv` | 2,480 | `test_day_count_reference.cpp` | `year_fraction`, abs 1e-12 |
| `schedule-fixtures` | `tests/data/schedule_reference.csv` | 1,680 | `test_schedule_reference.cpp` | dates exact; `STUB` rows must give `UnsupportedStub` |
| `cashflow-fixtures` | `tests/data/cashflow_reference.csv` | 168 | `test_schedule_reference.cpp` (2nd test) | dates exact, amounts abs 1e-9 |
| `pricing-fixtures` | `tests/data/pricing_reference.csv` | 2,440 | `test_pricing_reference.cpp` **and** `test_yield_solver_reference.cpp` | `w`, dirty, accrued, clean rel 1e-11; solver recovers the yield, 1e-9 |
| `analytics-fixtures` | `tests/data/analytics_reference.csv` | 1,220 | `test_analytics_reference.cpp` | durations, convexity rel 1e-11 |
| `cli-sample` | `data/sample_bonds.json` **and** `tests/data/sample_expected.json` | 8 requests | `test_cli_integration.cpp` | runs the real `yubi_cli`, compares fields |

Command form: `python scripts/reference_pricer.py pricing-fixtures tests/data/pricing_reference.csv`.

### 9.3 What the files look like (real lines)

```
daycount_reference.csv   : ACT365F,1900,2,28,1900,3,1,0.00273972602739726027
schedule_reference.csv   : 1,1999-02-28,2000-02-29,1999-02-28 2000-02-29          (freq,issue,maturity,dates...)
pricing_reference.csv    : FIXED,100,0.05,2,ACT365F,2020-01-15,2025-01-15,2020-01-15,-0.01,1.00000000000000000000,130.841771926213880,0.000000000000000,130.841771926213880
                           kind,face,rate,freq,dc,issue,maturity,settle,yield,  w ,                dirty,              accrued,           clean
analytics_reference.csv  : FIXED,100,0.05,2,ACT365F,2020-01-15,2025-01-15,2020-01-15,-0.01,4.562089985700087,4.585015061005113,24.527943510088426
```

Numbers are printed with 15 to 20 decimal digits so the C++ side loses nothing when parsing.

### 9.4 How the C++ side reads them (the same loop in all five reference tests)

```cpp
// (shortened) pattern shared by the five test_*_reference.cpp files
std::ifstream in(std::string(YUBI_TEST_DATA_DIR) + "/pricing_reference.csv");
std::string line;
while (std::getline(in, line)) {
  if (line.empty() || line[0] == '#') continue;                 // skip the "# Generated by ..." comment line
  const auto f = Split(line, ',');                              // helper in tests/test_util.hpp
  raw.face_value = std::strtod(f[1].c_str(), nullptr);          // text -> double
  auto setup = yubi::prepare_pricing(bond, sched.value(), ParseIso(f[7]));
  auto price = yubi::price_from_yield(setup.value(), std::strtod(f[8].c_str(), nullptr));
  worst = std::max(worst, RelDiff(price.value().dirty, std::strtod(f[10].c_str(), nullptr)));
  ...
}
EXPECT_EQ(rows, 2440) << "fixture row count changed; regenerate and update this check";   // guard against an empty/short file
```

The **row-count guard** is important: if Python wrote an empty file, a loop over zero rows would "pass" vacuously.

### 9.5 Why the files are committed and "never edited by hand"

They are build inputs generated by a script. Rules:
- Regenerating must give **byte-identical** files (it does: I regenerated the five CSV fixtures, `data/sample_bonds.json`
  and `tests/data/sample_expected.json` and compared hashes; all identical). That is why the Python code opens
  files with `newline="\n"` (same line endings on Windows and Linux), sorts its date lists, and formats numbers with
  fixed format strings.
- If you change a convention in C++, **you must change it in Python**, regenerate the CSVs, and update row-count
  guards if the row count changed. If only one side changes, the reference tests fail. That failure is the system
  working: it tells you the two implementations disagree.

### 9.6 Debugging a mismatch (procedure)

1. The failing test prints the CSV line (it shows the input row).
2. Reproduce in Python: call `rp.price(...)` / `rp.schedule(...)` for exactly that row (see section 10 for how).
3. Reproduce in C++: write a small test or use `yubi_cli` with that bond.
4. Decide which is right by going back to the **definition** in the header CONTRACT / `docs/pricing.md`. Fix the wrong one.
5. Regenerate fixtures; run all tests.

### 9.7 The other Python script

`scripts/make_benchmark_report.py` is not a test oracle. It reads the raw JSON that Google Benchmark wrote, plus an
environment JSON written by `scripts/collect_env.ps1`, and writes `docs/benchmark-results.md`. Chain:

```
run_benchmarks.ps1 -> collect_env.ps1 (runs OS commands) -> yubi_bench.exe (C++) -> results.json -> make_benchmark_report.py -> docs/benchmark-results.md
```

### 9.8 What `run.sh` does and does not do

`./run.sh` = configure, build, `ctest`, run the CLI on the sample. It does **not** run Python. The Python scripts are
run by a human when fixtures need regenerating; the committed outputs are what the C++ tests use. So a clean checkout
needs only C++ tools, not Python.

---

## 10. One request traced end to end

Request: `fixed-semiannual-mid-period` (the bond from section 1.4). Follow it through the code:

1. **`main.cpp`** reads the file into a string, calls `yubi::io::parse_requests(text)`.
2. **`json_io.cpp`** `parse_requests`: `json::parse(..., allow_exceptions=false)`; for each item `parse_request` checks
   keys, types and the date shape `YYYY-MM-DD`; fills `Request { bond (RawBondTerms), settlement (CivilDate{2023,3,15}), yield = 0.06 }`.
3. **`engine.cpp` `evaluate`**:
   - `validation::make_bond(req.bond)`: finite? face > 0? frequency in {1,2,4,12}? real dates? maturity > issue?
     currency ok? -> `Bond` via `BondFactory`.
   - `validation::validate_settlement`: `2023-03-15` >= issue and < maturity -> `Date`.
   - `generate_schedule(2020-01-15, 2025-01-15, 2)`: step = 12/2 = 6 months; maturity day 15 is not month-end, so no
     EOM rule; walks back 2025-01-15, 2024-07-15, ... until it hits the issue date exactly (11 dates). Hits it, so no stub.
   - `prepare_pricing`: `locate_period` -> prev 2023-01-15, next 2023-07-15, `next_index = 7`;
     `generate_cash_flows` -> 4 flows (indices 7..10, last one carries the face value);
     `w = yf(30/360US, 2023-03-15, 2023-07-15) / yf(.., 2023-01-15, 2023-07-15) = (120/360)/(180/360) = 2/3`;
     `accrued = 2.5 * (1 - 2/3) = 0.8333`; flows stored as `{amount, k}` with `k = schedule_index - next_index = 0..3`.
   - not solving (yield was given), so `price_from_yield(setup, 0.06)`: `base = 1 + 0.06/2 = 1.03`;
     `dirty = SUM amount / pow(base, k + w)`; (the four PVs from section 1.4) -> 99.11321153.
   - `compute_analytics(setup, 0.06)` -> Macaulay 1.76056904, modified 1.70929033, convexity 3.82701308.
4. **`json_io.cpp` `render_results`**: rounds (8 decimals for prices, 12 for `w`, 10 for yield), builds the JSON, prints.
5. **`main.cpp`**: no request failed -> exit code 0.

For the *price-given* request (`solve-from-clean-price`) step 3 differs: `solve_yield(setup, 97.208466, Clean)`:
target dirty = clean + accrued; bracket `[-1.98, 1.0]`; bisection ~43 halvings until the relative price error is under
1e-12 or the bracket is narrower than 1e-14; then `price_from_yield` at the solved yield fills the output.

Python replay of the same request, to see the independent answer:

```python
import sys; sys.path.insert(0, "scripts")
from datetime import date; from decimal import Decimal; from fractions import Fraction
import reference_pricer as rp
r = rp.price("FIXED", Fraction(100), Fraction(5, 100), 2, "30360US",
             date(2020, 1, 15), date(2025, 1, 15), date(2023, 3, 15), Decimal("0.06"))
print(r["w"], r["dirty"], r["accrued"], r["clean"])
```

---

## 11. Hand-coding it from scratch: milestones

Work in a scratch directory. Each milestone = **write the test first**, watch it fail, write the code, watch it pass,
then compare with the repo. Order follows the dependency graph, so each step only needs what you already built.

Suggested scratch layout (mirror the repo): `include/yubi/<module>/`, `src/<module>/`, `tests/`, `scripts/`.

### M0: skeleton and a failing test (about 1 hour)

Files: `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_smoke.cpp`.

```cmake
cmake_minimum_required(VERSION 3.20)
project(Handcoded LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG b514bdc898e2951020cbdca1304b75f5950d1f59)
FetchContent_MakeAvailable(googletest)
enable_testing()
add_library(yubi src/domain/date.cpp)               # add files here as you create them
target_include_directories(yubi PUBLIC include)
add_executable(tests tests/test_smoke.cpp)
target_link_libraries(tests PRIVATE yubi GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(tests)
```

Done when: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build` runs a trivial test.

### M1: `Result<T>` and `Error` (`domain/result.hpp`)

Write the class from section 7.3 yourself, from memory of the idea, with a minimal `ErrorCode { InvalidInput, InvalidDate }`.
First test:

```cpp
TEST(Result, HoldsValueOrError) {
  yubi::Result<int> good = 5;
  yubi::Result<int> bad = yubi::Error{yubi::ErrorCode::InvalidInput, "nope"};
  EXPECT_TRUE(good.ok());   EXPECT_EQ(good.value(), 5);
  EXPECT_FALSE(bad.ok());   EXPECT_EQ(bad.error().code, yubi::ErrorCode::InvalidInput);
}
```
Concepts practised: templates, `std::variant`, implicit constructors, `const` getters.

### M2: `Date` (`domain/date.hpp`, `src/domain/date.cpp`)

Test first (constants you can verify with Python's `date.toordinal() - 719163`):

```cpp
EXPECT_EQ(D(1970, 1, 1).days_since_epoch(), 0);
EXPECT_EQ(D(2000, 1, 1).days_since_epoch(), 10957);
EXPECT_FALSE(Date::create(2023, 2, 29).ok());
ExpectDate(D(2024, 1, 31).add_months(1), 2024, 2, 29);          // clamps to month end
```

The one non-obvious algorithm, `days_from_civil` (idea: pretend the year starts on 1 March so the leap day is the
last day of the "year"; then everything is a closed formula):

```cpp
std::int64_t days_from_civil(int year, int month, int day) {
  const std::int64_t y = year - (month <= 2 ? 1 : 0);              // Jan/Feb belong to the previous "March year"
  const std::int64_t era = (y >= 0 ? y : y - 399) / 400;            // 400-year cycles (the calendar repeats exactly)
  const std::int64_t yoe = y - era * 400;                           // year of era, 0..399
  const std::int64_t mp  = month > 2 ? month - 3 : month + 9;       // March = 0 ... February = 11
  const std::int64_t doy = (153 * mp + 2) / 5 + day - 1;            // day of (March-based) year, 0..365
  const std::int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;   // day of era, 0..146096
  return era * 146097 + doe - 719468;                               // 719468 shifts day 0 to 1970-01-01
}
```

`Date::create` validates year range, month 1..12, day 1..`days_in_month`; returns `Error{InvalidDate, ...}`.
`add_months` converts to a month index `year*12 + (month-1) + n`, splits with floor division, and clamps the day:

```cpp
const std::int64_t total = static_cast<std::int64_t>(year_) * 12 + (month_ - 1) + months;
std::int64_t ny = total / 12, nm = total % 12;
if (nm < 0) { nm += 12; ny -= 1; }                        // C++ division truncates toward zero: fix negatives
...
return Date(year, month, day_ < dim ? day_ : dim);         // clamp, e.g. 31 Jan + 1 month = 29 Feb (leap)
```
Ask yourself: why is `-13 / 12` wrong for months? (It is -1, but the floor is -2.)
Done when: leap-year, century (1900, 2000, 2100), range-edge and overflow tests pass.

### M3: day counts (`conventions/day_count.*`) and the first Python file

Test first: hand-check these before coding:
`30/360 US` from 2024-01-31 to 2024-02-29 = 29 days; `ACT/365F` 2024-02-28 to 2024-03-01 = 2/365.
The four ordered rules of 30/360 US:

```cpp
int d1 = start.day(), d2 = end.day();
if (is_last_day_of_february(start) && is_last_day_of_february(end)) d2 = 30;   // 1
if (is_last_day_of_february(start)) d1 = 30;                                   // 2
if (d2 == 31 && d1 >= 30) d2 = 30;                                             // 3 (uses d1 AFTER rule 2)
if (d1 == 31) d1 = 30;                                                         // 4
return 360LL * (y2 - y1) + 30LL * (m2 - m1) + (d2 - d1);
```
Now write `scripts/reference_pricer.py` day-count functions **differently** (use `datetime`, `Fraction`; for
"last day of Feb" use `(d + timedelta(days=1)).month == 3`), a `write_daycount_fixtures` that loops all date pairs
from a curated list, and a C++ `test_day_count_reference.cpp` that reads the CSV (section 9.4). Compare.

### M4: `Bond` and validation (`domain/bond.hpp`, `validation/*`)

First write `RawBondTerms` (plain struct). Then **write the invalid-input matrix as tests before any code**:
one test row per rule (face NaN -> `NonFinite`, face 0 -> `InvalidFaceValue`, frequency 3 -> `InvalidFrequency`,
`2023-02-29` -> `InvalidDate`, maturity == issue -> `InvalidDateOrder`, zero-coupon with a coupon -> `InconsistentBondType`...).
Then `Bond` with the private constructor + `friend class BondFactory`, and `make_bond` checking rules in a fixed
documented order. Done when every matrix row returns its own error code.

### M5: schedule (`schedule/*`)

Test first:

```cpp
ExpectSchedule(D(2022, 2, 28), D(2024, 2, 29), 2,
               {D(2022, 2, 28), D(2022, 8, 31), D(2023, 2, 28), D(2023, 8, 31), D(2024, 2, 29)});  // end-of-month rule
ExpectError(D(2020, 1, 20), D(2022, 1, 15), 2, ErrorCode::UnsupportedStub);
```

Core, derived from the anchor (never chaining `add_months` from the previous date, or 31 Jan -> 29 Feb -> 29 Mar
drifts):

```cpp
const int step = 12 / frequency;
const bool end_of_month = maturity.is_last_day_of_month();
std::vector<Date> reversed{maturity};
for (int i = 1;; ++i) {
  auto shifted = maturity.add_months(-i * step);           // always from maturity
  if (!shifted.ok()) return stub_error();                  // walked off the calendar without hitting issue
  Date d = shifted.value();
  if (end_of_month) d = Date::create(d.year(), d.month(), days_in_month(d.year(), d.month())).value();
  if (d < issue) return stub_error();                      // stepped past issue: first period would be a stub
  reversed.push_back(d);
  if (d == issue) break;                                   // landed exactly: regular schedule
}
std::reverse(reversed.begin(), reversed.end());
```
Then `locate_period` with `std::upper_bound` (first date strictly after settlement). Mirror it in Python
(`grid_date`, `schedule`) and add a CSV with `STUB` rows.

### M6: cash flows (`cashflows/*`)

For each schedule index `i >= next_index`: `{date, coupon, principal = (i == last ? face : 0), schedule_index = i}`.
Zero-coupon: one flow at maturity, coupon 0. Tests: settlement on a coupon date excludes it; principal paid once.

### M7: pricing (`pricing/*`)

Test first with closed forms **you derive on paper**: a par bond on a coupon date prices at 100;
a zero-coupon bond is `F/(1+y/m)^(m*T)`; mid-period par bond `dirty = F*(1+i)^(1-w)`. Core:

```cpp
// prepare_pricing: all date work, once
auto period = locate_period(schedule, settlement);
auto flows  = generate_cash_flows(bond, schedule, settlement);
const double w = remaining.value() / full.value();                 // DC(s,next) / DC(prev,next)
setup.accrued = bond.coupon_per_period() * (1.0 - w);
for (const CashFlow& cf : flows.value())
  setup.flows.push_back({cf.total(), static_cast<int>(cf.schedule_index - p.next_index)});   // k

// price_from_yield: pure arithmetic
double sum = 0.0;
for (const DiscountedFlow& f : setup.flows) sum += f.amount / std::pow(base, f.k + setup.w);
if (!std::isfinite(sum) || !(sum > 0.0)) return Error{ErrorCode::NumericalFailure, "..."};
```
Then extend Python with `price()` using `Fraction` for `w` and `Decimal ** Decimal` for the power; generate the CSV;
write `test_pricing_reference.cpp`. Done when all 2,440 rows agree to 1e-11 relative.

### M8: yield solver (`yield_solver/*`)

Why bisection is valid: for positive flows, `dirty(y)` strictly decreases in `y` (every term does), so there is one
root and a sign-change bracket always contains it. Minimal design to type:

```cpp
struct SolverResult { SolverStatus status; double yield /*NaN unless Converged*/; int iterations; double residual; ... };
// 1. validate inputs (price > 0, options sane)          -> InvalidInput
// 2. lo = -0.99*m, hi = 1.0 ; f(y) = dirty(y) - target  (f decreasing)
// 3. if f(lo) < 0: move lo toward -m ; else while f(hi) > 0: widen hi  ; give up -> Unbracketed
// 4. bisect:
for (int it = 1; it <= max_iterations; ++it) {
  const double mid = lo + (hi - lo) / 2.0;
  const double fmid = f(mid);
  if (fmid > 0.0) lo = mid; else hi = mid;                   // price too high -> yield must be higher
  if (std::fabs(fmid) <= price_tol * target || (hi - lo) <= yield_tol * std::max(1.0, std::fabs(mid)))
    return Converged(mid);
}
return MaxIterations;                                        // never return a "best guess"
```
Tests first: round trip `price -> yield -> price`; `max_iterations = 3` gives `MaxIterations`; price `1e300` gives
`Unbracketed`; invalid price gives `InvalidInput`.

### M9: analytics (`analytics/*`)

Same loop as pricing, accumulating `tau*PV` and `CF*tau*(tau+1/m)/base^(e+2)`. Tests: zero-coupon Macaulay equals
time to maturity on a coupon date; compare with central finite differences of your pricer (`dy = 1e-5`). Think about
why the convexity tolerance has to grow with the number of periods (rounding noise divided by `dy^2 = 1e-10`).

### M10: engine, io, CLI (`engine/*`, `io/*`, `cli/main.cpp`)

`evaluate(Request)` = the pipeline of section 2.1 with one `fail` lambda. io: parse with `allow_exceptions=false`,
reject unknown keys, round **only** in `render_results`. `main.cpp`: three exit codes. Tests: parse unit tests,
then `test_cli_integration.cpp` launching the binary.

### M11: Python-made sample and integration test

`write_cli_sample` in Python writes `data/sample_bonds.json` and `tests/data/sample_expected.json` from the Python
pricer; the integration test runs `yubi_cli` on the sample and compares each field with the expected JSON.

### M12: operations

`run.sh` (3 commands + sample run), presets (`dev`, `release`, `asan`, `bench`), sanitizer run, benchmarks, docs.
Finish by writing your own limitations list: that skill is what the defense tests.

---

## 12. Break it on purpose

Learning by breaking. In a scratch copy, make each edit, run the tests, **predict first**, then observe. When I did
these during development, the number of failing tests was:

| Edit (file) | What it breaks | Observed |
|---|---|---|
| `schedule.cpp`: `if (end_of_month) {` -> `if (false) {` | end-of-month rule | 7 tests failed |
| `schedule.cpp`: step from the previous date instead of the maturity anchor | drift after clamping | 4 tests failed |
| `schedule.cpp`: `upper_bound` -> `lower_bound` | coupon on settlement date not excluded | test program crashed (a `Result::value()` on an error terminates) |
| `pricing.cpp`: exponent `k + w` -> `k` | ignores partial period | 16 tests failed |
| `pricing.cpp`: `accrued = coupon * (1 - w)` -> `coupon * w` | accrued interest wrong way round | 10 tests failed |
| `pricing.cpp`: `clean = dirty - accrued` -> `+` | clean/dirty relation | 4 tests failed |
| `pricing.cpp`: base `1 + y/m` -> `1 + y` | ignores frequency | 15 tests failed |
| `yield_solver.cpp`: swap `lo = mid` / `hi = mid` | bisects the wrong way | test program crashed |
| `yield_solver.cpp`: absolute instead of relative price tolerance | accepts wrong yields at tiny prices | 1 test failed |
| `analytics.cpp`: modified = Macaulay (no `/ base`) | duration | 10 tests failed |
| `analytics.cpp`: `tau = e/m` -> `k/m` | ignores `w` | 11 tests failed |
| `day_count.cpp`: drop the 30/360 February rule (step 2) | day count | 4 tests failed |

(Counts are from the time each edit was tried; the suite has grown since. These were manual edits, not an
automated mutation tool.) The interesting question for each: **which test caught it, and why that test?**

Extra exercises:
1. Change the sample's coupon to `-0.01` and read the error JSON. Which module produced the code?
2. Add a request with `"frequency": 3`. What is the exit code of the CLI? Why 1 and not 2?
3. Delete `tests/data/pricing_reference.csv` and run the tests. What fails and what message do you get?
4. Edit one number in the CSV (e.g. a dirty price). Which test catches it and how does it print the row?
5. Write a new `ExpectSchedule` test for a maturity of 30 June with semiannual frequency and an issue date of
   30 December. Predict: regular or stub? (Hint: end-of-month rule.)

---

## 13. Defense questions with answers

Answers point to where the evidence is. Practise saying them in two or three sentences.

1. **Why `Result<T>` and not exceptions?** Bad input is expected, not exceptional; the error carries a code and
   message; forgetting to check is impossible because you must call `.value()`; library code stays predictable.
   (`include/yubi/domain/result.hpp`)
2. **How do you guarantee a `Bond` is valid?** Private constructor; the only construction path is
   `validation::make_bond` through `friend class BondFactory`. Holding a `Bond` is proof of validity.
3. **Why is the schedule generated from maturity, and from the anchor each time?** Bond cash flows are fixed by the
   maturity; stepping from the previous date would drift after clamping (31 Jan -> 29 Feb -> 29 Mar, not 31 Mar).
4. **What is the end-of-month rule here?** If maturity is the last day of its month, every coupon date is a month
   end; otherwise the day of month is kept and clamped in short months. It is fixed, not a per-bond flag.
5. **What is a stub and why reject it?** An irregular first or last period. Supporting it needs more conventions
   (and more ambiguity); the brief asked for explicit rejection, not silent handling. Error `UnsupportedStub`.
6. **Define `w`.** Remaining fraction of the current coupon period, `DC(settle, next)/DC(prev, next)`. At a coupon date
   `w = 1`.
7. **Why is the zero-coupon exponent `k + w` with `k > 0`?** Its only flow is at maturity, several periods after
   the next grid date, so `k` counts the periods between `next` and maturity. The result equals `F/(1+y/m)^(m*T)`.
8. **Why is bisection safe for yield?** `dirty(y)` is strictly decreasing for positive flows, so the root is unique
   and any bracket with a sign change contains it. (`yield_solver.hpp` comment)
9. **What does `Unbracketed` mean?** No yield inside the searched range reproduces the price. It does not prove none
   exists outside it. Range: `-m(1-1e-12)` to 1000.
10. **Why a relative price tolerance, and why OR with a yield tolerance?** At extreme yields prices are tiny and an
    absolute tolerance would accept anything; the yield width criterion guarantees the loop ends when the bracket is
    as small as double precision allows.
11. **Why does the solver return NaN for the yield on failure?** So a failed solve can never be mistaken for an
    answer. Status, message and residual explain the failure.
12. **Why is the Python reference "independent"?** Different language, exact `Fraction` arithmetic, different
    algorithms (per-year ACT/ACT sum, "tomorrow is in March" test). Limit: same author, same reading of the spec.
13. **What do the five fixture files do?** They hold expected values computed by Python; C++ tests recompute and
    compare with documented tolerances and a row-count guard (section 9).
14. **Why can't you use `==` on doubles in tests?** Rounding. Each comparison uses `EXPECT_NEAR` with a tolerance
    justified in the test file's header comment.
15. **Why is the finite-difference convexity tolerance larger for long bonds?** Round-off in prices grows with the
    exponent (number of periods) and is divided by `dy^2 = 1e-10`. Measured: 4.8e-4 on a 355-period bond.
    The analytics also match the independent Python values to 1e-15, so the difference is noise, not a formula error.
16. **Accrued is `coupon * (1 - w)`; any caveat?** For 30/360 the day count is not additive around month ends, so
    this can differ from `coupon * DC(prev, settle)/DC(prev, next)`. Example in `docs/pricing.md`.
17. **Known deviation you should volunteer?** 30/360 US February rules are applied unconditionally; a source
    (Wikipedia, citing ISDA/Mayle) makes them depend on an end-of-month bond. Documented in `day_count.hpp` and README.
18. **What do ASan and UBSan check, and why Clang?** ASan: memory errors; UBSan: undefined behaviour such as signed
    overflow. The MinGW GCC used here has no sanitizer runtimes; Clang 23.1.3 (MSYS2) does. 181/181 tests pass
    under them; LeakSanitizer is unavailable on Windows.
19. **Why report wall-clock rather than CPU time in the benchmarks?** The Windows CPU timer ticks at 15.625 ms;
    that is measured in the report. Wall-clock has finer resolution.
20. **What is not verified?** Linux/macOS/MSVC, Docker, other machines, primary ISDA/SIFMA texts, the real CPU clock
    during benchmarks (README "What has and has not been verified").
21. **What would you do next?** Decide the 30/360 EOM question, add Linux CI, build the Docker image, support
    stubs, add Newton as a bracket-safeguarded accelerator, add a business-day calendar.

---

## 14. Gotchas hit while building this

Real problems that cost time here; knowing them marks you as someone who has actually built it.

| Symptom | Cause | Fix |
|---|---|---|
| Default `g++ 6.3` cannot compile | no C++20 | use a newer compiler and pass `-DCMAKE_CXX_COMPILER=...` |
| `yubi_tests` compile error: `Setup(...)` "is private" | a helper named `Setup` clashes with `testing::Test::Setup` inside `TEST` bodies | rename the helper (`PrepareAt`) |
| `-Werror=dangling-else` | `if (...) EXPECT_GT(...);` followed by an `else`-less macro expansion | add braces |
| Benchmark compile error: `DoNotOptimize` deprecated | const-reference overload can allow optimisations away | pass a non-const lvalue |
| `-Werror=unused-but-set-variable` after a quick edit | loop variable no longer used | use it or remove it |
| PowerShell: native program writing to stderr stops the script | `$ErrorActionPreference="Stop"` turns stderr into errors | launch with `Start-Process` and redirect streams |
| `$args` / `$env` assigned in PowerShell | they are special automatic variables | use other names |
| Git Bash cannot compile with MSYS2 GCC | Git's bundled DLLs shadow the compiler's | use MSYS2's own shell |
| `ASAN_OPTIONS=detect_leaks=1` aborts every test on Windows | LeakSanitizer not available there | remove the option (Linux has it on by default) |
| Test failed: expected 924.55, got 92.46 | test used face 100, the example uses 1000 | the pricer was right, the test input was wrong: check inputs before suspecting code |
| Convexity finite-difference test failed at 4.8e-4 | round-off noise, not a bug | tolerance derived from the noise model, not guessed |
| First configure took about 6 minutes | dependencies fetched with `git clone` | switched to SHA-256-checked archives (`URL` + `URL_HASH`): clean `./run.sh` now 68 s |
| Valid 0%-coupon bond returned `NumericalFailure` in a 100,000-request scale run | zero-amount flows: `0 / pow(0.01, 175)` = `0/0` = NaN after underflow | skip zero-amount flows; regression test `ZeroRateFixedBondDoesNotProduceNaNAtExtremeLowYield` |

---

## 15. Command cheat sheet and honest gaps

Commands that were run and worked in this project (Windows 11, MSYS2; the compiler's `bin` folder, CMake and Ninja on `PATH`):

```
./run.sh                                  # in MSYS2's UCRT64 shell: build + test + sample (not in Git Bash on this machine)

cmake --preset dev                        # configure (Debug, warnings as errors)
cmake --build --preset dev                # compile
ctest --preset dev                        # 181 tests
build\dev\yubi_cli.exe data\sample_bonds.json

python scripts/reference_pricer.py selftest
python scripts/reference_pricer.py pricing-fixtures tests/data/pricing_reference.csv   # regenerate a fixture

# sanitizers (Clang on Windows; clang64's bin directory must be on PATH)
cmake --preset asan -DCMAKE_CXX_COMPILER=C:/msys64/clang64/bin/clang++.exe -DCMAKE_C_COMPILER=C:/msys64/clang64/bin/clang.exe
cmake --build --preset asan
ctest --preset asan

# benchmarks (Windows PowerShell)
cmake --preset bench ; cmake --build --preset bench
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/run_benchmarks.ps1
```

Honest gaps to be aware of before your defense (the README lists 20 limitations; the top ones):

- Verified only on one Windows machine with two compilers; never on Linux, macOS or MSVC; the Dockerfile was never built.
- 30/360 US February rules are unconditional (a possible deviation from one source's EOM-conditional wording).
- Doubles, not decimal arithmetic: results are repeatable for one binary but not guaranteed bit-identical across compilers.
- The solver is bisection only and searches a bounded yield range; `Unbracketed` is a limit of the search.
- The Python oracle shares the author's reading of the spec; the primary ISDA/SIFMA documents were not consulted.
- `AI_AUDIT.md` is an empty template. Filling it truthfully is your job and part of the grade.

When you can (1) redo section 1.4 by hand, (2) draw section 2.1 from memory, (3) explain section 9's hand-off between
Python and C++, and (4) re-type milestones M1 to M7 with your own tests, you understand this project well enough to defend it.
