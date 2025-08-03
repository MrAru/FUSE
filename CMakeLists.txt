cmake_minimum_required(VERSION 3.16)

project(SmartOrderBookProject CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(
    SmartOrderBookApp
    src/main.cpp
    src/SmartOrderBook.cpp
    src/tests.cpp
)

target_include_directories(
    SmartOrderBookApp
    PUBLIC ${PROJECT_SOURCE_DIR}/include
)
