set(NACAR_TZDATA_SOURCE_DEFAULT system)
if(NACAR_PLATFORM STREQUAL "windows")
  set(NACAR_TZDATA_SOURCE_DEFAULT bundled)
endif()
set(NACAR_TZDATA_SOURCE "${NACAR_TZDATA_SOURCE_DEFAULT}" CACHE STRING "Time zone data source: system or bundled")
set_property(CACHE NACAR_TZDATA_SOURCE PROPERTY STRINGS system bundled)
if(NOT NACAR_TZDATA_SOURCE MATCHES "^(system|bundled)$")
  message(FATAL_ERROR "NACAR_TZDATA_SOURCE must be system or bundled")
endif()
if(NACAR_TZDATA_SOURCE STREQUAL "bundled")
  set(NACAR_TZDATA_BUNDLED true)
else()
  set(NACAR_TZDATA_BUNDLED false)
endif()
if(NACAR_TZDATA_BUNDLED OR NACAR_PLATFORM MATCHES "^(windows|macos|ios)$")
  set(NACAR_TZDATA_LINKS_BUNDLE true)
else()
  set(NACAR_TZDATA_LINKS_BUNDLE false)
endif()

set(NACAR_TZDATA_DIR ${PROJECT_SOURCE_DIR}/src/base/time/tzdata)
set(NACAR_TZDATA_GENERATED ${PROJECT_BINARY_DIR}/generated/base-time)
file(CONFIGURE OUTPUT ${NACAR_TZDATA_GENERATED}/tzdata-config.hxx CONTENT "#pragma once\n\nnamespace nacar::tz_detail\n{\ninline constexpr bool TZDATA_BUNDLED = ${NACAR_TZDATA_BUNDLED};\n}\n")

find_program(NACAR_ZIC NAMES zic)
find_program(NACAR_CLANG_FORMAT NAMES clang-format clang-format-23)

function(nacar_embed_tzdata OUT_VAR)
  set(NACAR_TZDATA_BIN ${NACAR_TZDATA_DIR}/bundle.bin)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NACAR_TZDATA_BIN})
  file(READ ${NACAR_TZDATA_BIN} NACAR_TZDATA_HEX HEX)
  string(LENGTH "${NACAR_TZDATA_HEX}" NACAR_TZDATA_HEX_LENGTH)
  math(EXPR NACAR_TZDATA_SIZE "${NACAR_TZDATA_HEX_LENGTH} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," NACAR_TZDATA_BYTES "${NACAR_TZDATA_HEX}")
  file(CONFIGURE OUTPUT ${NACAR_TZDATA_GENERATED}/tzdata-bundle.cc CONTENT "#include <array>\n#include <cstdint>\n#include <span>\n\nnamespace nacar::tz_detail\n{\nstd::span<const std::uint8_t> bundledTzdata()\n{\n  static constexpr std::array<std::uint8_t, ${NACAR_TZDATA_SIZE}> BYTES{{${NACAR_TZDATA_BYTES}}};\n  return BYTES;\n}\n}\n")
  set(${OUT_VAR} ${NACAR_TZDATA_GENERATED}/tzdata-bundle.cc PARENT_SCOPE)
endfunction()

function(nacar_tzdata_update_target TZPACK_TARGET)
  if(NOT NACAR_ZIC)
    message(STATUS "nacar-tzdata-update is not defined: zic was not found")
    return()
  endif()
  add_custom_target(nacar-tzdata-update
    COMMAND ${CMAKE_COMMAND}
      "-DNACAR_TZDATA_DIR=${NACAR_TZDATA_DIR}"
      "-DNACAR_TZDATA_WORK=${PROJECT_BINARY_DIR}/tzdata-work"
      "-DNACAR_ZIC=${NACAR_ZIC}"
      "-DNACAR_TZPACK=$<TARGET_FILE:${TZPACK_TARGET}>"
      "-DNACAR_CLANG_FORMAT=${NACAR_CLANG_FORMAT}"
      -P ${PROJECT_SOURCE_DIR}/cmake/nacar-tzdata-update.cmake
    DEPENDS ${TZPACK_TARGET}
    VERBATIM)
endfunction()
