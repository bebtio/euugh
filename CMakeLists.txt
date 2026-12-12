cmake_minimum_required(VERSION 3.18)
project("euuugh" LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBEVDEV REQUIRED IMPORTED_TARGET libevdev)

add_executable(${PROJECT_NAME} main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::LIBEVDEV)
target_include_directories(${PROJECT_NAME} PRIVATE "./")
