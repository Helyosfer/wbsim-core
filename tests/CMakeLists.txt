add_executable(wbsim_validate validate.cpp)
target_link_libraries(wbsim_validate PRIVATE wbsim::core)
wbsim_warnings(wbsim_validate)
# GCC 12-13 report a false -Wnonnull inside std::vector assignment from an initializer list at -O2
# (a known compiler false positive). The library header itself is not affected.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(wbsim_validate PRIVATE -Wno-nonnull)
endif()

# 1) Every validation check must pass (exit code 0).
add_test(NAME validate COMMAND wbsim_validate)

# 2) Calibrated outputs must match the committed reference values (regression guard).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME reference
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_reference.py
                     $<TARGET_FILE:wbsim_validate> ${CMAKE_CURRENT_SOURCE_DIR}/reference.txt)
endif()

# 3) Full validator output is identical on every platform and compiler (determinism guard).
#    The validator prints values to two decimals; a difference means a platform-dependent result.
if(Python3_FOUND)
    add_test(NAME determinism
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_output.py
                     $<TARGET_FILE:wbsim_validate> ${CMAKE_CURRENT_SOURCE_DIR}/validate_output.txt)
endif()

# 4) The single-header distribution behaves exactly like the modules (same golden output).
add_executable(wbsim_validate_single validate.cpp)
target_include_directories(wbsim_validate_single PRIVATE ${PROJECT_SOURCE_DIR}/single_include)
target_compile_definitions(wbsim_validate_single PRIVATE WBSIM_SINGLE_HEADER)
target_compile_features(wbsim_validate_single PRIVATE cxx_std_17)
wbsim_warnings(wbsim_validate_single)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(wbsim_validate_single PRIVATE -Wno-nonnull)
endif()
if(Python3_FOUND)
    add_test(NAME single_header
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_output.py
                     $<TARGET_FILE:wbsim_validate_single> ${CMAKE_CURRENT_SOURCE_DIR}/validate_output.txt)
    add_test(NAME parameters_doc_up_to_date
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_parameters.py --check)
    add_test(NAME validation_report_up_to_date
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_validation_report.py
                     $<TARGET_FILE:wbsim_validate> --check)
    add_test(NAME version_consistent
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_version.py ${PROJECT_VERSION})
    add_test(NAME doc_facts_up_to_date
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_doc_facts.py $<TARGET_FILE:wbsim_validate>)
    add_test(NAME amalgamation_up_to_date
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/amalgamate.py --check)
endif()

add_subdirectory(header)
add_subdirectory(unit)

# 5) Install the build into a temporary prefix and build a consumer project against it
#    (find_package(wbsim_core), wbsim::core, wbsim::c, pkg-config file). Not in sanitizer builds.
if(NOT WBSIM_SANITIZE)
    add_test(NAME install_and_consume
             COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${PROJECT_BINARY_DIR} -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/install-test -DCONFIG=$<CONFIG>
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/install/run.cmake)
endif()
