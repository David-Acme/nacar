nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-money SOURCES base-money-currency-test.cc base-money-arithmetic-test.cc base-money-allocate-test.cc base-money-parse-test.cc base-money-wide-integer-test.cc DEPENDS nacar::base-money)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc DEPENDS nacar::base-text)
