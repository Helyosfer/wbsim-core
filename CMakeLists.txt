cmake_minimum_required(VERSION 3.16)
# The version is read from include/wbsim/version.h (single source of truth).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/wbsim/version.h" _wbsim_version_line
     REGEX "^#define WBSIM_VERSION_STRING \"[0-9]+\\.[0-9]+\\.[0-9]+\"")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" _wbsim_version "${_wbsim_version_line}")
project(wbsim_core VERSION ${_wbsim_version} LANGUAGES CXX
        DESCRIPTION "Engine-independent wound ballistics physics core")

option(WBSIM_BUILD_TESTS "Build the validation suite" ${PROJECT_IS_TOP_LEVEL})
option(WBSIM_BUILD_EXAMPLES "Build examples and the wbsim-shot tool" ${PROJECT_IS_TOP_LEVEL})
option(WBSIM_BUILD_CALIBRATION "Build the calibration fitting tools" OFF)
option(WBSIM_BUILD_C_API "Build the C interface shared library (wbsim_c) used by the Python bindings" ${PROJECT_IS_TOP_LEVEL})
option(WBSIM_BUILD_BENCH "Build the wbsim-bench micro-benchmark" ${PROJECT_IS_TOP_LEVEL})

include(GNUInstallDirs)

# Header-only library target: wbsim::core
add_library(wbsim_core INTERFACE)
add_library(wbsim::core ALIAS wbsim_core)
# Installed as wbsim::core too (without this the exported name would be wbsim::wbsim_core).
set_target_properties(wbsim_core PROPERTIES EXPORT_NAME core)
target_include_directories(wbsim_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(wbsim_core INTERFACE cxx_std_17)
# montecarlo.h can run shots on std::thread (RunMonteCarlo's threads argument).
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
target_link_libraries(wbsim_core INTERFACE Threads::Threads)

option(WBSIM_STRICT_WARNINGS "Enable the extended warning set used in CI" OFF)
option(WBSIM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(WBSIM_SANITIZE "" CACHE STRING "Sanitizers for tests and examples, e.g. address,undefined (GCC/Clang only)")

function(wbsim_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
        if(WBSIM_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(WBSIM_STRICT_WARNINGS)
            # -Wsign-conversion is left out on purpose: tissue ids are plain ints that index std::vector,
            # and casting every index would make the physics code harder to read than it makes it safer.
            target_compile_options(${target} PRIVATE
                -Wshadow -Wconversion -Wno-sign-conversion -Wdouble-promotion -Wcast-qual
                -Wformat=2 -Wundef -Wnull-dereference -Wimplicit-fallthrough)
        endif()
        if(WBSIM_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
    if(WBSIM_SANITIZE AND NOT MSVC)
        target_compile_options(${target} PRIVATE -fsanitize=${WBSIM_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(${target} PRIVATE -fsanitize=${WBSIM_SANITIZE})
    endif()
endfunction()

if(WBSIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(WBSIM_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(WBSIM_BUILD_C_API)
    enable_language(C)
    add_subdirectory(src)
endif()
if(WBSIM_BUILD_BENCH)
    add_subdirectory(bench)
endif()
if(WBSIM_BUILD_CALIBRATION)
    add_subdirectory(tools/calibration)
endif()

# Install + CMake package config (find_package(wbsim_core) -> wbsim::core)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS wbsim_core EXPORT wbsim_coreTargets)
install(EXPORT wbsim_coreTargets NAMESPACE wbsim:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/wbsim_core)
include(CMakePackageConfigHelpers)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfig.cmake
     "include(CMakeFindDependencyMacro)\nset(THREADS_PREFER_PTHREAD_FLAG ON)\nfind_dependency(Threads)\ninclude(\"\${CMAKE_CURRENT_LIST_DIR}/wbsim_coreTargets.cmake\")\n")
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfigVersion.cmake
    COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/wbsim_core)

# pkg-config: `pkg-config --cflags --libs wbsim_core` (header-only; -pthread for the threaded Monte Carlo).
if(CMAKE_USE_PTHREADS_INIT AND NOT APPLE)
    set(WBSIM_PC_THREADS "-pthread")
else()
    set(WBSIM_PC_THREADS "")
endif()
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/cmake/wbsim_core.pc.in ${CMAKE_CURRENT_BINARY_DIR}/wbsim_core.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/wbsim_core.pc DESTINATION ${CMAKE_INSTALL_DATADIR}/pkgconfig)
