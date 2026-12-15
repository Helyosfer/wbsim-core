# Stable C interface (include/wbsim/c/wbsim_c.h) as a shared library, for C programs and language bindings.
add_library(wbsim_c SHARED wbsim_c.cpp)
add_library(wbsim::c ALIAS wbsim_c)
target_link_libraries(wbsim_c PRIVATE wbsim::core)
target_include_directories(wbsim_c PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(wbsim_c PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
if(NOT SKBUILD)
    # Versioned file names (libwbsim_c.so.1); not in a Python wheel, which cannot hold symlinks.
    set_target_properties(wbsim_c PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION 1)
endif()
wbsim_warnings(wbsim_c)

if(SKBUILD)
    # Python wheel (pyproject.toml): the library goes next to the ctypes wrapper.
    install(TARGETS wbsim_c LIBRARY DESTINATION wbsim COMPONENT python RUNTIME DESTINATION wbsim COMPONENT python)
else()
    # Exported with the header-only target: find_package(wbsim_core) also provides wbsim::c.
    set_target_properties(wbsim_c PROPERTIES EXPORT_NAME c)
    install(TARGETS wbsim_c EXPORT wbsim_coreTargets
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(WBSIM_BUILD_TESTS)
    # C example: compiled as C, so the header is checked to be valid C.
    add_executable(wbsim_c_example ${PROJECT_SOURCE_DIR}/examples/c_api.c)
    target_link_libraries(wbsim_c_example PRIVATE wbsim_c)
    set_target_properties(wbsim_c_example PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    if(MSVC)
        target_compile_options(wbsim_c_example PRIVATE /W4 /WX)
    else()
        target_compile_options(wbsim_c_example PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    if(WBSIM_SANITIZE AND NOT MSVC)
        target_link_options(wbsim_c_example PRIVATE -fsanitize=${WBSIM_SANITIZE})
    endif()
    add_test(NAME c_api_example COMMAND wbsim_c_example)
    if(WIN32)
        set_tests_properties(c_api_example PROPERTIES ENVIRONMENT "PATH=$<TARGET_FILE_DIR:wbsim_c>;$ENV{PATH}")
    endif()

    # Python cannot load a sanitizer-instrumented library unless the sanitizer runtime is preloaded, so the
    # Python tests are skipped in sanitizer builds (the C example covers the library there).
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND AND NOT WBSIM_SANITIZE)
        add_test(NAME python_bindings
                 COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/python/tests/test_wbsim.py)
        set_tests_properties(python_bindings PROPERTIES
            ENVIRONMENT "WBSIM_LIBRARY=$<TARGET_FILE:wbsim_c>;WBSIM_SOURCE_DIR=${PROJECT_SOURCE_DIR}")
        add_test(NAME python_example
                 COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/python/examples/penetration_vs_velocity.py)
        set_tests_properties(python_example PROPERTIES
            ENVIRONMENT "WBSIM_LIBRARY=$<TARGET_FILE:wbsim_c>"
            PASS_REGULAR_EXPRESSION "250 +127")
    endif()
endif()
