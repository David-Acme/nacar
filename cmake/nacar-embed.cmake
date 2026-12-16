set(NACAR_EMBED_DIR ${PROJECT_BINARY_DIR}/generated/embed)
file(CONFIGURE OUTPUT ${NACAR_EMBED_DIR}/embedded-file.hxx CONTENT "#pragma once\n\n#include <cstdint>\n#include <span>\n#include <string_view>\n\nnamespace nacar::test\n{\nstruct EmbeddedFile\n{\n  std::string_view name;\n  std::span<const std::uint8_t> bytes;\n};\n}\n")

function(nacar_embed_files)
  cmake_parse_arguments(ARG "" "TARGET;NAME" "FILES" ${ARGN})
  if(NOT ARG_TARGET OR NOT ARG_NAME OR NOT ARG_FILES)
    message(FATAL_ERROR "nacar_embed_files requires TARGET, NAME and FILES")
  endif()
  if(NOT ARG_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
    message(FATAL_ERROR "nacar_embed_files NAME must be a C++ identifier")
  endif()
  set(OUTPUTS ${NACAR_EMBED_DIR}/${ARG_NAME}.cc ${NACAR_EMBED_DIR}/${ARG_NAME}.hxx)
  set(LIST_FILE ${NACAR_EMBED_DIR}/${ARG_NAME}.files)
  file(CONFIGURE OUTPUT ${LIST_FILE} CONTENT "${ARG_FILES}" @ONLY)
  add_custom_command(
    OUTPUT ${OUTPUTS}
    COMMAND ${CMAKE_COMMAND}
      "-DNACAR_EMBED_NAME=${ARG_NAME}"
      "-DNACAR_EMBED_DIR=${NACAR_EMBED_DIR}"
      "-DNACAR_EMBED_LIST=${LIST_FILE}"
      -P ${PROJECT_SOURCE_DIR}/cmake/nacar-embed-generate.cmake
    DEPENDS ${ARG_FILES} ${LIST_FILE} ${PROJECT_SOURCE_DIR}/cmake/nacar-embed-generate.cmake
    VERBATIM)
  add_custom_target(nacar-embed-${ARG_NAME} DEPENDS ${OUTPUTS})
  set_property(GLOBAL APPEND PROPERTY NACAR_EMBED_TARGETS nacar-embed-${ARG_NAME})
  set_source_files_properties(${OUTPUTS} PROPERTIES GENERATED TRUE)
  target_sources(${ARG_TARGET} PRIVATE ${OUTPUTS})
  add_dependencies(${ARG_TARGET} nacar-embed-${ARG_NAME})
  target_include_directories(${ARG_TARGET} PRIVATE ${NACAR_EMBED_DIR})
endfunction()
