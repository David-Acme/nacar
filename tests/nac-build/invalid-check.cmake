file(REMOVE_RECURSE "${WORK}")

execute_process(COMMAND "${CMAKE_COMMAND}" -G "${GENERATOR}" -S "${SOURCE}" -B "${WORK}/build"
  "-DNACAR_CLI=${NACAR_CLI}" "-DNACAR_CMAKE_DIR=${NACAR_CMAKE_DIR}" "-DNACAR_SOURCES=${NACAR_SOURCE}"
  RESULT_VARIABLE CONFIGURE_RESULT
  OUTPUT_VARIABLE CONFIGURE_OUTPUT
  ERROR_VARIABLE CONFIGURE_ERROR)
if(NOT CONFIGURE_RESULT EQUAL 0)
  message(FATAL_ERROR "configure of the invalid-source probe failed:\n${CONFIGURE_OUTPUT}${CONFIGURE_ERROR}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" --build "${WORK}/build" --target nacar-invalid
  RESULT_VARIABLE BUILD_RESULT
  OUTPUT_VARIABLE BUILD_OUTPUT
  ERROR_VARIABLE BUILD_ERROR)
set(BUILD_TEXT "${BUILD_OUTPUT}${BUILD_ERROR}")
if(BUILD_RESULT EQUAL 0)
  message(FATAL_ERROR "the build of an invalid .nac succeeded:\n${BUILD_TEXT}")
endif()
string(FIND "${BUILD_TEXT}" "[check.missing-unit]" FOUND)
if(FOUND EQUAL -1)
  message(FATAL_ERROR "the build failed without the nacar diagnostic:\n${BUILD_TEXT}")
endif()
string(FIND "${BUILD_TEXT}" "invalid-missing-unit.nac" FOUND)
if(FOUND EQUAL -1)
  message(FATAL_ERROR "the diagnostic does not name the source file:\n${BUILD_TEXT}")
endif()
