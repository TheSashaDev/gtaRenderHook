cmake_minimum_required(VERSION 3.16)
project(saik LANGUAGES CXX)

# Header-only IK core.
add_library(saik INTERFACE)
target_include_directories(saik INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(saik INTERFACE cxx_std_17)

# Tests only when this directory is the top-level project (CI, local runs).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    add_executable(test_saik tests/test_saik.cpp tests/minmax_macro_guard.cpp)
    target_link_libraries(test_saik PRIVATE saik)
    if(MSVC)
        # The robustness tests overflow floats on purpose (FLT_MAX, inf); MSVC may
        # report that as C4756/C4723 after inlining, which is expected here.
        target_compile_options(test_saik PRIVATE /W4 /WX /permissive- /EHsc /wd4756 /wd4723)
    else()
        target_compile_options(test_saik PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror)
    endif()
    add_test(NAME test_saik COMMAND test_saik)
endif()
