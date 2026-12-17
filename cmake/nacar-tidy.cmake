function(nacar_tidy_version OUT_VAR TIDY)
  execute_process(COMMAND "${TIDY}" --version
    RESULT_VARIABLE NACAR_TIDY_RESULT
    OUTPUT_VARIABLE NACAR_TIDY_TEXT
    ERROR_VARIABLE NACAR_TIDY_ERROR)
  if(NOT NACAR_TIDY_RESULT EQUAL 0)
    message(FATAL_ERROR "nacar: '${TIDY} --version' failed with ${NACAR_TIDY_RESULT}:\n${NACAR_TIDY_ERROR}")
  endif()
  string(REGEX MATCH "LLVM version ([0-9]+\\.[0-9]+\\.[0-9]+)" NACAR_TIDY_MATCH "${NACAR_TIDY_TEXT}")
  if(NOT NACAR_TIDY_MATCH)
    message(FATAL_ERROR "nacar: no LLVM version in the output of '${TIDY} --version':\n${NACAR_TIDY_TEXT}")
  endif()
  set(${OUT_VAR} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()
