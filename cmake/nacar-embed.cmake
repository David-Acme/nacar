set(NACAR_EMBED_DIR ${PROJECT_BINARY_DIR}/generated/embed)
set(NACAR_EMBED_GENERATE ${CMAKE_CURRENT_LIST_DIR}/nacar-embed-generate.cmake)
file(CONFIGURE OUTPUT ${NACAR_EMBED_DIR}/embedded-file.hxx CONTENT "#pragma once\n\n#include <cstdint>\n#include <span>\n#include <string_view>\n\nnamespace nacar::embed\n{\nstruct EmbeddedFile\n{\n  std::string_view name;\n  std::span<const std::uint8_t> bytes;\n};\n}\n\nnamespace nacar::test\n{\nusing EmbeddedFile = nacar::embed::EmbeddedFile;\n}\n")

function(nacar_embed_files)
  cmake_parse_arguments(ARG "" "TARGET;NAME;NAMESPACE" "FILES" ${ARGN})
  if(NOT ARG_TARGET OR NOT ARG_NAME OR NOT ARG_FILES)
    message(FATAL_ERROR "nacar_embed_files requires TARGET, NAME and FILES")
  endif()
  if(NOT ARG_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
    message(FATAL_ERROR "nacar_embed_files NAME must be a C++ identifier")
  endif()
  list(FIND ARGN NAMESPACE NAMESPACE_INDEX)
  if(NAMESPACE_INDEX EQUAL -1)
    set(ARG_NAMESPACE nacar::test)
  endif()
  if(NOT "${ARG_NAMESPACE}" MATCHES "^[A-Za-z_][A-Za-z0-9_]*(::[A-Za-z_][A-Za-z0-9_]*)*$")
    message(FATAL_ERROR "nacar_embed_files NAMESPACE must be a C++ qualified name, such as nacar::gpu::shaders, not '${ARG_NAMESPACE}'")
  endif()
  set(OUTPUTS ${NACAR_EMBED_DIR}/${ARG_NAME}.cc ${NACAR_EMBED_DIR}/${ARG_NAME}.hxx)
  set(LIST_FILE ${NACAR_EMBED_DIR}/${ARG_NAME}.files)
  file(CONFIGURE OUTPUT ${LIST_FILE} CONTENT "${ARG_FILES}" @ONLY)
  add_custom_command(
    OUTPUT ${OUTPUTS}
    COMMAND ${CMAKE_COMMAND}
      "-DNACAR_EMBED_NAME=${ARG_NAME}"
      "-DNACAR_EMBED_NAMESPACE=${ARG_NAMESPACE}"
      "-DNACAR_EMBED_DIR=${NACAR_EMBED_DIR}"
      "-DNACAR_EMBED_LIST=${LIST_FILE}"
      -P ${NACAR_EMBED_GENERATE}
    DEPENDS ${ARG_FILES} ${LIST_FILE} ${NACAR_EMBED_GENERATE}
    VERBATIM)
  add_custom_target(nacar-embed-${ARG_NAME} DEPENDS ${OUTPUTS})
  set_property(GLOBAL APPEND PROPERTY NACAR_EMBED_TARGETS nacar-embed-${ARG_NAME})
  set_source_files_properties(${OUTPUTS} PROPERTIES GENERATED TRUE)
  target_sources(${ARG_TARGET} PRIVATE ${OUTPUTS})
  add_dependencies(${ARG_TARGET} nacar-embed-${ARG_NAME})
  target_include_directories(${ARG_TARGET} PRIVATE ${NACAR_EMBED_DIR})
endfunction()
