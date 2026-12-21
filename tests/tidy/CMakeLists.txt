function(nacar_tidy_parameter_struct_case)
  cmake_parse_arguments(ARG "" "NAME;FIXTURE;COUNT;FUNCTION;SYSTEM_DIR" "" ${ARGN})
  set(NACAR_CASE_ARGS
    -DNACAR_CLANG_TIDY=${NACAR_CLANG_TIDY}
    "-DNACAR_TIDY_PLUGIN=$<TARGET_FILE:nacar-tidy-parameter-struct>"
    -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/parameter-struct/${ARG_FIXTURE}
    -DEXPECTED_COUNT=${ARG_COUNT}
    -DFUNCTION=${ARG_FUNCTION})
  if(ARG_SYSTEM_DIR)
    list(APPEND NACAR_CASE_ARGS "-DSYSTEM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/parameter-struct/${ARG_SYSTEM_DIR}")
  endif()
  add_test(NAME tidy-parameter-struct-${ARG_NAME} COMMAND ${CMAKE_COMMAND} ${NACAR_CASE_ARGS}
    -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-parameter-struct.cmake)
endfunction()

nacar_tidy_parameter_struct_case(NAME red-free-function FIXTURE red/free-function.cc COUNT 1 FUNCTION freeFunction)
nacar_tidy_parameter_struct_case(NAME red-member FIXTURE red/member.cc COUNT 1 FUNCTION method)
nacar_tidy_parameter_struct_case(NAME red-constructor FIXTURE red/constructor.cc COUNT 1 FUNCTION Constructor)
nacar_tidy_parameter_struct_case(NAME red-template FIXTURE red/template.cc COUNT 1 FUNCTION templated)
nacar_tidy_parameter_struct_case(NAME red-lambda FIXTURE red/lambda.cc COUNT 1 FUNCTION "operator()")
nacar_tidy_parameter_struct_case(NAME red-declaration-only FIXTURE red/declaration-only.cc COUNT 1 FUNCTION declaredOnly)
nacar_tidy_parameter_struct_case(NAME red-extern-c FIXTURE red/extern-c.cc COUNT 1 FUNCTION nacar_add)
nacar_tidy_parameter_struct_case(NAME green-external-virtual FIXTURE green/external-virtual/override.cc COUNT 0 FUNCTION getText SYSTEM_DIR green/external-virtual/external)
nacar_tidy_parameter_struct_case(NAME green-external-address FIXTURE green/external-address/address.cc COUNT 0 FUNCTION measure SYSTEM_DIR green/external-address/external)
nacar_tidy_parameter_struct_case(NAME green-external-lambda FIXTURE green/external-address/lambda.cc COUNT 0 FUNCTION "operator()" SYSTEM_DIR green/external-address/external)
nacar_tidy_parameter_struct_case(NAME green-external-callback FIXTURE green/external-callback/callback.cc COUNT 0 FUNCTION "operator()" SYSTEM_DIR green/external-callback/external)
nacar_tidy_parameter_struct_case(NAME green-replaceable-new FIXTURE green/replaceable-new/allocation.cc COUNT 0 FUNCTION "operator new")
nacar_tidy_parameter_struct_case(NAME green-redeclared-system FIXTURE green/redeclared-system/redeclaration.cc COUNT 0 FUNCTION memcpy)
nacar_tidy_parameter_struct_case(NAME negative-external-virtual FIXTURE negative/external-virtual.cc COUNT 2 FUNCTION getText)
nacar_tidy_parameter_struct_case(NAME negative-external-address FIXTURE negative/external-address.cc COUNT 1 FUNCTION measure)
nacar_tidy_parameter_struct_case(NAME negative-external-lambda FIXTURE negative/external-lambda.cc COUNT 1 FUNCTION "operator()")
nacar_tidy_parameter_struct_case(NAME negative-external-callback FIXTURE negative/external-callback.cc COUNT 1 FUNCTION "operator()")
nacar_tidy_parameter_struct_case(NAME negative-operator-new FIXTURE negative/operator-new.cc COUNT 1 FUNCTION "operator new")
nacar_tidy_parameter_struct_case(NAME negative-redeclaration FIXTURE negative/redeclaration.cc COUNT 1 FUNCTION repeated)

include(${PROJECT_SOURCE_DIR}/tests/cmake/tidy-configure-case.cmake)
add_test(NAME tidy-plugin-no-clang-link COMMAND ${CMAKE_COMMAND} -DNACAR_READELF=${NACAR_READELF}
  -DPLUGIN=$<TARGET_FILE:nacar-tidy-parameter-struct> -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-plugin-links.cmake)
nacar_tidy_configure_case(NAME tidy-on-clang-package-missing CASE missing TIDY ON)
nacar_tidy_configure_case(NAME tidy-on-major-mismatch CASE mismatch TIDY ON)
