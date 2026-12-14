nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
