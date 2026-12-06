# AI Assistance Audit Log

**Status:** Candidate-reviewed draft. All incidents and evidence must be verified against the repository before final submission.

## 1. Declaration

| Question | Answer |
|---|---|
| AI tool(s) and model(s) | Kiro IDE Agent. Model setting "Auto": the service selects the model; the underlying model name was not disclosed. |
| Used for | Nearly all C++ implementation, tests, Python reference pricer, CMake/Docker/CI files, benchmarks and documentation, developed phase by phase under candidate-defined requirements. |
| Written by the candidate without AI | Complete project specification, P0/P1/P2 scope, pricing, accrual and duration/convexity formulas, engineering constraints, test requirements, deliverables, phase-by-phase development plan and acceptance criteria. GitHub repository creation, initial commit (6329d67), remote configuration, pushing and submission header. |
| Review | Reviewed phase reports, including passed tests, failures and unverified assumptions. Reviewed build results, full test suite, CLI execution and submission documentation. Requested and reviewed a study guide (`prep.md`) covering the implementation, repository structure and C++/Python interaction. |
| AI output used without local execution | `Dockerfile` and `.github/workflows/ci.yml` were written without local Docker or Linux access. Their behaviour was verified through GitHub Actions after pushing. |

### 1.1 Candidate's Engineering Ownership

Although AI tools assisted substantially with implementation, I was responsible for defining the engineering requirements and directing the development process.

My contributions included:

1. **System specification:** Defined the project scope, divided features into P0, P1 and P2 priorities, and established the required pricing, accrual, duration and convexity calculations.

2. **Architectural direction:** Defined the separation between bond modelling, financial conventions, cash-flow generation, pricing, analytics and validation modules.

3. **Engineering standards:** Established development rules including explicit error/status handling, independent test oracles, numerical tolerance policies, output-only rounding, strict module separation and pinned dependencies.

4. **Test strategy:** Specified financial invariants, edge cases, numerical validation requirements and acceptance criteria for individual development phases.

5. **Development management:** Structured implementation into eight phases. Reviewed completion reports, examined failures and unverified assumptions, and approved progression to subsequent phases.

6. **Quality assurance:** Reviewed build results, automated test execution, CLI behaviour, benchmark reports and documentation. Required inaccurate benchmark descriptions and unsupported technical claims to be corrected.

7. **Repository ownership:** Created the GitHub repository, established the initial commit, configured the remote, pushed the project and completed submission details.

8. **Technical preparation:** Requested and reviewed a dedicated study guide covering the codebase, C++ implementation, Python reference pricer and interaction between project modules to prepare for technical defense.

My role was to define the engineering direction, establish verification standards, evaluate implementation results and retain responsibility for final technical decisions, while using AI as an implementation assistant.

## 2. Incident Log

The following incidents demonstrate why generated implementations required independent engineering review and verification.

