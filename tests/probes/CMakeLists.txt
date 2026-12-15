add_executable(nacar-probe-fixture probe-fixture.cc)
nacar_apply_warnings(nacar-probe-fixture)
nacar_apply_sanitizers(nacar-probe-fixture)
nacar_apply_hardening(nacar-probe-fixture)
nacar_apply_release(nacar-probe-fixture)

nacar_probe_test(NAME base-async SOURCES base-async-probe.cc DEPENDS nacar::base-async EXPECT abort SCENARIOS escape-void escape-value destroy-active-scope control)

set(NACAR_PROBE_CHECK ${PROJECT_SOURCE_DIR}/cmake/nacar-check-probe.cmake)

add_test(NAME probe-check-accepts-abort COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=abort -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-accepts-echo-pair COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=echo-pair -DEXPECT=stderr-matches-stdout -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-accepts-control COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=control -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})

add_test(NAME probe-check-rejects-exit-one COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=exit-one -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-exit-zero COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=exit-zero -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-terminate-signal COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=terminate-signal -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-missing-probe COMMAND ${CMAKE_COMMAND} -DPROBE=${CMAKE_CURRENT_BINARY_DIR}/no-such-probe -DSCENARIO=abort -DEXPECT=abort -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-exit-one-as-pair COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=exit-one -DEXPECT=stderr-matches-stdout -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-silent-pair COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=silent -DEXPECT=stderr-matches-stdout -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})
add_test(NAME probe-check-rejects-stdout-only COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-probe-fixture> -DSCENARIO=stdout-only -DEXPECT=stderr-matches-stdout -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME} -P ${NACAR_PROBE_CHECK})

set_tests_properties(probe-check-rejects-exit-one PROPERTIES PASS_REGULAR_EXPRESSION "expected an abort")
set_tests_properties(probe-check-rejects-exit-zero PROPERTIES PASS_REGULAR_EXPRESSION "expected an abort")
set_tests_properties(probe-check-rejects-terminate-signal PROPERTIES PASS_REGULAR_EXPRESSION "expected an abort")
set_tests_properties(probe-check-rejects-missing-probe PROPERTIES PASS_REGULAR_EXPRESSION "expected an abort")
set_tests_properties(probe-check-rejects-exit-one-as-pair PROPERTIES PASS_REGULAR_EXPRESSION "expected exit 0")
set_tests_properties(probe-check-rejects-silent-pair PROPERTIES PASS_REGULAR_EXPRESSION "no output on stdout or stderr")
set_tests_properties(probe-check-rejects-stdout-only PROPERTIES PASS_REGULAR_EXPRESSION "stdout differs from stderr")
