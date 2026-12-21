foreach(VAR GATE KIND FIXTURE)
  if(NOT DEFINED ${VAR})
    message(FATAL_ERROR "${VAR} is not set")
  endif()
endforeach()

execute_process(
  COMMAND "${GATE}" benchmark-targets "${KIND}" "${FIXTURE}"
  RESULT_VARIABLE GATE_RESULT
  OUTPUT_VARIABLE GATE_OUTPUT
  ERROR_VARIABLE GATE_ERROR)
if(NOT "${GATE_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "exit ${GATE_RESULT}, expected 0:\n${GATE_OUTPUT}${GATE_ERROR}")
endif()
file(READ "${FIXTURE}/expected.txt" EXPECTED_OUTPUT)
if(NOT "${GATE_OUTPUT}" STREQUAL "${EXPECTED_OUTPUT}")
  message(FATAL_ERROR "output is:\n${GATE_OUTPUT}expected:\n${EXPECTED_OUTPUT}")
endif()
