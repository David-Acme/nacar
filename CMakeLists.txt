cmake_minimum_required(VERSION 3.28)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

project(nacar VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/nacar-platform.cmake)
include(cmake/nacar-tzdata.cmake)
include(cmake/nacar-plurals.cmake)
if(WIN32)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
endif()

option(NACAR_BUILD_TESTS "Build the unit tests" ON)
option(NACAR_BUILD_EXAMPLES "Build the example programs" ON)
option(NACAR_WERROR "Treat compiler warnings as errors" ON)
set(NACAR_SANITIZE "" CACHE STRING "Sanitizer: empty, address or thread")
option(NACAR_COVERAGE "Build with clang source-based coverage" OFF)
option(NACAR_FUZZ "Build libFuzzer targets" OFF)
set(NACAR_FUZZ_SECONDS 60 CACHE STRING "Seconds that each libFuzzer target runs under ctest -L fuzz")

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(NACAR_LOG_MIN_LEVEL_DEFAULT debug)
else()
  set(NACAR_LOG_MIN_LEVEL_DEFAULT info)
endif()
set(NACAR_LOG_MIN_LEVEL "${NACAR_LOG_MIN_LEVEL_DEFAULT}" CACHE STRING
  "Compile-time minimum log level: trace, debug, info, warn or error")
set_property(CACHE NACAR_LOG_MIN_LEVEL PROPERTY STRINGS trace debug info warn error)

if(NOT "${NACAR_SANITIZE}" MATCHES "^(|address|thread)$")
  message(FATAL_ERROR "NACAR_SANITIZE must be empty, address or thread")
endif()

if(MSVC AND (NOT "${NACAR_SANITIZE}" STREQUAL "" OR NACAR_COVERAGE OR NACAR_FUZZ))
  message(FATAL_ERROR "NACAR_SANITIZE, NACAR_COVERAGE and NACAR_FUZZ need a Clang or GCC driver")
endif()

if(NOT "${NACAR_LOG_MIN_LEVEL}" MATCHES "^(trace|debug|info|warn|error)$")
  message(FATAL_ERROR "NACAR_LOG_MIN_LEVEL must be trace, debug, info, warn or error")
endif()

if(NOT "${NACAR_FUZZ_SECONDS}" MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "NACAR_FUZZ_SECONDS must be a positive integer")
endif()

include(cmake/nacar-warnings.cmake)
include(cmake/nacar-sanitizers.cmake)
include(cmake/nacar-hardening.cmake)
include(cmake/nacar-release.cmake)
include(cmake/nacar-tail-calls.cmake)
include(cmake/nacar-module.cmake)
include(cmake/nacar-embed.cmake)
include(cmake/nacar-test-tz.cmake)

find_package(tl-expected REQUIRED)
find_package(fmt REQUIRED)
find_package(utf8proc REQUIRED)
find_package(FastFloat REQUIRED)
find_package(yoga REQUIRED)
find_package(yyjson REQUIRED)
find_package(harfbuzz REQUIRED)
find_package(freetype REQUIRED)
find_package(Threads REQUIRED)

if(NACAR_BUILD_TESTS)
  find_package(Catch2 3 REQUIRED)
  include(Catch)
endif()

add_subdirectory(src)
add_subdirectory(tools)
install(TARGETS nacar_runtime LIBRARY DESTINATION lib RUNTIME DESTINATION bin ARCHIVE DESTINATION lib)

enable_testing()
if(NACAR_BUILD_TESTS)
  add_subdirectory(tests)
endif()
if(NACAR_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
nacar_test_time_zone_defaults("${PROJECT_SOURCE_DIR}")
find_program(NACAR_RUN_CLANG_TIDY NAMES run-clang-tidy run-clang-tidy-23)
if(NACAR_RUN_CLANG_TIDY)
  set(NACAR_TIDY_SOURCE "${PROJECT_SOURCE_DIR}")
  foreach(NACAR_TIDY_CHAR IN ITEMS "\\" "." "^" "$" "*" "+" "?" "{" "}" "[" "]" "|" "(" ")")
    string(REPLACE "${NACAR_TIDY_CHAR}" "\\${NACAR_TIDY_CHAR}" NACAR_TIDY_SOURCE "${NACAR_TIDY_SOURCE}")
  endforeach()
  add_custom_target(tidy
    COMMAND ${NACAR_RUN_CLANG_TIDY} -p ${CMAKE_BINARY_DIR} -quiet "^${NACAR_TIDY_SOURCE}/(src|tools|tests|examples)/"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    VERBATIM)
endif()
