nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-log SOURCES base-log-test.cc DEPENDS nacar::base-log)
