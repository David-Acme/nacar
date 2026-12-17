cmake_minimum_required(VERSION 3.28)

include("${NACAR_CMAKE_DIR}/nacar-fingerprint.cmake")
nacar_source_fingerprint("${NACAR_SOURCE_TREE}" FINGERPRINT)

execute_process(COMMAND ${NACAR_EMULATOR} "${NACAR_CLI}" --fingerprint
  RESULT_VARIABLE RESULT
  OUTPUT_VARIABLE OUTPUT
  ERROR_VARIABLE ERROR
  OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT RESULT EQUAL 0)
  message(FATAL_ERROR "nacar --fingerprint exited ${RESULT}: ${ERROR}")
endif()
if(NOT OUTPUT STREQUAL FINGERPRINT)
  message(FATAL_ERROR "nacar --fingerprint printed ${OUTPUT}, but this source tree fingerprints to ${FINGERPRINT}: rebuild the nacar target")
endif()
