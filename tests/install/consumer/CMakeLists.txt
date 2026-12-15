# A project that uses an installed wbsim-core, as a user would (tests/install/run.cmake builds it).
cmake_minimum_required(VERSION 3.16)
project(wbsim_consumer LANGUAGES CXX)

find_package(wbsim_core 0.2 REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE wbsim::core)

if(TARGET wbsim::c)
    enable_language(C)
    add_executable(consumer_c main.c)
    target_link_libraries(consumer_c PRIVATE wbsim::c)
endif()
