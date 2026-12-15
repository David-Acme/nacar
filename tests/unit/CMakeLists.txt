nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-validate SOURCES base-validate-rules-test.cc base-validate-validate-test.cc DEPENDS nacar::base-validate)
nacar_unit_test(NAME base-money SOURCES base-money-currency-test.cc base-money-arithmetic-test.cc base-money-allocate-test.cc base-money-parse-test.cc base-money-wide-integer-test.cc DEPENDS nacar::base-money)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc DEPENDS nacar::base-text)
nacar_unit_test(NAME base-id SOURCES base-id-uuid7-test.cc base-id-secure-random-test.cc DEPENDS nacar::base-id nacar::base-time)
nacar_unit_test(NAME base-log SOURCES base-log-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME capi SOURCES capi-app-test.cc DEPENDS nacar::runtime)
target_compile_definitions(nacar-test-capi PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
nacar_unit_test(NAME tools SOURCES tools-source-scanner-test.cc tools-banned-gate-test.cc tools-comments-gate-test.cc tools-layout-gate-test.cc tools-file-tree-test.cc tools-tree-gate-test.cc DEPENDS nacar::tools-gates)
target_include_directories(nacar-test-tools PRIVATE ${PROJECT_SOURCE_DIR}/tools)
nacar_unit_test(NAME base-async SOURCES base-async-task-test.cc base-async-propagation-test.cc base-async-affinity-test.cc base-async-scope-test.cc base-async-pool-test.cc base-async-executor-test.cc DEPENDS nacar::base-async Threads::Threads)
nacar_unit_test(NAME base-time-tzif SOURCES base-time-tzif-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-tzif PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-time-packed-tzdata SOURCES base-time-packed-tzdata-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-packed-tzdata PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
