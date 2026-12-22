cmake_minimum_required(VERSION 3.26)

project(ai_agent_2d_engine VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(FetchContent)

option(ENGINE_ENABLE_ASAN "Enable AddressSanitizer for engine targets" OFF)
option(ENGINE_ENABLE_STATIC_ANALYSIS "Enable compiler static analysis for engine targets" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.10
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(SDL3 nlohmann_json)

find_package(OpenGL REQUIRED)

function(engine_target_defaults target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc)
        if(ENGINE_ENABLE_STATIC_ANALYSIS)
            target_compile_options(${target} PRIVATE /analyze)
        endif()
        if(ENGINE_ENABLE_ASAN)
            target_compile_options(${target} PRIVATE /fsanitize=address)
            target_link_options(${target} PRIVATE /INCREMENTAL:NO /fsanitize=address)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow)
        if(ENGINE_ENABLE_ASAN)
            target_compile_options(${target} PRIVATE -fsanitize=address -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address)
        endif()
    endif()
endfunction()

add_library(engine_core
    src/core/project.cpp
    src/core/simulation.cpp
)
target_include_directories(engine_core PUBLIC include)
target_link_libraries(engine_core PUBLIC nlohmann_json::nlohmann_json)
engine_target_defaults(engine_core)

add_library(engine_graphics src/renderer/opengl_renderer.cpp)
target_include_directories(engine_graphics PUBLIC include)
target_link_libraries(engine_graphics PUBLIC SDL3::SDL3-static OpenGL::GL)
engine_target_defaults(engine_graphics)

add_executable(agent2d
    src/app/main.cpp
    src/test_support/self_tests.cpp
)
target_compile_definitions(agent2d PRIVATE SDL_MAIN_HANDLED)
target_link_libraries(agent2d PRIVATE engine_core engine_graphics SDL3::SDL3-static)
engine_target_defaults(agent2d)

if(BUILD_TESTING)
    add_test(NAME engine_self_tests COMMAND agent2d test)
    add_test(
        NAME validate_sample_project
        COMMAND agent2d validate --project "${CMAKE_SOURCE_DIR}/samples/minimal/project.json"
    )
    add_test(
        NAME headless_smoke
        COMMAND agent2d run --headless --project "${CMAKE_SOURCE_DIR}/samples/minimal/project.json" --frames 120 --seed 42
    )
    add_test(
        NAME invalid_input_json_and_exit_code
        COMMAND "${CMAKE_COMMAND}"
            "-DAGENT2D_EXE=$<TARGET_FILE:agent2d>"
            "-DPROJECT_DIR=${CMAKE_SOURCE_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tests/verify_invalid_input.cmake"
    )
    set_tests_properties(
        engine_self_tests validate_sample_project headless_smoke invalid_input_json_and_exit_code
        PROPERTIES TIMEOUT 30
    )
endif()
