nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc base-time-tz-source-test.cc base-time-posix-tz-test.cc DEPENDS nacar::base-time nacar::base-time-tzdata)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-validate SOURCES base-validate-rules-test.cc base-validate-validate-test.cc DEPENDS nacar::base-validate)
nacar_unit_test(NAME base-money SOURCES base-money-currency-test.cc base-money-arithmetic-test.cc base-money-allocate-test.cc base-money-parse-test.cc base-money-wide-integer-test.cc DEPENDS nacar::base-money)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc base-text-grapheme-test.cc base-text-grapheme-break-test.cc DEPENDS nacar::base-text)
target_compile_definitions(nacar-test-base-text PRIVATE NACAR_GRAPHEME_BREAK_TEST_FILE="${PROJECT_SOURCE_DIR}/tests/data/unicode/GraphemeBreakTest-18.0.0.txt")
nacar_unit_test(NAME base-id SOURCES base-id-uuid7-test.cc base-id-secure-random-test.cc DEPENDS nacar::base-id nacar::base-time)
nacar_unit_test(NAME base-json SOURCES base-json-parse-test.cc base-json-value-test.cc base-json-writer-test.cc base-json-convert-test.cc base-json-suite-test.cc DEPENDS nacar::base-json nacar::base-id nacar::base-money nacar::base-time)
target_compile_definitions(nacar-test-base-json PRIVATE NACAR_JSON_SUITE_DIR="${PROJECT_SOURCE_DIR}/tests/data/json-test-suite")
nacar_unit_test(NAME base-log SOURCES base-log-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME base-log-platform-sink SOURCES base-log-platform-sink-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME capi SOURCES capi-app-test.cc DEPENDS nacar::runtime)
target_compile_definitions(nacar-test-capi PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
nacar_unit_test(NAME tools SOURCES tools-source-scanner-test.cc tools-banned-gate-test.cc tools-comments-gate-test.cc tools-layout-gate-test.cc tools-log-content-gate-test.cc tools-file-tree-test.cc tools-tree-gate-test.cc DEPENDS nacar::tools-gates)
target_include_directories(nacar-test-tools PRIVATE ${PROJECT_SOURCE_DIR}/tools)
nacar_unit_test(NAME base-async SOURCES base-async-task-test.cc base-async-propagation-test.cc base-async-affinity-test.cc base-async-scope-test.cc base-async-pool-test.cc base-async-executor-test.cc DEPENDS nacar::base-async Threads::Threads)
nacar_unit_test(NAME base-time-tzif SOURCES base-time-tzif-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-tzif PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-time-packed-tzdata SOURCES base-time-packed-tzdata-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-packed-tzdata PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME tools-tzpack SOURCES tools-tzpack-test.cc ../support/scratch-directory.cc DEPENDS nacar::tools-tzpack nacar::base-time)
target_include_directories(nacar-test-tools-tzpack PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/tests/support)
if(NACAR_PLATFORM STREQUAL "linux")
  nacar_unit_test(NAME base-time-tz-tree SOURCES base-time-tz-source-tree-test.cc ../support/scratch-directory.cc DEPENDS nacar::base-time)
  target_include_directories(nacar-test-base-time-tz-tree PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
nacar_unit_test(NAME base-time-tzif-zone SOURCES base-time-tzif-zone-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-tzif-zone PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
include(CheckCXXSymbolExists)
include(CheckCXXSourceCompiles)
check_cxx_symbol_exists(__GLIBCXX__ version NACAR_LIBSTDCXX)
check_cxx_source_compiles("
#include <version>
#if !defined(__GLIBCXX__) || !defined(_GLIBCXX_RELEASE) || _GLIBCXX_RELEASE < 16
#error the TZif oracle needs libstdc++ 16 or newer (libstdc++ bug 116110)
#endif
int main() { return 0; }
" NACAR_LIBSTDCXX16)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NACAR_LIBSTDCXX AND NACAR_LIBSTDCXX16)
  nacar_unit_test(NAME base-time-tzif-oracle SOURCES base-time-tzif-oracle-test.cc ../support/chrono-time-zone.cc DEPENDS nacar::base-time)
  target_include_directories(nacar-test-base-time-tzif-oracle PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
if(NACAR_PLATFORM STREQUAL "windows")
  nacar_unit_test(NAME base-time-tz-windows SOURCES base-time-tz-source-windows-test.cc DEPENDS nacar::base-time)
endif()
if(NACAR_PLATFORM STREQUAL "android")
  nacar_unit_test(NAME base-time-tz-android SOURCES base-time-tz-source-android-test.cc DEPENDS nacar::base-time)
endif()
nacar_unit_test(NAME tools-cli SOURCES tools-cli-manifest-test.cc tools-cli-manifest-shape-test.cc tools-cli-command-test.cc ../support/scratch-directory.cc DEPENDS nacar::tools-cli)
target_include_directories(nacar-test-tools-cli PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/tests/support)
target_compile_definitions(nacar-test-tools-cli PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
