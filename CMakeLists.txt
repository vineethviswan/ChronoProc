cmake_minimum_required(VERSION 3.16)
project(Cpp2Html LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(Cpp2Html main.cpp)

# System silences the warnings coming from third-party headers
target_include_directories(Cpp2Html SYSTEM PRIVATE
        ${PROJECT_SOURCE_DIR}/vendor/httplib
        ${PROJECT_SOURCE_DIR}/vendor/json
        ${PROJECT_SOURCE_DIR}/public
)

# httplib uses threads on both platforms.
target_link_libraries(Cpp2Html PRIVATE Threads::Threads)
if (WIN32)
       # cpp-httplib requires Windows 10 or later.
       target_compile_definitions(Cpp2Html PRIVATE _WIN32_WINNT=0x0A00)
       target_link_libraries(Cpp2Html PRIVATE ws2_32)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
       if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 10)
              message(FATAL_ERROR "GCC 10 or newer is required for C++20; found ${CMAKE_CXX_COMPILER_VERSION}")
       endif ()
else ()
       message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}; this project supports Windows and Linux")
endif ()

if (MSVC)
       target_compile_options(Cpp2Html PRIVATE /W4 /permissive-)
else ()
       target_compile_options(Cpp2Html PRIVATE -Wall -Wextra -Wpedantic)
endif ()



