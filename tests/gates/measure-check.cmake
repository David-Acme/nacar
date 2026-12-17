foreach(VAR GATE GATE_NAME FIXTURE WORK EXPECTED_EXIT)
  if(NOT DEFINED ${VAR})
    message(FATAL_ERROR "${VAR} is not set")
  endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
file(COPY "${FIXTURE}/" DESTINATION "${WORK}")
file(MAKE_DIRECTORY "${WORK}/build/release")
if(EXISTS "${WORK}/nacar-benchmarks.txt")
  file(RENAME "${WORK}/nacar-benchmarks.txt" "${WORK}/build/release/nacar-benchmarks.txt")
endif()

if(DEFINED PLANT)
  get_filename_component(PLANT_DIRECTORY "${WORK}/${PLANT_PATH}" DIRECTORY)
  file(MAKE_DIRECTORY "${PLANT_DIRECTORY}")
  file(COPY_FILE "${PLANT}" "${WORK}/${PLANT_PATH}")
endif()

if(PLANT_SIZE_MINUS_ONE)
  file(SIZE "${PLANT}" PLANT_SIZE)
  math(EXPR PLANT_LIMIT "${PLANT_SIZE} - 1")
  file(READ "${WORK}/budgets/budgets.toml" BUDGETS_TEXT)
  string(REPLACE "@PLANTED_SIZE_MINUS_ONE@" "${PLANT_LIMIT}" BUDGETS_TEXT "${BUDGETS_TEXT}")
  file(WRITE "${WORK}/budgets/budgets.toml" "${BUDGETS_TEXT}")
endif()

execute_process(
  COMMAND "${GATE}" "${GATE_NAME}" "${WORK}"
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
