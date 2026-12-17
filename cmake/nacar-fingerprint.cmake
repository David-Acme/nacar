cmake_minimum_required(VERSION 3.28)

set(NACAR_FINGERPRINT_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/nacar-fingerprint.cmake")
if(NOT DEFINED NACAR_FINGERPRINT_ROOT)
  set(NACAR_FINGERPRINT_ROOT "${PROJECT_SOURCE_DIR}")
endif()

function(nacar_source_inputs ROOT OUT_VAR)
  set(PATTERNS "${ROOT}/src/*" "${ROOT}/include/*" "${ROOT}/tools/cli/*" "${ROOT}/conan/*")
  if(CMAKE_SCRIPT_MODE_FILE)
    file(GLOB_RECURSE FILES ${PATTERNS})
  else()
    file(GLOB_RECURSE FILES CONFIGURE_DEPENDS ${PATTERNS})
  endif()
  list(APPEND FILES "${ROOT}/conanfile.py")
  set(${OUT_VAR} ${FILES} PARENT_SCOPE)
endfunction()

function(nacar_file_has_nul FILE_PATH OUT_VAR)
  file(READ "${FILE_PATH}" HEX HEX)
  string(LENGTH "${HEX}" LENGTH)
  set(${OUT_VAR} FALSE PARENT_SCOPE)
  set(OFFSET 0)
  while(OFFSET LESS LENGTH)
    string(SUBSTRING "${HEX}" ${OFFSET} 8192 CHUNK)
    if(CHUNK MATCHES "^(..)*00")
      set(${OUT_VAR} TRUE PARENT_SCOPE)
      return()
    endif()
    math(EXPR OFFSET "${OFFSET} + 8192")
  endwhile()
endfunction()

function(nacar_fingerprint_digest FILE_PATH OUT_VAR)
  nacar_file_has_nul("${FILE_PATH}" BINARY)
  if(BINARY)
    file(SHA256 "${FILE_PATH}" DIGEST)
  else()
    file(READ "${FILE_PATH}" CONTENT)
    string(REPLACE "\r\n" "\n" CONTENT "${CONTENT}")
    string(SHA256 DIGEST "${CONTENT}")
  endif()
  set(${OUT_VAR} "${DIGEST}" PARENT_SCOPE)
endfunction()

function(nacar_fingerprint_files ROOT FILES OUT_VAR)
  set(RELATIVE_FILES)
  foreach(FILE IN LISTS FILES)
    file(RELATIVE_PATH RELATIVE "${ROOT}" "${FILE}")
    list(APPEND RELATIVE_FILES "${RELATIVE}")
  endforeach()
  list(SORT RELATIVE_FILES)
  set(MANIFEST "")
  foreach(RELATIVE IN LISTS RELATIVE_FILES)
    nacar_fingerprint_digest("${ROOT}/${RELATIVE}" DIGEST)
    string(APPEND MANIFEST "${DIGEST}  ${RELATIVE}\n")
  endforeach()
  string(SHA256 FINGERPRINT "${MANIFEST}")
  set(${OUT_VAR} "${FINGERPRINT}" PARENT_SCOPE)
endfunction()

function(nacar_source_fingerprint ROOT OUT_VAR)
  nacar_source_inputs("${ROOT}" FILES)
  nacar_fingerprint_files("${ROOT}" "${FILES}" FINGERPRINT)
  set(${OUT_VAR} "${FINGERPRINT}" PARENT_SCOPE)
endfunction()

function(nacar_embed_source_fingerprint TARGET)
  nacar_source_inputs("${NACAR_FINGERPRINT_ROOT}" INPUTS)
  set(FINGERPRINT_DIR "${PROJECT_BINARY_DIR}/generated/fingerprint")
  file(MAKE_DIRECTORY "${FINGERPRINT_DIR}")
  set(FINGERPRINT_FILE "${FINGERPRINT_DIR}/source-fingerprint.txt")
  add_custom_command(
    OUTPUT ${FINGERPRINT_FILE}
    COMMAND ${CMAKE_COMMAND}
      -DNACAR_FINGERPRINT_RUN=ON
      "-DNACAR_SOURCE_DIR=${NACAR_FINGERPRINT_ROOT}"
      "-DNACAR_FINGERPRINT_OUT=${FINGERPRINT_FILE}"
      -P ${NACAR_FINGERPRINT_SCRIPT}
    DEPENDS ${INPUTS} ${NACAR_FINGERPRINT_SCRIPT}
    VERBATIM)
  nacar_embed_files(TARGET ${TARGET} NAME sourceFingerprint NAMESPACE nacar::cli FILES ${FINGERPRINT_FILE})
endfunction()

if(NACAR_FINGERPRINT_RUN)
  if(NOT DEFINED NACAR_SOURCE_DIR OR NOT DEFINED NACAR_FINGERPRINT_OUT)
    message(FATAL_ERROR "nacar-fingerprint.cmake needs NACAR_SOURCE_DIR and NACAR_FINGERPRINT_OUT")
  endif()
  nacar_source_fingerprint("${NACAR_SOURCE_DIR}" FINGERPRINT)
  if(DEFINED NACAR_FINGERPRINT_HOST)
    execute_process(COMMAND "${NACAR_FINGERPRINT_HOST}" --fingerprint
      RESULT_VARIABLE HOST_RESULT
      OUTPUT_VARIABLE HOST_FINGERPRINT
      ERROR_QUIET
      OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT HOST_RESULT EQUAL 0)
      message(FATAL_ERROR "the host nacar CLI ${NACAR_FINGERPRINT_HOST} prints no source fingerprint (--fingerprint exited ${HOST_RESULT}); this source tree's fingerprint is ${FINGERPRINT}. Rebuild the nacar target from this source tree and point NACAR_HOST_TOOLS_DIR at its tools/cli directory")
    endif()
    if(NOT HOST_FINGERPRINT STREQUAL FINGERPRINT)
      message(FATAL_ERROR "the host nacar CLI ${NACAR_FINGERPRINT_HOST} was built from another source tree: its fingerprint is ${HOST_FINGERPRINT}, this source tree's is ${FINGERPRINT}. Fix: rebuild the nacar target from this source tree (cmake --build <native build> --target nacar) and point NACAR_HOST_TOOLS_DIR at its tools/cli directory")
    endif()
  endif()
  file(WRITE "${NACAR_FINGERPRINT_OUT}" "${FINGERPRINT}\n")
endif()
