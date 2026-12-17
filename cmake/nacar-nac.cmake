set(NACAR_HOST_TOOLS_DIR "" CACHE PATH "Directory of a native nacar CLI; cross builds that compile .nac sources run it on the build host")
set(NACAR_NAC_DIR ${PROJECT_BINARY_DIR}/generated/nac)

function(nacar_nac_compiler OUT_VAR)
  if(NOT CMAKE_CROSSCOMPILING)
    set(${OUT_VAR} nacar PARENT_SCOPE)
    return()
  endif()
  if("${NACAR_HOST_TOOLS_DIR}" STREQUAL "")
    message(FATAL_ERROR "this cross build compiles .nac sources with the nacar CLI of the build host: configure with -DNACAR_HOST_TOOLS_DIR=<directory of a native nacar build, such as <native build>/tools/cli>")
  endif()
  set(NACAR_HOST_CLI "${NACAR_HOST_TOOLS_DIR}/nacar${CMAKE_HOST_EXECUTABLE_SUFFIX}")
  if(NOT EXISTS "${NACAR_HOST_CLI}")
    message(FATAL_ERROR "NACAR_HOST_TOOLS_DIR has no nacar CLI: ${NACAR_HOST_CLI} does not exist. Build the nacar target of a native tree (cmake --build <native build> --target nacar) and point NACAR_HOST_TOOLS_DIR at its tools/cli directory")
  endif()
  execute_process(COMMAND "${NACAR_HOST_CLI}" --version
    RESULT_VARIABLE NACAR_HOST_RESULT
    OUTPUT_VARIABLE NACAR_HOST_VERSION
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT NACAR_HOST_RESULT EQUAL 0 OR NOT NACAR_HOST_VERSION STREQUAL "nacar ${PROJECT_VERSION}")
    message(FATAL_ERROR "${NACAR_HOST_CLI} does not run on this build host as nacar ${PROJECT_VERSION} (exit '${NACAR_HOST_RESULT}', output '${NACAR_HOST_VERSION}'): NACAR_HOST_TOOLS_DIR must hold the nacar CLI of this source tree, built for the build host")
  endif()
  if(NOT TARGET nacar-host-cli)
    add_executable(nacar-host-cli IMPORTED GLOBAL)
    set_target_properties(nacar-host-cli PROPERTIES IMPORTED_LOCATION "${NACAR_HOST_CLI}")
  endif()
  set(${OUT_VAR} nacar-host-cli PARENT_SCOPE)
endfunction()

function(nacar_compile_nac)
  cmake_parse_arguments(ARG "" "TARGET;NAME;NAMESPACE" "SOURCES" ${ARGN})
  if(NOT ARG_TARGET OR NOT ARG_NAME OR NOT ARG_NAMESPACE OR NOT ARG_SOURCES)
    message(FATAL_ERROR "nacar_compile_nac requires TARGET, NAME, NAMESPACE and SOURCES")
  endif()
  if(NOT ARG_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
    message(FATAL_ERROR "nacar_compile_nac NAME must be a C++ identifier")
  endif()
  nacar_nac_compiler(NACAR_NAC_TOOL)
  set(NACAR_NAC_OUT ${NACAR_NAC_DIR}/${ARG_NAME})
  set(NACAR_NAC_DEPENDS ${NACAR_NAC_TOOL})
  if(CMAKE_CROSSCOMPILING)
    set(NACAR_NAC_STAMP ${NACAR_NAC_OUT}/host-fingerprint.txt)
    nacar_source_inputs("${NACAR_FINGERPRINT_ROOT}" NACAR_NAC_INPUTS)
    add_custom_command(
      OUTPUT ${NACAR_NAC_STAMP}
      COMMAND ${CMAKE_COMMAND}
        -DNACAR_FINGERPRINT_RUN=ON
        "-DNACAR_SOURCE_DIR=${NACAR_FINGERPRINT_ROOT}"
        "-DNACAR_FINGERPRINT_OUT=${NACAR_NAC_STAMP}"
        "-DNACAR_FINGERPRINT_HOST=$<TARGET_FILE:${NACAR_NAC_TOOL}>"
        -P ${NACAR_FINGERPRINT_SCRIPT}
      DEPENDS ${NACAR_NAC_INPUTS} ${NACAR_FINGERPRINT_SCRIPT} ${NACAR_NAC_TOOL}
      COMMENT "Checking the host nacar CLI against this source tree"
      VERBATIM)
    add_custom_target(nacar-host-fingerprint-${ARG_NAME} DEPENDS ${NACAR_NAC_STAMP})
    list(APPEND NACAR_NAC_DEPENDS ${NACAR_NAC_STAMP})
  endif()
  set(NACAR_NAC_BLOBS)
  set(NACAR_NAC_STEMS)
  foreach(NACAR_NAC_SOURCE IN LISTS ARG_SOURCES)
    get_filename_component(NACAR_NAC_SOURCE_PATH "${NACAR_NAC_SOURCE}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    get_filename_component(NACAR_NAC_FILE "${NACAR_NAC_SOURCE_PATH}" NAME)
    if(NOT NACAR_NAC_FILE MATCHES "^([A-Za-z0-9_][A-Za-z0-9_.-]*)\\.nac$")
      message(FATAL_ERROR "nacar_compile_nac SOURCES must be .nac files named with letters, digits, '_', '-' or '.': ${NACAR_NAC_SOURCE_PATH}")
    endif()
    set(NACAR_NAC_STEM "${CMAKE_MATCH_1}")
    if(NACAR_NAC_STEM IN_LIST NACAR_NAC_STEMS)
      message(FATAL_ERROR "nacar_compile_nac ${ARG_NAME} has two sources named ${NACAR_NAC_STEM}.nac: their blobs would collide")
    endif()
    list(APPEND NACAR_NAC_STEMS ${NACAR_NAC_STEM})
    set(NACAR_NAC_BLOB ${NACAR_NAC_OUT}/${NACAR_NAC_STEM}.nacb)
    add_custom_command(
      OUTPUT ${NACAR_NAC_BLOB}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_NAC_OUT}
      COMMAND ${NACAR_NAC_TOOL} compile ${NACAR_NAC_SOURCE_PATH} --out ${NACAR_NAC_BLOB}
      DEPENDS ${NACAR_NAC_SOURCE_PATH} ${NACAR_NAC_DEPENDS}
      COMMENT "Compiling ${NACAR_NAC_FILE} to ${NACAR_NAC_STEM}.nacb"
      VERBATIM)
    list(APPEND NACAR_NAC_BLOBS ${NACAR_NAC_BLOB})
  endforeach()
  nacar_embed_files(TARGET ${ARG_TARGET} NAME ${ARG_NAME} NAMESPACE ${ARG_NAMESPACE} FILES ${NACAR_NAC_BLOBS})
endfunction()
