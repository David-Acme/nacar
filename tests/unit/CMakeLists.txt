nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc base-time-tz-source-test.cc base-time-posix-tz-test.cc DEPENDS nacar::base-time nacar::base-time-tzdata)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-validate SOURCES base-validate-rules-test.cc base-validate-validate-test.cc DEPENDS nacar::base-validate)
nacar_unit_test(NAME base-money SOURCES base-money-currency-test.cc base-money-arithmetic-test.cc base-money-allocate-test.cc base-money-parse-test.cc base-money-wide-integer-test.cc DEPENDS nacar::base-money)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc DEPENDS nacar::base-text)
nacar_unit_test(NAME base-id SOURCES base-id-uuid7-test.cc base-id-secure-random-test.cc DEPENDS nacar::base-id nacar::base-time)
nacar_unit_test(NAME base-json SOURCES base-json-parse-test.cc base-json-value-test.cc base-json-writer-test.cc base-json-convert-test.cc base-json-suite-test.cc DEPENDS nacar::base-json nacar::base-id nacar::base-money nacar::base-time)
set(NACAR_JSON_SUITE_DIR ${PROJECT_SOURCE_DIR}/tests/data/json-test-suite)
set(NACAR_JSON_SUITE_FILES
  i_number_huge_exp.json
  i_number_real_underflow.json
  i_number_too_big_neg_int.json
  i_number_too_big_pos_int.json
  i_number_very_big_negative_int.json
  i_string_invalid_utf-8.json
  i_string_UTF-16LE_with_BOM.json
  i_structure_500_nested_arrays.json
  n_array_1_true_without_comma.json
  n_array_a_invalid_utf8.json
  n_array_colon_instead_of_comma.json
  n_array_extra_comma.json
  n_array_incomplete.json
  n_array_just_comma.json
  n_array_spaces_vertical_tab_formfeed.json
  n_array_unclosed.json
  n_incomplete_false.json
  n_incomplete_null.json
  n_multidigit_number_then_00.json
  n_number_-01.json
  n_number_0.3e.json
  n_number_1.0e+.json
  n_number_+1.json
  n_number_hex_1_digit.json
  n_number_Inf.json
  n_number_++.json
  n_number_-NaN.json
  n_number_NaN.json
  n_number_real_without_fractional_part.json
  n_number_with_leading_zero.json
  n_object_bad_value.json
  n_object_comma_instead_of_colon.json
  n_object_missing_key.json
  n_object_single_quote.json
  n_object_trailing_comma.json
  n_object_unquoted_key.json
  n_string_1_surrogate_then_escape.json
  n_string_1_surrogate_then_escape_u1x.json
  n_string_escape_x.json
  n_string_incomplete_surrogate_escape_invalid.json
  n_string_invalid_unicode_escape.json
  n_string_invalid-utf-8-in-escape.json
  n_string_unescaped_ctrl_char.json
  n_string_unescaped_newline.json
  n_structure_capitalized_True.json
  n_structure_lone-invalid-utf-8.json
  n_structure_null-byte-outside-string.json
  n_structure_object_with_comment.json
  n_structure_open_array_object.json
  n_structure_unclosed_array.json
  n_structure_UTF8_BOM_no_data.json
  n_structure_whitespace_formfeed.json
  y_array_arraysWithSpaces.json
  y_array_empty.json
  y_array_empty-string.json
  y_array_with_1_and_newline.json
  y_array_with_several_null.json
  y_array_with_trailing_space.json
  y_number_0e+1.json
  y_number_0e1.json
  y_number_double_close_to_zero.json
  y_number_int_with_exp.json
  y_number.json
  y_number_minus_zero.json
  y_number_negative_zero.json
  y_number_real_capital_e.json
  y_number_real_exponent.json
  y_number_real_fraction_exponent.json
  y_number_real_neg_exp.json
  y_number_real_pos_exponent.json
  y_number_simple_int.json
  y_object_duplicated_key.json
  y_object_empty.json
  y_object_escaped_null_in_key.json
  y_object_extreme_numbers.json
  y_object.json
  y_object_simple.json
  y_object_string_unicode.json
  y_string_allowed_escapes.json
  y_string_backslash_and_u_escaped_zero.json
  y_string_escaped_control_character.json
  y_string_nonCharacterInUTF-8_U+10FFFF.json
  y_string_space.json
  y_string_surrogates_U+1D11E_MUSICAL_SYMBOL_G_CLEF.json
  y_string_unicode.json
  y_string_unicode_U+10FFFE_nonchar.json
  y_string_utf8.json
  y_structure_lonely_negative_real.json
  y_structure_string_empty.json
  y_structure_whitespace_array.json
)
file(GLOB NACAR_JSON_SUITE_ON_DISK RELATIVE ${NACAR_JSON_SUITE_DIR} CONFIGURE_DEPENDS ${NACAR_JSON_SUITE_DIR}/*.json)
set(NACAR_JSON_SUITE_LISTED ${NACAR_JSON_SUITE_FILES})
list(SORT NACAR_JSON_SUITE_LISTED)
list(SORT NACAR_JSON_SUITE_ON_DISK)
if(NOT NACAR_JSON_SUITE_LISTED STREQUAL NACAR_JSON_SUITE_ON_DISK)
  message(FATAL_ERROR "tests/data/json-test-suite does not match NACAR_JSON_SUITE_FILES in tests/unit/CMakeLists.txt")
endif()
list(LENGTH NACAR_JSON_SUITE_FILES NACAR_JSON_SUITE_COUNT)
set(NACAR_JSON_SUITE_PATHS "")
foreach(NACAR_JSON_SUITE_FILE IN LISTS NACAR_JSON_SUITE_FILES)
  list(APPEND NACAR_JSON_SUITE_PATHS ${NACAR_JSON_SUITE_DIR}/${NACAR_JSON_SUITE_FILE})
endforeach()
nacar_embed_files(TARGET nacar-test-base-json NAME jsonTestSuiteFiles FILES ${NACAR_JSON_SUITE_PATHS})
target_compile_definitions(nacar-test-base-json PRIVATE NACAR_JSON_SUITE_COUNT=${NACAR_JSON_SUITE_COUNT})
nacar_unit_test(NAME base-log SOURCES base-log-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME base-log-platform-sink SOURCES base-log-platform-sink-test.cc DEPENDS nacar::base-log)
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
nacar_unit_test(NAME embed-files SOURCES embed-files-test.cc)
nacar_embed_files(TARGET nacar-test-embed-files NAME embedFixtureFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/embed-fixture/zero-byte.bin ${PROJECT_SOURCE_DIR}/tests/data/embed-fixture/nul-byte.bin)
