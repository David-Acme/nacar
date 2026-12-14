nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME tools SOURCES tools-source-scanner-test.cc tools-banned-gate-test.cc tools-comments-gate-test.cc tools-layout-gate-test.cc tools-file-tree-test.cc tools-tree-gate-test.cc DEPENDS nacar::tools-gates)
target_include_directories(nacar-test-tools PRIVATE ${PROJECT_SOURCE_DIR}/tools)
