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
