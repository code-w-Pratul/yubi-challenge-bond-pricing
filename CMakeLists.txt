cmake_minimum_required(VERSION 3.20)
project(YubiBondEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(YUBI_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
option(YUBI_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(YUBI_BUILD_TESTS "Build unit tests" ON)
option(YUBI_BUILD_BENCHMARKS "Build Google Benchmark workloads (downloads Google Benchmark)" OFF)

# Warning/sanitizer flags: GCC and Clang only (MSVC is not a supported toolchain).
add_library(yubi_options INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(yubi_options INTERFACE -Wall -Wextra -Wpedantic)
  if(YUBI_WARNINGS_AS_ERRORS)
    target_compile_options(yubi_options INTERFACE -Werror)
  endif()
  if(YUBI_SANITIZE)
    target_compile_options(yubi_options INTERFACE
      -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    target_link_options(yubi_options INTERFACE -fsanitize=address,undefined)
  endif()
else()
  message(FATAL_ERROR "Unsupported compiler ${CMAKE_CXX_COMPILER_ID}: use GCC or Clang.")
endif()

# ---- Pinned third-party code (exact commits; tags noted).
include(FetchContent)
# nlohmann/json v3.11.3. Used only by the io module and the integration test.
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG        9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03
)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json)
# Headers are consumed as a SYSTEM include dir so third-party code never trips -Werror.
set(YUBI_NLOHMANN_INCLUDE "${nlohmann_json_SOURCE_DIR}/include")

# Modules: domain (Date, Result, Bond), conventions (day counts), validation,
# schedule, cashflows, pricing, yield_solver, analytics, engine (orchestration, no
# formulas), io (JSON text <-> structs, no formulas).
add_library(yubi
  src/domain/date.cpp
  src/conventions/day_count.cpp
  src/validation/validation.cpp
  src/schedule/schedule.cpp
  src/cashflows/cashflows.cpp
  src/pricing/pricing.cpp
  src/yield_solver/yield_solver.cpp
  src/analytics/analytics.cpp
  src/engine/engine.cpp
  src/io/json_io.cpp
)
target_include_directories(yubi PUBLIC include)
target_include_directories(yubi SYSTEM PRIVATE "${YUBI_NLOHMANN_INCLUDE}")
target_link_libraries(yubi PUBLIC yubi_options)

add_executable(yubi_cli src/cli/main.cpp)
target_link_libraries(yubi_cli PRIVATE yubi)

if(YUBI_BUILD_TESTS)
  enable_testing()
  # GoogleTest v1.15.2, pinned to its exact commit.
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        b514bdc898e2951020cbdca1304b75f5950d1f59
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  add_subdirectory(tests)
endif()

if(YUBI_BUILD_BENCHMARKS)
  # Google Benchmark v1.9.4, pinned to its exact commit.
  FetchContent_Declare(googlebenchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG        eddb0241389718a23a42db6af5f0164b6e0139af
  )
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googlebenchmark)
  add_subdirectory(bench)
endif()
