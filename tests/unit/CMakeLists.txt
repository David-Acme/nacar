nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc DEPENDS nacar::base-time)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME capi SOURCES capi-app-test.cc DEPENDS nacar::runtime)
target_compile_definitions(nacar-test-capi PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
