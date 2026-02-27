cmake_minimum_required(VERSION 3.16)

project(tradingengine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(tradingengine STATIC
    src/core/version.cpp
)

target_include_directories(tradingengine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

enable_testing()

add_executable(matching_engine_tests
    tests/smoke_test.cpp
)

target_link_libraries(matching_engine_tests
    PRIVATE
        tradingengine
)

add_test(NAME matching_engine_tests COMMAND matching_engine_tests)

