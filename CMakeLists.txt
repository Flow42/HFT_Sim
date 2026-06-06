cmake_minimum_required(VERSION 3.25)
project(hft_sim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(HFT_BUILD_TESTS "Build tests" ON)

add_library(hft_core
  backend/src/analytics.cpp
  backend/src/data.cpp
  backend/src/execution.cpp
  backend/src/order_book.cpp
  backend/src/replay.cpp
  backend/src/simulation.cpp
  backend/src/strategy.cpp
)
target_include_directories(hft_core PUBLIC backend/include)
target_compile_options(hft_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

add_executable(hft_sim backend/src/main.cpp backend/src/ws_server.cpp)
target_link_libraries(hft_sim PRIVATE hft_core pthread)

add_executable(hft_bench backend/src/bench_main.cpp)
target_link_libraries(hft_bench PRIVATE hft_core)

if(HFT_BUILD_TESTS)
  enable_testing()
  add_executable(hft_tests backend/tests/test_core.cpp)
  target_link_libraries(hft_tests PRIVATE hft_core)
  add_test(NAME hft_tests COMMAND hft_tests)
endif()
