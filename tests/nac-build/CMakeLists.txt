nacar_unit_test(NAME nac-build SOURCES nac-build-test.cc DEPENDS nacar::runtime-vm)
nacar_compile_nac(TARGET nacar-test-nac-build NAME nacFixture NAMESPACE nacar::test::nac SOURCES sources/card.nac)
nacar_nac_compiler(NACAR_NAC_REFERENCE_TOOL)
set(NACAR_NAC_REFERENCE ${CMAKE_CURRENT_BINARY_DIR}/reference/card.nacb)
add_custom_command(
  OUTPUT ${NACAR_NAC_REFERENCE}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/reference
  COMMAND ${NACAR_NAC_REFERENCE_TOOL} compile ${CMAKE_CURRENT_SOURCE_DIR}/sources/card.nac --out ${NACAR_NAC_REFERENCE}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sources/card.nac ${NACAR_NAC_REFERENCE_TOOL}
  COMMENT "Compiling card.nac for the reference blob"
  VERBATIM)
nacar_embed_files(TARGET nacar-test-nac-build NAME nacReference NAMESPACE nacar::test::nac FILES ${NACAR_NAC_REFERENCE})
nacar_nac_compiler(NACAR_NAC_PROBE_TOOL)
add_test(NAME nac-build-invalid-source COMMAND ${CMAKE_COMMAND}
  -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/invalid
  -DWORK=${CMAKE_CURRENT_BINARY_DIR}/invalid-source
  -DNACAR_CLI=$<TARGET_FILE:${NACAR_NAC_PROBE_TOOL}>
  -DNACAR_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
  -DNACAR_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/sources/invalid-missing-unit.nac
  -DGENERATOR=${CMAKE_GENERATOR}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/invalid-check.cmake)
add_test(NAME nac-build-duplicate-stem COMMAND ${CMAKE_COMMAND}
  -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/invalid
  -DWORK=${CMAKE_CURRENT_BINARY_DIR}/duplicate-stem
  -DNACAR_CLI=$<TARGET_FILE:${NACAR_NAC_PROBE_TOOL}>
  -DNACAR_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
  "-DNACAR_SOURCES=${CMAKE_CURRENT_SOURCE_DIR}/sources/card.nac;${CMAKE_CURRENT_SOURCE_DIR}/invalid/card.nac"
  -DGENERATOR=${CMAKE_GENERATOR}
  "-DEXPECT=has two sources named card.nac"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/config-check.cmake)
add_test(NAME nac-build-bad-source-name COMMAND ${CMAKE_COMMAND}
  -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/invalid
  -DWORK=${CMAKE_CURRENT_BINARY_DIR}/bad-source-name
  -DNACAR_CLI=$<TARGET_FILE:${NACAR_NAC_PROBE_TOOL}>
  -DNACAR_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
  "-DNACAR_SOURCES=${CMAKE_CURRENT_SOURCE_DIR}/sources/card.txt"
  -DGENERATOR=${CMAKE_GENERATOR}
  "-DEXPECT=SOURCES must be .nac files named"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/config-check.cmake)
add_test(NAME nac-build-fingerprint-rules COMMAND ${CMAKE_COMMAND}
  "-DNACAR_FINGERPRINT_SCRIPT=${PROJECT_SOURCE_DIR}/cmake/nacar-fingerprint.cmake"
  -DNACAR_WORK=${CMAKE_CURRENT_BINARY_DIR}/fingerprint-rules
  "-DNACAR_BINARY_SAMPLE=${PROJECT_SOURCE_DIR}/src/base/time/tzdata/bundle.bin"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/fingerprint-rules.cmake)
add_test(NAME nac-build-fingerprint-flag COMMAND ${CMAKE_COMMAND}
  -DNACAR_CLI=$<TARGET_FILE:nacar>
  "-DNACAR_EMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
  -DNACAR_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
  -DNACAR_SOURCE_TREE=${PROJECT_SOURCE_DIR}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/fingerprint-flag-check.cmake)
if(CMAKE_CROSSCOMPILING AND NOT CMAKE_HOST_WIN32)
  foreach(NACAR_STAMP_MODE IN ITEMS match mismatch)
    add_test(NAME nac-build-host-fingerprint-${NACAR_STAMP_MODE} COMMAND ${CMAKE_COMMAND}
      -DNACAR_MODE=${NACAR_STAMP_MODE}
      -DNACAR_WORK=${CMAKE_CURRENT_BINARY_DIR}/host-fingerprint-${NACAR_STAMP_MODE}
      -DNACAR_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake
      -DNACAR_PROBE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/host-stamp
      -DNACAR_PROBE_VERSION=${PROJECT_VERSION}
      -DNACAR_SOURCE_TREE=${PROJECT_SOURCE_DIR}
      -DNACAR_TOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}
      -DNACAR_GENERATOR=${CMAKE_GENERATOR}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/host-stamp-check.cmake)
  endforeach()
endif()
