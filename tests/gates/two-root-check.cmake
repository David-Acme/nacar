foreach(VAR GATE GATE_NAME FIXTURE WORK EXPECTED_EXIT)
  if(NOT DEFINED ${VAR})
    message(FATAL_ERROR "${VAR} is not set")
  endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
foreach(SIDE IN ITEMS head base)
  file(COPY "${FIXTURE}/${SIDE}/" DESTINATION "${WORK}/${SIDE}")
  file(MAKE_DIRECTORY "${WORK}/${SIDE}/build/release")
  if(EXISTS "${WORK}/${SIDE}/nacar-benchmarks.txt")
    file(RENAME "${WORK}/${SIDE}/nacar-benchmarks.txt" "${WORK}/${SIDE}/build/release/nacar-benchmarks.txt")
  endif()
endforeach()

if(DEFINED VALGRIND_DIR)
  set(ENV{PATH} "${VALGRIND_DIR}:$ENV{PATH}")
endif()
if(DEFINED PATH_ONLY)
  set(ENV{PATH} "${PATH_ONLY}")
endif()

execute_process(
  COMMAND "${GATE}" "${GATE_NAME}" "${WORK}/head" "${WORK}/base"
  RESULT_VARIABLE GATE_RESULT
  OUTPUT_VARIABLE GATE_OUTPUT
  ERROR_VARIABLE GATE_ERROR)
set(GATE_TEXT "${GATE_OUTPUT}${GATE_ERROR}")
message(STATUS "${GATE_TEXT}")
if(NOT "${GATE_RESULT}" STREQUAL "${EXPECTED_EXIT}")
  message(FATAL_ERROR "exit ${GATE_RESULT}, expected ${EXPECTED_EXIT}:\n${GATE_TEXT}")
endif()
if(DEFINED EXPECTED_TEXT)
  string(FIND "${GATE_TEXT}" "${EXPECTED_TEXT}" GATE_POSITION)
  if(GATE_POSITION EQUAL -1)
    message(FATAL_ERROR "output lacks '${EXPECTED_TEXT}':\n${GATE_TEXT}")
  endif()
endif()
