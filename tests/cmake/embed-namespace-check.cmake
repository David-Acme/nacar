file(REMOVE_RECURSE ${WORK})
file(MAKE_DIRECTORY ${WORK}/project)
file(WRITE ${WORK}/project/sample.txt "sample\n")
file(WRITE ${WORK}/project/probe.cc "int probeSource = 0;\n")

if(CASE STREQUAL "default")
  set(NAMESPACE_ARG "")
  set(EXPECT_NAMESPACE "namespace nacar::test")
  set(EXPECT_SUCCESS TRUE)
elseif(CASE STREQUAL "qualified")
  set(NAMESPACE_ARG "NAMESPACE nacar::gpu::shaders")
  set(EXPECT_NAMESPACE "namespace nacar::gpu::shaders")
  set(EXPECT_SUCCESS TRUE)
elseif(CASE STREQUAL "single")
  set(NAMESPACE_ARG "NAMESPACE fixture_ns")
  set(EXPECT_NAMESPACE "namespace fixture_ns")
  set(EXPECT_SUCCESS TRUE)
elseif(CASE STREQUAL "digit-start")
  set(NAMESPACE_ARG "NAMESPACE nacar::1bad")
  set(EXPECT_SUCCESS FALSE)
elseif(CASE STREQUAL "trailing-colons")
  set(NAMESPACE_ARG "NAMESPACE nacar::")
  set(EXPECT_SUCCESS FALSE)
elseif(CASE STREQUAL "leading-colons")
  set(NAMESPACE_ARG "NAMESPACE ::nacar")
  set(EXPECT_SUCCESS FALSE)
elseif(CASE STREQUAL "empty")
  set(NAMESPACE_ARG "NAMESPACE \"\"")
  set(EXPECT_SUCCESS FALSE)
elseif(CASE STREQUAL "space")
  set(NAMESPACE_ARG "NAMESPACE \"nacar gpu\"")
  set(EXPECT_SUCCESS FALSE)
else()
  message(FATAL_ERROR "unknown case '${CASE}'")
endif()

file(WRITE ${WORK}/project/CMakeLists.txt
  "cmake_minimum_required(VERSION 3.28)\nproject(probe CXX)\nset(CMAKE_CXX_STANDARD 20)\nset(CMAKE_CXX_STANDARD_REQUIRED ON)\ninclude(\"${MODULE}\")\nadd_library(probe-target STATIC probe.cc)\nnacar_embed_files(TARGET probe-target NAME probeFiles ${NAMESPACE_ARG} FILES ${WORK}/project/sample.txt)\n")

execute_process(
  COMMAND ${CMAKE_COMMAND} -G ${GENERATOR} -S ${WORK}/project -B ${WORK}/project/build
  RESULT_VARIABLE CONFIGURE_RESULT
  OUTPUT_VARIABLE CONFIGURE_OUTPUT
  ERROR_VARIABLE CONFIGURE_ERROR)
set(CONFIGURE_TEXT "${CONFIGURE_OUTPUT}${CONFIGURE_ERROR}")

if(NOT EXPECT_SUCCESS)
  if(CONFIGURE_RESULT EQUAL 0)
    message(FATAL_ERROR "${CASE}: configure succeeded but must fail")
  endif()
  string(FIND "${CONFIGURE_TEXT}" "NAMESPACE must be a C++ qualified name" FOUND)
  if(FOUND EQUAL -1)
    message(FATAL_ERROR "${CASE}: configure failed without the namespace message:\n${CONFIGURE_TEXT}")
  endif()
  return()
endif()

if(NOT CONFIGURE_RESULT EQUAL 0)
  message(FATAL_ERROR "${CASE}: configure failed:\n${CONFIGURE_TEXT}")
endif()

execute_process(
  COMMAND ${CMAKE_COMMAND} --build ${WORK}/project/build --target probe-target
  RESULT_VARIABLE BUILD_RESULT
  OUTPUT_VARIABLE BUILD_OUTPUT
  ERROR_VARIABLE BUILD_ERROR)
if(NOT BUILD_RESULT EQUAL 0)
  message(FATAL_ERROR "${CASE}: generated table does not compile:\n${BUILD_OUTPUT}${BUILD_ERROR}")
endif()

file(READ ${WORK}/project/build/generated/embed/probeFiles.hxx HEADER_TEXT)
string(FIND "${HEADER_TEXT}" "${EXPECT_NAMESPACE}" FOUND)
if(FOUND EQUAL -1)
  message(FATAL_ERROR "${CASE}: header lacks '${EXPECT_NAMESPACE}'")
endif()
file(READ ${WORK}/project/build/generated/embed/probeFiles.cc SOURCE_TEXT)
string(FIND "${SOURCE_TEXT}" "${EXPECT_NAMESPACE}" FOUND)
if(FOUND EQUAL -1)
  message(FATAL_ERROR "${CASE}: source lacks '${EXPECT_NAMESPACE}'")
endif()
