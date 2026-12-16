set(NACAR_BINDGEN_PIN 0.73.2)
if(NOT DEFINED ROOT OR NOT DEFINED WORK OR NOT DEFINED BINDGEN)
  message(FATAL_ERROR "ROOT, WORK and BINDGEN must be set")
endif()
if(NOT EXISTS "${BINDGEN}")
  message(STATUS "nacar-skip: bindgen-cli ${NACAR_BINDGEN_PIN} is not installed; put it on PATH or pass -DNACAR_BINDGEN=<path>")
  return()
endif()
execute_process(
  COMMAND "${BINDGEN}" --version
  OUTPUT_VARIABLE NACAR_BINDGEN_VERSION
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE NACAR_BINDGEN_RESULT)
if(NOT NACAR_BINDGEN_RESULT EQUAL 0 OR NOT NACAR_BINDGEN_VERSION STREQUAL "bindgen ${NACAR_BINDGEN_PIN}")
  message(FATAL_ERROR "${BINDGEN} reports '${NACAR_BINDGEN_VERSION}', the pinned version is bindgen ${NACAR_BINDGEN_PIN}")
endif()
file(MAKE_DIRECTORY "${WORK}")
set(NACAR_GENERATED "${WORK}/bindings.rs")
execute_process(
  COMMAND "${BINDGEN}" "${ROOT}/include/nacar/nacar.h"
    --allowlist-function "nacar_.*" --allowlist-type "nacar_.*"
    --no-layout-tests --use-core --rust-edition 2024 --rust-target 1.85
    --disable-header-comment --formatter prettyplease --output "${NACAR_GENERATED}"
  RESULT_VARIABLE NACAR_GENERATE_RESULT
  ERROR_VARIABLE NACAR_GENERATE_ERROR)
if(NOT NACAR_GENERATE_RESULT EQUAL 0)
  message(FATAL_ERROR "bindgen failed on nacar.h: ${NACAR_GENERATE_ERROR}")
endif()
set(NACAR_COMMITTED "${ROOT}/bindings/rust/nacar-sys/src/bindings.rs")
if(REGENERATE)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E copy "${NACAR_GENERATED}" "${NACAR_COMMITTED}")
  message(STATUS "regenerated ${NACAR_COMMITTED} with bindgen ${NACAR_BINDGEN_PIN}")
  return()
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E compare_files "${NACAR_GENERATED}" "${NACAR_COMMITTED}"
  RESULT_VARIABLE NACAR_COMPARE_RESULT)
if(NOT NACAR_COMPARE_RESULT EQUAL 0)
  message(FATAL_ERROR "${NACAR_COMMITTED} differs from bindgen ${NACAR_BINDGEN_PIN} output. "
    "Regenerate it with: cmake -DBINDGEN=<bindgen> -DROOT=<repository> -DWORK=<any directory> -DREGENERATE=ON -P cmake/nacar-check-rust-drift.cmake")
endif()
message(STATUS "rust-bindings-drift: ${NACAR_COMMITTED} matches bindgen ${NACAR_BINDGEN_PIN}")
