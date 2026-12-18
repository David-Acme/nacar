cmake_minimum_required(VERSION 3.28)

include("${NACAR_CMAKE_DIR}/nacar-fingerprint.cmake")
nacar_source_fingerprint("${NACAR_SOURCE_TREE}" FINGERPRINT)

if(NACAR_MODE STREQUAL "match")
  set(REPORTED "${FINGERPRINT}")
elseif(NACAR_MODE STREQUAL "mismatch")
  set(REPORTED "0000000000000000000000000000000000000000000000000000000000000000")
else()
  message(FATAL_ERROR "NACAR_MODE must be match or mismatch")
endif()

file(REMOVE_RECURSE "${NACAR_WORK}")
file(MAKE_DIRECTORY "${NACAR_WORK}/host")
file(WRITE "${NACAR_WORK}/host/nacar" "#!/bin/sh\ncase \"$1\" in\n  --version) echo \"nacar ${NACAR_PROBE_VERSION}\" ;;\n  --fingerprint) echo ${REPORTED} ;;\n  *) exit 2 ;;\nesac\n")
file(CHMOD "${NACAR_WORK}/host/nacar"
  PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

execute_process(COMMAND "${CMAKE_COMMAND}" -G "${NACAR_GENERATOR}"
    -S "${NACAR_PROBE_DIR}" -B "${NACAR_WORK}/probe"
    "-DCMAKE_TOOLCHAIN_FILE=${NACAR_TOOLCHAIN}"
    "-DNACAR_CMAKE_DIR=${NACAR_CMAKE_DIR}"
    "-DNACAR_SOURCE_TREE=${NACAR_SOURCE_TREE}"
    "-DNACAR_HOST_TOOLS_DIR=${NACAR_WORK}/host"
    "-DNACAR_PROBE_VERSION=${NACAR_PROBE_VERSION}"
  RESULT_VARIABLE CONFIGURE_RESULT
  OUTPUT_VARIABLE CONFIGURE_OUTPUT
  ERROR_VARIABLE CONFIGURE_ERROR)
if(NOT CONFIGURE_RESULT EQUAL 0)
  message(FATAL_ERROR "the stamp probe failed to configure: ${CONFIGURE_OUTPUT}${CONFIGURE_ERROR}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" --build "${NACAR_WORK}/probe"
    --target nacar-host-fingerprint-stampProbe
  RESULT_VARIABLE BUILD_RESULT
  OUTPUT_VARIABLE BUILD_OUTPUT
  ERROR_VARIABLE BUILD_ERROR)
set(LOG "${BUILD_OUTPUT}${BUILD_ERROR}")

if(NACAR_MODE STREQUAL "match")
  if(NOT BUILD_RESULT EQUAL 0)
    message(FATAL_ERROR "a host CLI with this source tree's fingerprint must pass the stamp: ${LOG}")
  endif()
  file(READ "${NACAR_WORK}/probe/generated/nac/stampProbe/host-fingerprint.txt" STAMPED)
  if(NOT STAMPED STREQUAL "${FINGERPRINT}\n")
    message(FATAL_ERROR "the stamp does not hold this source tree's fingerprint: ${STAMPED}")
  endif()
else()
  if(BUILD_RESULT EQUAL 0)
    message(FATAL_ERROR "a host CLI with another fingerprint must fail the build of the stamp")
  endif()
  foreach(EXPECTED IN ITEMS "${FINGERPRINT}" "${REPORTED}" "NACAR_HOST_TOOLS_DIR")
    string(FIND "${LOG}" "${EXPECTED}" POSITION)
    if(POSITION EQUAL -1)
      message(FATAL_ERROR "the stamp failure does not name ${EXPECTED}: ${LOG}")
    endif()
  endforeach()
endif()
