cmake_minimum_required(VERSION 3.28)

project(nacar VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(NACAR_BUILD_TESTS "Build the unit tests" ON)
option(NACAR_WERROR "Treat compiler warnings as errors" ON)
set(NACAR_SANITIZE "" CACHE STRING "Sanitizer: empty, address or thread")
option(NACAR_COVERAGE "Build with clang source-based coverage" OFF)
option(NACAR_FUZZ "Build libFuzzer targets" OFF)

if(NOT "${NACAR_SANITIZE}" MATCHES "^(|address|thread)$")
  message(FATAL_ERROR "NACAR_SANITIZE must be empty, address or thread")
endif()

include(cmake/nacar-warnings.cmake)
include(cmake/nacar-sanitizers.cmake)
include(cmake/nacar-hardening.cmake)
include(cmake/nacar-release.cmake)
include(cmake/nacar-tail-calls.cmake)
include(cmake/nacar-module.cmake)

find_package(tl-expected REQUIRED)
find_package(fmt REQUIRED)
find_package(utf8proc REQUIRED)
find_package(Threads REQUIRED)

if(NACAR_BUILD_TESTS)
  find_package(Catch2 3 REQUIRED)
  include(Catch)
endif()

add_subdirectory(src)

if(NACAR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
