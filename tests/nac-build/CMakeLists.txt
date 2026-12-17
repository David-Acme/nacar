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
