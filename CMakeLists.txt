cmake_minimum_required(VERSION 3.16)
project(wbsim_core VERSION 0.1.0 LANGUAGES CXX
        DESCRIPTION "Engine-independent wound ballistics physics core")

option(WBSIM_BUILD_TESTS "Build the validation suite" ${PROJECT_IS_TOP_LEVEL})
option(WBSIM_BUILD_EXAMPLES "Build examples and the wbsim-shot tool" ${PROJECT_IS_TOP_LEVEL})
option(WBSIM_BUILD_CALIBRATION "Build the calibration fitting tools" OFF)

include(GNUInstallDirs)

# Header-only library target: wbsim::core
add_library(wbsim_core INTERFACE)
add_library(wbsim::core ALIAS wbsim_core)
target_include_directories(wbsim_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(wbsim_core INTERFACE cxx_std_17)

function(wbsim_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

if(WBSIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(WBSIM_BUILD_EXAMPLES)
    add_subdirectory(examples)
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
     "include(\"\${CMAKE_CURRENT_LIST_DIR}/wbsim_coreTargets.cmake\")\n")
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfigVersion.cmake
    COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/wbsim_coreConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/wbsim_core)
