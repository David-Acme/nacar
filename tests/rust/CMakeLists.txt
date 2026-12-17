add_test(NAME rust-symbols COMMAND ${CMAKE_COMMAND}
  -DSYMBOLS=${PROJECT_SOURCE_DIR}/abi/nacar.symbols
  -DBINDINGS=${PROJECT_SOURCE_DIR}/bindings/rust/nacar-sys/src/bindings.rs
  -DHELLO=${PROJECT_SOURCE_DIR}/bindings/rust/examples/hello/src/lib.rs
  -DVERSION=${PROJECT_VERSION}
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-rust-surface.cmake)

find_program(NACAR_BINDGEN NAMES bindgen
  DOC "bindgen-cli 0.73.2, the version that generates bindings.rs")
add_test(NAME rust-bindings-drift COMMAND ${CMAKE_COMMAND}
  -DBINDGEN=${NACAR_BINDGEN}
  -DROOT=${PROJECT_SOURCE_DIR}
  -DWORK=${CMAKE_CURRENT_BINARY_DIR}/drift
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-rust-drift.cmake)
set_tests_properties(rust-bindings-drift PROPERTIES SKIP_REGULAR_EXPRESSION "nacar-skip:")

find_program(NACAR_CARGO cargo)
if(NACAR_CARGO AND NOT CMAKE_CROSSCOMPILING)
  set(NACAR_RUST_TARGET_DIR ${CMAKE_CURRENT_BINARY_DIR}/target)
  set(NACAR_RUST_WORKSPACE ${PROJECT_SOURCE_DIR}/bindings/rust/Cargo.toml)
  set(NACAR_RUST_CARGO_ENVIRONMENT
    CARGO_TARGET_DIR=${NACAR_RUST_TARGET_DIR}
    NACAR_LIB_DIR=$<TARGET_LINKER_FILE_DIR:nacar_capi>)
  add_test(NAME rust-build COMMAND ${CMAKE_COMMAND} -E env ${NACAR_RUST_CARGO_ENVIRONMENT}
    ${NACAR_CARGO} build -j 2 --locked --manifest-path ${NACAR_RUST_WORKSPACE} -p nacar-hello)
  set_tests_properties(rust-build PROPERTIES FIXTURES_SETUP rust-workspace)

  if(WIN32)
    set(NACAR_RUST_LIBRARY_VARIABLE PATH)
  elseif(APPLE)
    set(NACAR_RUST_LIBRARY_VARIABLE DYLD_LIBRARY_PATH)
  else()
    set(NACAR_RUST_LIBRARY_VARIABLE LD_LIBRARY_PATH)
  endif()
  set(NACAR_RUST_LIBRARY_PATH "${NACAR_RUST_LIBRARY_VARIABLE}=path_list_prepend:$<TARGET_FILE_DIR:nacar_capi>")

  if(NOT NACAR_SANITIZE)
    add_test(NAME rust-test COMMAND ${CMAKE_COMMAND} -E env ${NACAR_RUST_CARGO_ENVIRONMENT}
      ${NACAR_CARGO} test -j 2 --locked --manifest-path ${NACAR_RUST_WORKSPACE})
    set_tests_properties(rust-test PROPERTIES FIXTURES_REQUIRED rust-workspace
      ENVIRONMENT_MODIFICATION "${NACAR_RUST_LIBRARY_PATH}")
  endif()

  set(NACAR_RUST_RUN_ENVIRONMENT)
  if(NACAR_SANITIZE STREQUAL "address")
    set(NACAR_SANITIZER_RUNTIME_NAME asan)
  elseif(NACAR_SANITIZE STREQUAL "thread")
    set(NACAR_SANITIZER_RUNTIME_NAME tsan)
  endif()
  if(NACAR_SANITIZER_RUNTIME_NAME)
    execute_process(
      COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libclang_rt.${NACAR_SANITIZER_RUNTIME_NAME}-${CMAKE_SYSTEM_PROCESSOR}.so
      OUTPUT_VARIABLE NACAR_SANITIZER_RUNTIME
      OUTPUT_STRIP_TRAILING_WHITESPACE)
    list(APPEND NACAR_RUST_RUN_ENVIRONMENT LD_PRELOAD=${NACAR_SANITIZER_RUNTIME})
  endif()
  add_test(NAME rust-hello COMMAND ${CMAKE_COMMAND} -E env ${NACAR_RUST_RUN_ENVIRONMENT}
    ${NACAR_RUST_TARGET_DIR}/debug/nacar-hello${CMAKE_EXECUTABLE_SUFFIX})
  set_tests_properties(rust-hello PROPERTIES FIXTURES_REQUIRED rust-workspace
    ENVIRONMENT_MODIFICATION "${NACAR_RUST_LIBRARY_PATH}")
endif()
