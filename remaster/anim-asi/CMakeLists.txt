cmake_minimum_required(VERSION 3.16)
project(remaster_unified_anim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Header-only dependencies live next to this module in the repo.
set(REMASTER_ANIM_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/../ik/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../mm/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Portable tests (engine-independent logic).
enable_testing()
foreach(t test_mm_controller test_pose_space test_reactions test_ik_pipeline_reactions test_integrated_pipeline test_reaction_providers)
    add_executable(${t} tests/${t}.cpp)
    target_include_directories(${t} PRIVATE ${REMASTER_ANIM_INCLUDES})
    if(MSVC)
        # /UNDEBUG keeps assert() active in Release test builds.
        target_compile_options(${t} PRIVATE /W4 /permissive- /EHsc /UNDEBUG)
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -D_GLIBCXX_ASSERTIONS -UNDEBUG)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${t} PRIVATE -Wno-mismatched-new-delete)
        endif()
    endif()
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# The plugin: 32-bit Windows only (GTA SA 1.0 US is a 32-bit process).
# Static CRT so players don't need a VC++ redistributable for the .asi to load.
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(remaster_anim SHARED src/dllmain.cpp)
    target_include_directories(remaster_anim PRIVATE ${REMASTER_ANIM_INCLUDES})
    target_compile_definitions(remaster_anim PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    set_target_properties(remaster_anim PROPERTIES
        OUTPUT_NAME "remaster_anim"
        SUFFIX ".asi"
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(MSVC)
        target_compile_options(remaster_anim PRIVATE /W4 /permissive- /EHsc)
    endif()
endif()
