nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-async SOURCES base-async-task-test.cc base-async-propagation-test.cc base-async-affinity-test.cc base-async-scope-test.cc base-async-pool-test.cc base-async-executor-test.cc DEPENDS nacar::base-async Threads::Threads)
