file(REMOVE_RECURSE ${WORK})
file(MAKE_DIRECTORY ${WORK}/system/bin ${WORK}/project)
file(WRITE ${WORK}/system/lib/cmake/NacarStray/NacarStrayConfig.cmake "set(NacarStray_FOUND TRUE)\n")
file(WRITE ${WORK}/conan/lib/cmake/NacarDeps/NacarDepsConfig.cmake [=[
find_file(NACAR_DEPS_SYSTEM_FILE NAMES nacar-system-marker.h)
if(NOT NACAR_DEPS_SYSTEM_FILE)
  message(FATAL_ERROR "nested system search blocked")
endif()
set(NacarDeps_FOUND TRUE)
]=])
file(WRITE ${WORK}/system-include/nacar-system-marker.h "")

if(CASE STREQUAL "stray-control")
  set(CALL "find_package(NacarStray REQUIRED)")
  set(EXPECT_SUCCESS TRUE)
elseif(CASE STREQUAL "stray-blocked")
  set(CALL "nacar_find_conan_package(NacarStray)")
  set(EXPECT_SUCCESS FALSE)
  set(EXPECT_TEXT "NacarStray")
elseif(CASE STREQUAL "nested-system-search")
  set(CALL "nacar_find_conan_package(NacarDeps)")
  set(EXPECT_SUCCESS TRUE)
else()
  message(FATAL_ERROR "unknown case '${CASE}'")
endif()

file(WRITE ${WORK}/project/CMakeLists.txt
  "cmake_minimum_required(VERSION 3.28)\nproject(probe NONE)\ninclude(\"${MODULE}\")\n${CALL}\n")

if(CMAKE_HOST_WIN32)
  set(ENV{PATH} "${WORK}/system/bin;$ENV{PATH}")
else()
  set(ENV{PATH} "${WORK}/system/bin:$ENV{PATH}")
endif()

execute_process(
  COMMAND ${CMAKE_COMMAND} -S ${WORK}/project -B ${WORK}/build
    -DCMAKE_PREFIX_PATH=${WORK}/conan
    -DCMAKE_SYSTEM_INCLUDE_PATH=${WORK}/system-include
  RESULT_VARIABLE RESULT
  OUTPUT_VARIABLE OUTPUT
  ERROR_VARIABLE OUTPUT)

if(EXPECT_SUCCESS AND NOT RESULT EQUAL 0)
  message(FATAL_ERROR "case ${CASE}: configure failed:\n${OUTPUT}")
endif()
if(NOT EXPECT_SUCCESS)
  if(RESULT EQUAL 0)
    message(FATAL_ERROR "case ${CASE}: configure succeeded but must fail:\n${OUTPUT}")
  endif()
  string(FIND "${OUTPUT}" "${EXPECT_TEXT}" FOUND_AT)
  if(FOUND_AT EQUAL -1)
    message(FATAL_ERROR "case ${CASE}: output does not name ${EXPECT_TEXT}:\n${OUTPUT}")
  endif()
endif()
