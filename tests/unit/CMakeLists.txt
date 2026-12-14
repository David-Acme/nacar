nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc DEPENDS nacar::base-text)
