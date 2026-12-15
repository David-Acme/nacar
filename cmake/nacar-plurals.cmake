set(NACAR_PLURALS_DIR ${PROJECT_SOURCE_DIR}/src/base/locale/plurals)
include(${NACAR_PLURALS_DIR}/pin.cmake)

file(SHA256 ${NACAR_PLURALS_DIR}/plurals.xml NACAR_PLURALS_XML_SHA256)
file(SHA256 ${NACAR_PLURALS_DIR}/ordinals.xml NACAR_ORDINALS_XML_SHA256)
if(NOT NACAR_PLURALS_XML_SHA256 STREQUAL NACAR_CLDR_PLURALS_SHA256 OR NOT NACAR_ORDINALS_XML_SHA256 STREQUAL NACAR_CLDR_ORDINALS_SHA256)
  message(FATAL_ERROR "the CLDR plural XML in ${NACAR_PLURALS_DIR} does not match pin.cmake")
endif()

set(NACAR_PLURALS_GENERATED ${PROJECT_BINARY_DIR}/generated/base-locale)

function(nacar_embed_plurals OUT_VAR)
  set(NACAR_PLURALS_BIN ${NACAR_PLURALS_DIR}/plurals.bin)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NACAR_PLURALS_BIN})
  file(READ ${NACAR_PLURALS_BIN} NACAR_PLURALS_HEX HEX)
  string(LENGTH "${NACAR_PLURALS_HEX}" NACAR_PLURALS_HEX_LENGTH)
  math(EXPR NACAR_PLURALS_SIZE "${NACAR_PLURALS_HEX_LENGTH} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," NACAR_PLURALS_BYTES "${NACAR_PLURALS_HEX}")
  file(CONFIGURE OUTPUT ${NACAR_PLURALS_GENERATED}/plural-bundle.cc CONTENT "#include <array>\n#include <cstdint>\n#include <span>\n\nnamespace nacar::locale_detail\n{\nstd::span<const std::uint8_t> bundledPlurals()\n{\n  static constexpr std::array<std::uint8_t, ${NACAR_PLURALS_SIZE}> BYTES{{${NACAR_PLURALS_BYTES}}};\n  return BYTES;\n}\n}\n")
  set(${OUT_VAR} ${NACAR_PLURALS_GENERATED}/plural-bundle.cc PARENT_SCOPE)
endfunction()

function(nacar_plurals_update_target GENERATOR_TARGET)
  add_custom_target(nacar-plurals-update
    COMMAND ${CMAKE_COMMAND}
      "-DNACAR_PLURALS_DIR=${NACAR_PLURALS_DIR}"
      "-DNACAR_PLURALS_WORK=${PROJECT_BINARY_DIR}/plurals-work"
      "-DNACAR_PLURALS_GEN=$<TARGET_FILE:${GENERATOR_TARGET}>"
      -P ${PROJECT_SOURCE_DIR}/cmake/nacar-plurals-update.cmake
    DEPENDS ${GENERATOR_TARGET}
    VERBATIM)
endfunction()