| # | What the AI produced | What was wrong | How it was found | Evidence | Fix |
|---|---|---|---|---|---|
| 1 | `discounted_sum` in `src/pricing/pricing.cpp` and the corresponding loop in `analytics.cpp` | Zero-amount cash flows produced `0 / pow(0.01, e)`. At the solver's lowest bracket, `pow` underflowed to zero, resulting in NaN and `NumericalFailure` for a valid zero-coupon bond. | An out-of-sample run of 100,000 generated requests produced one failure. The request was isolated and reproduced. | `YieldSolver.ZeroRateFixedBondDoesNotProduceNaNAtExtremeLowYield` | Skip zero-amount cash flows in both sums. |
| 2 | Finite-difference convexity check with fixed tolerance of 1e-4 | Failed on a 30-year monthly bond by 4.8e-4. The analytics matched the independent Python reference to less than 1e-15; the test tolerance ignored accumulated round-off divided by `dy² = 1e-10`. | Investigated the failing test and compared individual cases against the Python reference. | Header comment and `ConvexityFdTolerance` in `tests/test_analytics.cpp`; Python selftest. | Derived tolerance from a round-off model. |
| 3 | 30/360 US day-count implementation described as the standard convention | February rules were applied unconditionally, although the referenced convention material indicates conditions involving end-of-month bonds. | Found during documentation and convention-source review. | Known-deviation comment in `include/yubi/conventions/day_count.hpp`; README limitation 6. | Documented the deviation pending a formal convention decision. |
| 4 | Test named `PublishedIsdaExample` | The example could not be verified against a published source. | Checked the source references while reviewing documentation. | `ActActIsda.HandDerivedTwoYearSpanExample` in `tests/test_day_count.cpp`. | Renamed to identify it as a hand-derived example. |
| 5 | Benchmark workload described as pricing ten cash flows | The actual reference bond had only four remaining cash flows. | Compared the benchmark report with its generated cash-flow counter. | `bench/bench_pricing.cpp`; counters `coupon_periods` and `cash_flows`. | Corrected the workload description and discarded the initial benchmark measurements. |
| 6 | `ASAN_OPTIONS=detect_leaks=1` in the ASan preset | LeakSanitizer was unavailable on Windows, causing tests to abort. | Compared `ctest --preset asan` with direct test executable execution. | `CMakePresets.json` ASan test preset. | Removed the unsupported option. |
| 7 | Initial `./run.sh` implementation relied on `git clone` for dependencies | Clean configuration took approximately 6–8 minutes, violating the three-minute execution requirement. | Measured clean-checkout execution times of 394–497 seconds. | `CMakeLists.txt` now uses URL and URL_HASH SHA256; clean run reported at 68 seconds. | Switched to hash-verified dependency archives. |

## 3. Claims Verified or Refuted

| Claim | Verification method | Result |
|---|---|---|
| Day-count section references (ISDA 2006 s.4.16 b, d, e, f, g) | Compared with references cited by Wikipedia's Day Count Convention article. | Consistent; primary ISDA document was not independently read. |
| `days_from_civil` follows Howard Hinnant's published algorithm. | Compared implementation with howardhinnant.github.io/date_algorithms.html. | Verified. |
| Date constants, e.g. 2000-01-01 = 10957. | Compared against Python `date.toordinal() - 719163`. | Verified. |
| GCC >= 11 / Clang >= 14 compatibility claim. | Not tested. | Removed from documentation. |

## 4. Instructions That Influenced Development

| Candidate-defined instruction | Engineering impact |
|---|---|
| Tests must not use the implementation as their own oracle. | Led to an independent Python reference pricer and 7,988 reference rows. |
| Never invent benchmark numbers. | Required benchmark reports to be generated from raw JSON measurements and helped identify the incorrect workload description in incident 5. |
| Stop after each phase and report honestly. | Made it possible to identify implementation failures and unverified assumptions before proceeding. |
| Explicit error/status types instead of uncontrolled exceptions. | Encouraged predictable error handling and explicit solver failure reporting. |
| Round only at output boundaries. | Prevented premature rounding from contaminating intermediate financial calculations. |
| Pin dependencies and verify clean execution. | Led to hash-verified dependency retrieval and reproducible build requirements. |

## 5. Responsibilities Not Delegated to AI

The following activities remained the candidate's responsibility:

- Defining the complete project specification and engineering priorities.
- Establishing architectural requirements and acceptance criteria.
- Making final decisions where financial convention interpretations affected results.
- Reviewing phase reports, build results and test evidence.
- Creating the GitHub repository and managing commits and pushes.
- Configuring the repository remote and completing submission information.
- Reviewing the final deliverables and preparing for technical defense.

Local Docker and Linux execution were unavailable. These environments were therefore verified through GitHub Actions rather than claimed as locally tested.

## 6. Sign-off

AI tools assisted substantially with implementation, but the project requirements, architectural direction, verification strategy, acceptance criteria and final engineering decisions were under my responsibility.

I acknowledge the limitations and unresolved convention deviations documented above and accept responsibility for explaining the implementation, its assumptions, numerical methods, test strategy and engineering trade-offs during the technical defense.

**Candidate Name:** Pratul Santosh Singh  
**Date:** 06/12/2026

