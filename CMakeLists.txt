cmake_minimum_required(VERSION 3.20)
project(hft_backtest CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(backtest
  backtest/src/order_book.cpp
  backtest/src/latency.cpp
  backtest/src/market_data.cpp
  backtest/src/engine.cpp
  backtest/src/metrics.cpp
  backtest/src/strategy.cpp
)

target_include_directories(backtest PUBLIC backtest/include)

add_executable(backtest_cli backtest/src/main.cpp)
target_link_libraries(backtest_cli PRIVATE backtest)

add_executable(example_stoikov backtest/examples/stoikov_mm.cpp)
target_link_libraries(example_stoikov PRIVATE backtest)
add_executable(example_taker backtest/examples/taker_rebate.cpp)
target_link_libraries(example_taker PRIVATE backtest)

include(CTest)
add_executable(test_order_book backtest/tests/test_order_book.cpp)
target_link_libraries(test_order_book PRIVATE backtest)
add_test(NAME test_order_book COMMAND test_order_book)

add_executable(test_latency backtest/tests/test_latency.cpp)
target_link_libraries(test_latency PRIVATE backtest)
add_test(NAME test_latency COMMAND test_latency)

add_executable(test_engine_fills backtest/tests/test_engine_fills.cpp)
target_link_libraries(test_engine_fills PRIVATE backtest)
add_test(NAME test_engine_fills COMMAND test_engine_fills)
