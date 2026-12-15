# Unit tests (dependency-free harness in harness.h). One executable; CTest runs each suite separately.
set(WBSIM_UNIT_SOURCES main.cpp test_vec3.cpp test_presets.cpp test_penetration.cpp test_bleeding.cpp test_forensics.cpp test_invariants.cpp test_input_check.cpp test_scenario.cpp test_montecarlo.cpp test_plots.cpp)
add_executable(wbsim_unit ${WBSIM_UNIT_SOURCES})
target_link_libraries(wbsim_unit PRIVATE wbsim::core)
wbsim_warnings(wbsim_unit)
target_compile_definitions(wbsim_unit PRIVATE WBSIM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
foreach(suite vec3 tissue projectile penetration bleeding damage rof shotgun casing invariants input json scenario montecarlo plots)
    add_test(NAME unit_${suite} COMMAND wbsim_unit ${suite})
endforeach()
