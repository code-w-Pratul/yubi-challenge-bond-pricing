add_executable(yubi_bench bench_pricing.cpp)
target_link_libraries(yubi_bench PRIVATE yubi benchmark::benchmark)
