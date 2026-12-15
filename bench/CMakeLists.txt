add_executable(wbsim-bench wbsim_bench.cpp)
target_link_libraries(wbsim-bench PRIVATE wbsim::core)
wbsim_warnings(wbsim-bench)
if(WBSIM_BUILD_TESTS)
    # Smoke test only: timings are never compared.
    add_test(NAME bench_smoke COMMAND wbsim-bench --quick)
endif()
