add_executable(nacar-abi-c-test abi-c-test.c)
target_link_libraries(nacar-abi-c-test PRIVATE nacar::runtime)
target_compile_definitions(nacar-abi-c-test PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
if(MSVC)
  target_compile_options(nacar-abi-c-test PRIVATE /W4 /WX)
else()
  target_compile_options(nacar-abi-c-test PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
set_target_properties(nacar-abi-c-test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
nacar_apply_platform(nacar-abi-c-test)
nacar_apply_sanitizers(nacar-abi-c-test)
nacar_apply_hardening(nacar-abi-c-test)
nacar_apply_release(nacar-abi-c-test)

add_test(NAME abi-c COMMAND nacar-abi-c-test)

if(NACAR_OBJECT_FORMAT STREQUAL "pe")
  get_filename_component(NACAR_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    set(NACAR_VC_LLVM_HOST ARM64)
  else()
    set(NACAR_VC_LLVM_HOST x64)
  endif()
  find_program(NACAR_EXPORT_TOOL NAMES llvm-readobj
    HINTS "${NACAR_COMPILER_DIR}" "$ENV{VCINSTALLDIR}/Tools/Llvm/${NACAR_VC_LLVM_HOST}/bin" "$ENV{VCINSTALLDIR}/Tools/Llvm/x64/bin" REQUIRED)
elseif(CMAKE_NM)
  set(NACAR_EXPORT_TOOL ${CMAKE_NM})
else()
  find_program(NACAR_EXPORT_TOOL NAMES nm llvm-nm REQUIRED)
endif()
add_test(NAME abi-symbols
  COMMAND ${CMAKE_COMMAND}
  -DLIBRARY=$<TARGET_FILE:nacar_runtime>
  -DSYMBOLS=${PROJECT_SOURCE_DIR}/abi/nacar.symbols
  -DFORMAT=${NACAR_OBJECT_FORMAT}
  -DTOOL=${NACAR_EXPORT_TOOL}
  -DSOURCE_ROOT=${PROJECT_SOURCE_DIR}
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-abi.cmake)
if(NOT CMAKE_CROSSCOMPILING)
  add_test(NAME abi-signatures COMMAND nacar-gate abi ${PROJECT_SOURCE_DIR})
endif()

find_program(NACAR_CARGO cargo)
if(NACAR_CARGO AND NOT CMAKE_CROSSCOMPILING)
  set(NACAR_RUST_TARGET_DIR ${CMAKE_BINARY_DIR}/tests/abi/rust-target)
  add_test(NAME abi-rust-build COMMAND ${CMAKE_COMMAND} -E env
    CARGO_TARGET_DIR=${NACAR_RUST_TARGET_DIR}
    NACAR_INCLUDE_DIR=${PROJECT_SOURCE_DIR}/include
    NACAR_LIBRARY_DIR=$<TARGET_LINKER_FILE_DIR:nacar_runtime>
    ${NACAR_CARGO} build -j 2 --release --locked
    --manifest-path ${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml)
  set_tests_properties(abi-rust-build PROPERTIES FIXTURES_SETUP abi-rust)

  set(NACAR_RUST_RUN_ENVIRONMENT NACAR_EXPECTED_VERSION=${PROJECT_VERSION})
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
  add_test(NAME abi-rust COMMAND ${CMAKE_COMMAND} -E env ${NACAR_RUST_RUN_ENVIRONMENT}
    ${NACAR_RUST_TARGET_DIR}/release/nacar-abi-check)
  set_tests_properties(abi-rust PROPERTIES FIXTURES_REQUIRED abi-rust)
  if(WIN32)
    set_tests_properties(abi-rust PROPERTIES
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:nacar_runtime>")
  endif()
endif()
