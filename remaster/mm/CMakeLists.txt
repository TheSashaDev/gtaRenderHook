cmake_minimum_required(VERSION 3.16)
project(samm LANGUAGES CXX)

# Header-only motion-matching runtime.
add_library(samm INTERFACE)
# samm builds on the saik IK core (remaster/ik).
target_include_directories(samm INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/../ik/include)
target_compile_features(samm INTERFACE cxx_std_17)

# Tests only when this directory is the top-level project (CI, local runs).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    enable_testing()
    foreach(t test_samm test_review)
        add_executable(${t} tests/${t}.cpp)
        target_link_libraries(${t} PRIVATE samm)
        if(MSVC)
            # /UNDEBUG keeps assert() active in Release test builds.
            target_compile_options(${t} PRIVATE /W4 /permissive- /EHsc /UNDEBUG)
        else()
            target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -UNDEBUG)
            if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
                # GCC -O3 false positive on the counting operator new/delete in test_review.
                target_compile_options(${t} PRIVATE -Wno-mismatched-new-delete)
            endif()
        endif()
        add_test(NAME ${t} COMMAND ${t})
    endforeach()
endif()
