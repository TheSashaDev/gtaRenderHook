cmake_minimum_required(VERSION 3.20)
project(saragdoll LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
option(SARAGDOLL_FETCH_JOLT "Fetch pinned Jolt release" ON)

add_library(saragdoll_headers INTERFACE)
target_include_directories(saragdoll_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(saragdoll_headers INTERFACE cxx_std_17)

if(SARAGDOLL_FETCH_JOLT)
  # Jolt v5.2.0's CMake project lives in Build/, not at the archive root.
  # These cache options must be set before MakeAvailable so the library and
  # consumers see the same ABI-affecting JPH_* definitions.
  FetchContent_Declare(jolt
    URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.2.0.tar.gz
    SOURCE_SUBDIR Build)
  set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
  set(CROSS_PLATFORM_DETERMINISTIC OFF CACHE BOOL "" FORCE)
  set(OBJECT_LAYER_BITS 16 CACHE STRING "" FORCE)
  set(USE_ASSERTS OFF CACHE BOOL "" FORCE)
  set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
  set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
  set(DEBUG_RENDERER_IN_DISTRIBUTION OFF CACHE BOOL "" FORCE)
  set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
  set(PROFILER_IN_DISTRIBUTION OFF CACHE BOOL "" FORCE)
  set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
  set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
  set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
  set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
  set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_MSVC_RUNTIME_LIBRARY ON CACHE BOOL "" FORCE)
  set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
  # GTA SA's Win32 target must run on old SSE2-era CPUs. Jolt's CMake
  # defaults enable newer instruction sets; disable every optional set.
  set(USE_SSE4_1 OFF CACHE BOOL "" FORCE)
  set(USE_SSE4_2 OFF CACHE BOOL "" FORCE)
  set(USE_AVX OFF CACHE BOOL "" FORCE)
  set(USE_AVX2 OFF CACHE BOOL "" FORCE)
  set(USE_AVX512 OFF CACHE BOOL "" FORCE)
  set(USE_F16C OFF CACHE BOOL "" FORCE)
  set(USE_LZCNT OFF CACHE BOOL "" FORCE)
  set(USE_TZCNT OFF CACHE BOOL "" FORCE)
  set(USE_FMADD OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(jolt)
endif()

add_executable(saragdoll_tests tests/test_ragdoll.cpp)
target_link_libraries(saragdoll_tests PRIVATE saragdoll_headers)
if(MSVC)
  # /UNDEBUG keeps assert() active in Release test builds.
  target_compile_options(saragdoll_tests PRIVATE /W4 /permissive- /EHsc /UNDEBUG)
else()
  target_compile_options(saragdoll_tests PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -UNDEBUG)
  target_compile_definitions(saragdoll_tests PRIVATE _GLIBCXX_ASSERTIONS)
endif()
enable_testing()
add_test(NAME saragdoll_tests COMMAND saragdoll_tests)

add_library(saragdoll_jolt_adapter INTERFACE)
# Linking the Jolt target propagates all JPH_* definitions and include paths;
# do not duplicate them manually in this target.
target_link_libraries(saragdoll_jolt_adapter INTERFACE saragdoll_headers Jolt)
target_compile_definitions(saragdoll_jolt_adapter INTERFACE SARAGDOLL_JOLT_ABI_GUARD=0x05020000)
if(TARGET Jolt)
  target_compile_definitions(Jolt PUBLIC SARAGDOLL_JOLT_ABI_GUARD=0x05020000)
endif()
target_compile_definitions(saragdoll_jolt_adapter INTERFACE SARAGDOLL_WITH_JOLT=1)
if(SARAGDOLL_FETCH_JOLT)
  add_executable(saragdoll_jolt_adapter_test tests/test_jolt_adapter.cpp)
  target_link_libraries(saragdoll_jolt_adapter_test PRIVATE saragdoll_jolt_adapter)
  target_compile_features(saragdoll_jolt_adapter_test PRIVATE cxx_std_17)
  # Jolt's own headers are not -Wconversion/-Wshadow clean on every GCC, and
  # they are not SYSTEM includes here, so this target warns but never fails.
  if(MSVC)
    target_compile_options(saragdoll_jolt_adapter_test PRIVATE /W3 /EHsc /UNDEBUG)
  else()
    target_compile_options(saragdoll_jolt_adapter_test PRIVATE -Wall -Wextra -UNDEBUG)
  endif()
  add_test(NAME saragdoll_jolt_adapter_test COMMAND saragdoll_jolt_adapter_test)
endif()
