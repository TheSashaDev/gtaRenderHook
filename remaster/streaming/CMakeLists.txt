cmake_minimum_required(VERSION 3.21)
project(gta_rh_streaming LANGUAGES CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(CTest)
find_package(Threads REQUIRED)

add_library(tex_streaming INTERFACE)
target_include_directories(tex_streaming INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(tex_streaming INTERFACE cxx_std_17)

add_executable(test_streaming tests/test_streaming.cpp)
target_link_libraries(test_streaming PRIVATE tex_streaming Threads::Threads)
target_compile_options(test_streaming PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic;-Wshadow;-Wconversion;-Werror>)
if(MSVC)
    target_compile_options(test_streaming PRIVATE /UNDEBUG)
endif()

add_executable(test_windows_macros tests/test_windows_macros.cpp)
target_link_libraries(test_windows_macros PRIVATE tex_streaming Threads::Threads)
target_compile_options(test_windows_macros PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic;-Wshadow;-Wconversion;-Werror>)
if(MSVC)
    target_compile_options(test_windows_macros PRIVATE /UNDEBUG)
endif()

add_test(NAME streaming_unit COMMAND test_streaming)
add_test(NAME streaming_windows_macros COMMAND test_windows_macros)
