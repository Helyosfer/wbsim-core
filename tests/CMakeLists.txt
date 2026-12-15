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

add_subdirectory(header)
