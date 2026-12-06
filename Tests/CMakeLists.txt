# Unit tests for the engine-independent parts of Racket (physics + audio mapping).
# Needs only a C++17 compiler and CMake; no Unreal Engine.
#
#   cmake -S Tests -B build/tests -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/tests --config Release
#   build/tests/bin/racket_tests
cmake_minimum_required(VERSION 3.16)
project(RacketTests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RACKET_COVERAGE "Instrument with gcov (GCC/Clang only)" OFF)

# Same output folder for every generator/config, so scripts and CI know where the binary is.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
foreach(CFG DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/bin)
endforeach()

set(RACKET_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../Source/Racket)

add_executable(racket_tests
  main.cpp
  test_sim.cpp
  test_audio.cpp
  test_game.cpp
  ${RACKET_SRC}/RacketSim.cpp)

target_compile_definitions(racket_tests PRIVATE RACKET_CONFIG_JSON_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../config.json")

# shim/ provides CoreMinimal.h etc. in place of Unreal Engine.
target_include_directories(racket_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shim ${RACKET_SRC})

if(MSVC)
  target_compile_options(racket_tests PRIVATE /W4 /permissive-)
else()
  target_compile_options(racket_tests PRIVATE -Wall -Wextra)
endif()

if(RACKET_COVERAGE AND NOT MSVC)
  target_compile_options(racket_tests PRIVATE -O0 -g --coverage)
  target_link_options(racket_tests PRIVATE --coverage)
endif()

enable_testing()
add_test(NAME racket_tests COMMAND racket_tests)
