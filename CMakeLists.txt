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

# ---- Pinned third-party code.
# Each dependency is a fixed archive verified by SHA-256 (CMake refuses a mismatching download).
# Archives replaced `git clone` because cloning took ~6 minutes on first configure; the archives
# download in seconds. The SHA-256 values were computed from downloads on 2026-12-06.
include(FetchContent)
# nlohmann/json v3.11.3 (official release asset). Used only by the io module and the integration test.
FetchContent_Declare(nlohmann_json
  URL      https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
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
  # GoogleTest v1.15.2: archive of commit b514bdc898e2951020cbdca1304b75f5950d1f59.
  FetchContent_Declare(googletest
    URL      https://github.com/google/googletest/archive/b514bdc898e2951020cbdca1304b75f5950d1f59.tar.gz
    URL_HASH SHA256=9257316d65d6259f6596bc4fa5464092305ab3f3d9dc6d7e5780ab462d8baa64
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  add_subdirectory(tests)
endif()

if(YUBI_BUILD_BENCHMARKS)
  # Google Benchmark v1.9.4: archive of commit eddb0241389718a23a42db6af5f0164b6e0139af.
  FetchContent_Declare(googlebenchmark
    URL      https://github.com/google/benchmark/archive/eddb0241389718a23a42db6af5f0164b6e0139af.tar.gz
    URL_HASH SHA256=5580831930bafe41ecb74f2af47d9adcec25d5bb02c30228d37b7032e0aa6122
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googlebenchmark)
  add_subdirectory(bench)
endif()
