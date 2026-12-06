add_executable(yubi_tests
  test_date.cpp
  test_day_count.cpp
  test_day_count_reference.cpp
  test_validation.cpp
  test_schedule.cpp
  test_cashflows.cpp
  test_schedule_reference.cpp
  test_pricing.cpp
  test_pricing_reference.cpp
  test_yield_solver.cpp
  test_yield_solver_reference.cpp
  test_analytics.cpp
  test_analytics_reference.cpp
  test_io.cpp
  test_cli_integration.cpp
)
target_link_libraries(yubi_tests PRIVATE yubi GTest::gtest_main)
target_include_directories(yubi_tests SYSTEM PRIVATE "${YUBI_NLOHMANN_INCLUDE}")
add_dependencies(yubi_tests yubi_cli)  # integration tests execute the real CLI binary
target_compile_definitions(yubi_tests PRIVATE
  YUBI_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
  YUBI_SAMPLE_PATH="${PROJECT_SOURCE_DIR}/data/sample_bonds.json"
  YUBI_TEST_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}"
  YUBI_CLI_PATH="$<TARGET_FILE:yubi_cli>")

include(GoogleTest)
gtest_discover_tests(yubi_tests)
