if(NOT DEFINED PROBE)
  message(FATAL_ERROR "PROBE is not set")
endif()
execute_process(
  COMMAND "${PROBE}"
  RESULT_VARIABLE NACAR_PROBE_RESULT
  OUTPUT_QUIET
  ERROR_VARIABLE NACAR_PROBE_STDERR)
if("${NACAR_PROBE_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "out-of-range operator[] exited 0: the bounds assertion did not fire")
endif()
if(NOT NACAR_PROBE_STDERR MATCHES "__n < this->size\\(\\)' failed|vector\\[\\] index out of bounds|vector subscript out of range")
  message(FATAL_ERROR "stderr lacks the libstdc++ bounds assertion:\n${NACAR_PROBE_STDERR}")
endif()
message(STATUS "hardening probe: exit=${NACAR_PROBE_RESULT}")
message(STATUS "hardening probe stderr: ${NACAR_PROBE_STDERR}")
