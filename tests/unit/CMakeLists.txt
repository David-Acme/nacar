if(NACAR_PLATFORM STREQUAL "windows")
  set(NACAR_PATH_LOCK_SOURCES ../support/path-lock-windows.cc)
  set(NACAR_PATH_LOCK_LIBS advapi32)
  set(NACAR_NAMED_PIPE_SOURCES ../support/named-pipe-windows.cc)
  set(NACAR_JUNCTION_SOURCES ../support/junction-windows.cc)
else()
  set(NACAR_PATH_LOCK_SOURCES ../support/path-lock-posix.cc)
  set(NACAR_PATH_LOCK_LIBS)
  set(NACAR_NAMED_PIPE_SOURCES)
  set(NACAR_JUNCTION_SOURCES)
endif()
nacar_unit_test(NAME base-time SOURCES base-civil-date-test.cc base-civil-time-test.cc base-fixed-zone-test.cc base-instant-test.cc base-manual-clock-test.cc base-system-clock-test.cc base-time-zone-test.cc base-time-tz-source-test.cc base-time-posix-tz-test.cc DEPENDS nacar::base-time nacar::base-time-tzdata)
nacar_unit_test(NAME base-error SOURCES base-error-test.cc DEPENDS nacar::base-error)
nacar_unit_test(NAME base-locale SOURCES base-locale-plural-operands-test.cc base-locale-plural-test.cc base-locale-plural-table-test.cc base-locale-invariant-test.cc base-locale-request-test.cc base-locale-fake-icu-test.cc ../support/foreign/fake-icu.cc DEPENDS nacar::base-locale nacar::base-money nacar::base-time)
target_include_directories(nacar-test-base-locale PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
target_include_directories(nacar-test-base-locale SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/src/base/locale/foreign)
if(NACAR_PLATFORM MATCHES "^(linux|windows)$")
  nacar_unit_test(NAME base-locale-system SOURCES base-locale-system-test.cc DEPENDS nacar::base-locale nacar::base-money nacar::base-time TEST_PROPERTIES SKIP_RETURN_CODE 77)
endif()
if(NACAR_PLATFORM STREQUAL "linux")
  nacar_unit_test(NAME base-locale-loader SOURCES base-locale-loader-test.cc DEPENDS nacar::base-locale)
endif()
if(NACAR_PLATFORM MATCHES "^(android|macos|ios)$")
  nacar_unit_test(NAME base-locale-unavailable SOURCES base-locale-unavailable-test.cc DEPENDS nacar::base-locale)
endif()
nacar_unit_test(NAME base-locale-samples SOURCES base-locale-plural-samples-test.cc DEPENDS nacar::base-locale)
nacar_embed_files(TARGET nacar-test-base-locale-samples NAME cldrPluralSampleFiles FILES ${NACAR_PLURALS_DIR}/plurals.xml ${NACAR_PLURALS_DIR}/ordinals.xml)
nacar_unit_test(NAME tools-plurals SOURCES tools-plurals-test.cc DEPENDS nacar::tools-plurals nacar::base-locale)
target_include_directories(nacar-test-tools-plurals PRIVATE ${PROJECT_SOURCE_DIR}/tools)
nacar_embed_files(TARGET nacar-test-tools-plurals NAME cldrPluralToolFiles FILES ${NACAR_PLURALS_DIR}/plurals.xml ${NACAR_PLURALS_DIR}/ordinals.xml)
nacar_unit_test(NAME base-validate SOURCES base-validate-rules-test.cc base-validate-validate-test.cc DEPENDS nacar::base-validate)
nacar_unit_test(NAME base-money SOURCES base-money-currency-test.cc base-money-arithmetic-test.cc base-money-allocate-test.cc base-money-parse-test.cc base-money-wide-integer-test.cc DEPENDS nacar::base-money)
nacar_unit_test(NAME base-text SOURCES base-text-utf8-test.cc base-text-normalize-test.cc base-text-ascii-test.cc base-text-number-test.cc base-text-grapheme-test.cc base-text-grapheme-break-test.cc DEPENDS nacar::base-text)
nacar_embed_files(TARGET nacar-test-base-text NAME graphemeBreakTestFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/unicode/GraphemeBreakTest-18.0.0.txt)
nacar_unit_test(NAME base-id SOURCES base-id-uuid7-test.cc base-id-secure-random-test.cc DEPENDS nacar::base-id nacar::base-time)
nacar_unit_test(NAME base-json SOURCES base-json-parse-test.cc base-json-value-test.cc base-json-writer-test.cc base-json-convert-test.cc base-json-suite-test.cc DEPENDS nacar::base-json nacar::base-id nacar::base-money nacar::base-time)
file(GLOB NACAR_JSON_SUITE_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/data/json-test-suite/*.json)
list(SORT NACAR_JSON_SUITE_FILES)
nacar_embed_files(TARGET nacar-test-base-json NAME jsonTestSuiteFiles FILES ${NACAR_JSON_SUITE_FILES})
nacar_unit_test(NAME base-log SOURCES base-log-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME base-memory SOURCES base-memory-arena-test.cc base-memory-slot-map-test.cc base-memory-spsc-channel-test.cc base-memory-frame-arenas-test.cc DEPENDS nacar::base-memory)
nacar_unit_test(NAME base-memory-property SOURCES base-memory-property-test.cc ../support/property.cc DEPENDS nacar::base-memory)
target_include_directories(nacar-test-base-memory-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-memory-stress SOURCES base-memory-stress-test.cc DEPENDS nacar::base-memory Threads::Threads)
nacar_unit_test(NAME base-log-platform-sink SOURCES base-log-platform-sink-test.cc DEPENDS nacar::base-log)
nacar_unit_test(NAME capi SOURCES capi-app-test.cc DEPENDS nacar::capi)
target_compile_definitions(nacar-test-capi PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
if(NACAR_PLATFORM MATCHES "^(linux|windows|macos)$")
  nacar_unit_test(NAME tools-measure SOURCES tools-measure-protocol-test.cc tools-measure-counters-test.cc DEPENDS nacar::tools-measure Threads::Threads)
endif()
nacar_unit_test(NAME tools SOURCES tools-source-scanner-test.cc tools-banned-gate-test.cc tools-comments-gate-test.cc tools-layout-gate-test.cc tools-log-content-gate-test.cc tools-licenses-gate-test.cc tools-deps-gate-test.cc tools-file-tree-test.cc tools-tree-gate-test.cc tools-abi-gate-test.cc tools-includes-gate-test.cc tools-budget-math-test.cc tools-budget-file-test.cc ../support/scratch-directory.cc ${NACAR_PATH_LOCK_SOURCES} DEPENDS nacar::tools-gates ${NACAR_PATH_LOCK_LIBS})
target_include_directories(nacar-test-tools PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-async SOURCES base-async-task-test.cc base-async-propagation-test.cc base-async-affinity-test.cc base-async-scope-test.cc base-async-pool-test.cc base-async-executor-test.cc DEPENDS nacar::base-async Threads::Threads)
nacar_unit_test(NAME base-time-tzif SOURCES base-time-tzif-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-tzif PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-time-packed-tzdata SOURCES base-time-packed-tzdata-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-packed-tzdata PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME tools-tzpack SOURCES tools-tzpack-test.cc ../support/scratch-directory.cc ${NACAR_PATH_LOCK_SOURCES} DEPENDS nacar::tools-tzpack nacar::base-time ${NACAR_PATH_LOCK_LIBS})
target_include_directories(nacar-test-tools-tzpack PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/tests/support)
if(NACAR_PLATFORM STREQUAL "linux")
  nacar_unit_test(NAME base-time-tz-tree SOURCES base-time-tz-source-tree-test.cc ../support/scratch-directory.cc ${NACAR_PATH_LOCK_SOURCES} DEPENDS nacar::base-time ${NACAR_PATH_LOCK_LIBS})
  target_include_directories(nacar-test-base-time-tz-tree PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
nacar_unit_test(NAME base-time-tzif-zone SOURCES base-time-tzif-zone-test.cc ../support/tz-bytes.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-tzif-zone PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-time-posix-tz-equivalence SOURCES base-time-posix-tz-equivalence-test.cc ../support/property.cc DEPENDS nacar::base-time)
target_include_directories(nacar-test-base-time-posix-tz-equivalence PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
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
nacar_unit_test(NAME layout SOURCES layout-yoga-fixtures-test.cc layout-measure-test.cc layout-style-test.cc layout-tree-test.cc DEPENDS nacar::layout)
nacar_unit_test(NAME scene SOURCES scene-tree-test.cc scene-update-test.cc scene-query-test.cc scene-damage-test.cc scene-measure-test.cc scene-extent-test.cc DEPENDS nacar::scene)
nacar_unit_test(NAME scene-property SOURCES scene-property-test.cc scene-hit-property-test.cc ../support/property.cc DEPENDS nacar::scene)
target_include_directories(nacar-test-scene-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME frame SOURCES frame-display-list-test.cc frame-incremental-test.cc frame-repaint-test.cc frame-paint-test.cc frame-golden-test.cc ../support/render-canvas.cc DEPENDS nacar::frame nacar::scene nacar::render)
target_include_directories(nacar-test-frame PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
if(NOT MSVC)
  target_compile_options(nacar-test-frame PRIVATE -ffp-contract=off)
endif()
nacar_embed_files(TARGET nacar-test-frame NAME frameGoldenFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-colour.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-move.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-resize.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-removal.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-clip.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-reorder.rgba)
nacar_unit_test(NAME frame-property SOURCES frame-property-test.cc ../support/property.cc ../support/render-canvas.cc DEPENDS nacar::frame nacar::scene nacar::render)
target_include_directories(nacar-test-frame-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
if(NOT MSVC)
  target_compile_options(nacar-test-frame-property PRIVATE -ffp-contract=off)
endif()
nacar_unit_test(NAME frame-text SOURCES frame-text-test.cc frame-text-golden-test.cc frame-text-incremental-test.cc frame-text-property-test.cc frame-text-eviction-test.cc ../support/property.cc ../support/render-canvas.cc DEPENDS nacar::frame nacar::scene nacar::render nacar::text nacar::text-paragraph Freetype::Freetype)
target_include_directories(nacar-test-frame-text PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-frame-text NAME frameTextFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf ${PROJECT_SOURCE_DIR}/tests/data/text/fonts/nacar-test-bidi.ttf)
nacar_embed_files(TARGET nacar-test-frame-text NAME frameTextGoldenFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-text-hola.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-text-bidi.rgba ${PROJECT_SOURCE_DIR}/tests/data/frame/frame-text-clip.rgba)
if(NOT MSVC)
  target_compile_options(nacar-test-frame-text PRIVATE -ffp-contract=off)
endif()
nacar_unit_test(NAME layout-property SOURCES layout-style-property-test.cc ../support/property.cc DEPENDS nacar::layout)
target_include_directories(nacar-test-layout-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
if(NACAR_PLATFORM STREQUAL "windows")
  nacar_unit_test(NAME base-time-tz-windows SOURCES base-time-tz-source-windows-test.cc DEPENDS nacar::base-time)
  nacar_unit_test(NAME text-fonts-windows-axes SOURCES text-fonts-windows-axes-test.cc DEPENDS nacar::text-fonts)
  nacar_embed_files(TARGET nacar-test-text-fonts-windows-axes NAME windowsAxesTestFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf)
  target_link_libraries(nacar-test-text-fonts-windows-axes PRIVATE dwrite)
endif()
if(NACAR_PLATFORM STREQUAL "android")
  nacar_unit_test(NAME base-time-tz-android SOURCES base-time-tz-source-android-test.cc DEPENDS nacar::base-time)
endif()
nacar_unit_test(NAME tools-cli SOURCES tools-cli-manifest-test.cc tools-cli-manifest-shape-test.cc tools-cli-command-test.cc tools-cli-project-test.cc tools-cli-compile-test.cc ../support/scratch-directory.cc ${NACAR_PATH_LOCK_SOURCES} ${NACAR_NAMED_PIPE_SOURCES} ${NACAR_JUNCTION_SOURCES} DEPENDS nacar::tools-cli nacar::base-json nacar::runtime-vm ${NACAR_PATH_LOCK_LIBS})
target_include_directories(nacar-test-tools-cli PRIVATE ${PROJECT_SOURCE_DIR}/tools ${PROJECT_SOURCE_DIR}/tests/support)
target_compile_definitions(nacar-test-tools-cli PRIVATE
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
if(NACAR_PLATFORM STREQUAL "windows")
  target_compile_definitions(nacar-test-tools-cli PRIVATE NACAR_TEST_WINDOWS=1 NACAR_CHARACTER_DEVICE_PATH="NUL")
else()
  target_compile_definitions(nacar-test-tools-cli PRIVATE NACAR_CHARACTER_DEVICE_PATH="/dev/null")
  if(NOT NACAR_PLATFORM STREQUAL "android")
    target_compile_definitions(nacar-test-tools-cli PRIVATE NACAR_HAS_MKFIFO=1)
  endif()
endif()
nacar_unit_test(NAME base-money-property SOURCES base-money-property-test.cc ../support/property.cc DEPENDS nacar::base-money)
target_include_directories(nacar-test-base-money-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-text-property SOURCES base-text-property-test.cc ../support/property.cc DEPENDS nacar::base-text)
target_include_directories(nacar-test-base-text-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-time-property SOURCES base-time-property-test.cc ../support/property.cc DEPENDS nacar::base-time nacar::base-time-tzdata)
target_include_directories(nacar-test-base-time-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME base-id-property SOURCES base-id-property-test.cc ../support/property.cc DEPENDS nacar::base-id nacar::base-time)
target_include_directories(nacar-test-base-id-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME embed-files SOURCES embed-files-test.cc)
nacar_embed_files(TARGET nacar-test-embed-files NAME embedFixtureFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/embed-fixture/zero-byte.bin ${PROJECT_SOURCE_DIR}/tests/data/embed-fixture/nul-byte.bin)
nacar_embed_files(TARGET nacar-test-embed-files NAME embedNamespacedFiles NAMESPACE nacar::embedtest FILES ${PROJECT_SOURCE_DIR}/tests/data/embed-fixture/nul-byte.bin)
nacar_unit_test(NAME render SOURCES render-validate-test.cc render-blend-test.cc render-paint-test.cc render-shadow-test.cc render-damage-test.cc render-math-test.cc render-golden-test.cc render-property-test.cc ../support/render-canvas.cc ../support/property.cc DEPENDS nacar::render)
target_include_directories(nacar-test-render PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
if(NOT MSVC)
  target_compile_options(nacar-test-render PRIVATE -ffp-contract=off)
endif()
nacar_embed_files(TARGET nacar-test-render NAME renderGoldenFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/render/rect-border.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/rect-linear.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/rect-radial.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/rect-conic.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/shadow.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/mask.rgba ${PROJECT_SOURCE_DIR}/tests/data/render/mixed.rgba)
if(NACAR_PLATFORM MATCHES "^(linux|windows|macos)$")
  nacar_unit_test(NAME app SOURCES app-frame-loop-test.cc app-frame-snapshot-test.cc ../support/render-canvas.cc DEPENDS nacar::app nacar::frame nacar::render nacar::scene)
  target_include_directories(nacar-test-app PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
nacar_unit_test(NAME compiler-syntax SOURCES compiler-syntax-lexer-test.cc compiler-syntax-line-index-test.cc compiler-syntax-tree-test.cc compiler-syntax-property-test.cc compiler-syntax-switch-test.cc compiler-syntax-parser-test.cc compiler-syntax-parser-recovery-test.cc compiler-syntax-parser-property-test.cc ../support/property.cc DEPENDS nacar::compiler-syntax)
target_include_directories(nacar-test-compiler-syntax PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-compiler-syntax NAME compilerSyntaxSwitchFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/nac/switch.nac)
nacar_unit_test(NAME runtime-catalog SOURCES runtime-catalog-test.cc DEPENDS nacar::runtime-catalog)
nacar_unit_test(NAME compiler-emit SOURCES compiler-emit-lowering-test.cc compiler-emit-hello-test.cc compiler-emit-instance-test.cc DEPENDS nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm)
nacar_unit_test(NAME compiler-emit-input SOURCES compiler-emit-input-test.cc DEPENDS nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm)
nacar_unit_test(NAME runtime-vm SOURCES runtime-vm-blob-test.cc runtime-vm-verifier-test.cc runtime-vm-machine-test.cc runtime-vm-bench-test.cc runtime-vm-element-property-test.cc ../support/property.cc DEPENDS nacar::runtime-vm nacar::runtime-reactive)
target_include_directories(nacar-test-runtime-vm PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
file(GLOB NACAR_EMIT_GOLDEN_NAC CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-*.nac)
file(GLOB NACAR_EMIT_GOLDEN_VALUES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/data/nac/emit/valid-*.values)
nacar_unit_test(NAME compiler-emit-golden SOURCES compiler-emit-golden-test.cc DEPENDS nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm)
nacar_embed_files(TARGET nacar-test-compiler-emit-golden NAME compilerEmitGoldenFiles FILES ${NACAR_EMIT_GOLDEN_NAC} ${NACAR_EMIT_GOLDEN_VALUES})
nacar_unit_test(NAME compiler-emit-property SOURCES compiler-emit-property-test.cc ../support/property.cc DEPENDS nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm)
nacar_unit_test(NAME runtime-bridge SOURCES runtime-bridge-test.cc DEPENDS nacar::runtime-bridge nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm nacar::frame nacar::render nacar::text nacar::scene nacar::layout Freetype::Freetype)
target_include_directories(nacar-test-runtime-bridge PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-runtime-bridge NAME runtimeBridgeFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf)
nacar_unit_test(NAME runtime-bridge-paint SOURCES runtime-bridge-paint-test.cc ../support/render-canvas.cc DEPENDS nacar::runtime-bridge nacar::compiler-emit nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm nacar::frame nacar::scene nacar::render nacar::text Freetype::Freetype)
nacar_embed_files(TARGET nacar-test-runtime-bridge-paint NAME runtimeBridgePaintFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf)
target_include_directories(nacar-test-runtime-bridge-paint PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
target_include_directories(nacar-test-compiler-emit-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME compiler-check SOURCES compiler-check-golden-test.cc compiler-check-color-test.cc compiler-check-color-property-test.cc ../support/property.cc compiler-check-literal-test.cc compiler-check-limits-test.cc compiler-check-property-test.cc compiler-check-model-test.cc compiler-check-scope-test.cc compiler-check-access-test.cc compiler-check-duplicate-id-test.cc compiler-check-recovery-test.cc compiler-check-cycle-test.cc compiler-check-geometry-test.cc ../support/property.cc DEPENDS nacar::compiler-check nacar::compiler-syntax)
target_include_directories(nacar-test-compiler-check PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-compiler-check NAME compilerCheckGoldenFiles FILES
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-alias-initializer.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-alias-initializer.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-argument-count.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-argument-count.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-argument-type.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-argument-type.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-binding-cycle.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-binding-cycle.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-color-literal.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-color-literal.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-color-operators.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-color-operators.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-component-handler.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-component-handler.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-condition-type.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-condition-type.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-binding.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-binding.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-declaration.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-declaration.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-id.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-id.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-names.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-duplicate-names.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-handler-forms.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-handler-forms.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-initializer-and-animate.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-initializer-and-animate.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-call.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-call.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-members.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-members.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-top.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-malformed-top.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-member-and-callee.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-member-and-callee.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-misplaced-member.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-misplaced-member.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-missing-unit.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-missing-unit.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-mixed-units.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-mixed-units.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-a-value.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-a-value.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-accessible.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-accessible.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-callable.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-not-callable.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-number-not-representable.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-number-not-representable.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-operator-types.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-operator-types.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-parse-error-recovery.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-parse-error-recovery.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-component-value.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-component-value.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-id-shadows-property.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-id-shadows-property.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-self-cycle.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-scope-self-cycle.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-state-members.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-state-members.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-state-root-name.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-state-root-name.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-cycle.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-cycle.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-forms.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-forms.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-type.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-two-way-type.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-type-mismatch.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-type-mismatch.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unary-and-conditional.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unary-and-conditional.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-element.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-element.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-name.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-name.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-property.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-property.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-signal.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-signal.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-type.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-type.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-unit.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unknown-unit.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unsupported-for.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-unsupported-for.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-in.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-in.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-out.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-out.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-private.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/invalid-write-private.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/proposal-switch.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/proposal-switch.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-alias-rect-default.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-alias-rect-default.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-alias-text-default.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-alias-text-default.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-color.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-color.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-comparisons.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-comparisons.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-component-handler.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-component-handler.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-conditional.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-conditional.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-declared.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-declared.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-dependency-sets.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-dependency-sets.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-handler.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-handler.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-import-opaque.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-import-opaque.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-instance-props.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-instance-props.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-minimal.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-minimal.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-models.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-models.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-nested-when.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-nested-when.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-opaque-reads.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-opaque-reads.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-operators.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-operators.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-scope-property-over-import.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-scope-property-over-import.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-scope-root-property.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-scope-root-property.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-state-fields.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-state-fields.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-state.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-state.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-two-way.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-two-way.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-units.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-units.nac
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-when.expected
  ${PROJECT_SOURCE_DIR}/tests/data/nac/check/valid-when.nac)
nacar_unit_test(NAME render-atlas SOURCES render-atlas-shelf-packer-test.cc render-atlas-test.cc DEPENDS nacar::render-atlas)
nacar_unit_test(NAME render-atlas-property SOURCES render-atlas-property-test.cc ../support/property.cc DEPENDS nacar::render-atlas)
target_include_directories(nacar-test-render-atlas-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_unit_test(NAME text SOURCES text-font-face-test.cc text-font-variable-test.cc text-shape-run-test.cc text-shape-golden-test.cc text-rasterize-glyph-test.cc text-glyph-cache-test.cc DEPENDS nacar::text nacar::base-text nacar::render-atlas Freetype::Freetype)
target_include_directories(nacar-test-text PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-text NAME textTestFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf)
nacar_unit_test(NAME text-paragraph SOURCES text-paragraph-layout-test.cc text-paragraph-bidi-test.cc text-paragraph-corpus-test.cc text-paragraph-allocator-test.cc text-paragraph-concurrency-test.cc DEPENDS nacar::text-paragraph nacar::text nacar::base-text Freetype::Freetype)
target_include_directories(nacar-test-text-paragraph PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-text-paragraph NAME paragraphTestFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/text/fonts/nacar-test-bidi.ttf ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/01-en.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/02-ar-numbers.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/03-he.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/04-hi.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/05-th.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/06-zh.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/07-emoji-zwj.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/08-combining.txt ${PROJECT_SOURCE_DIR}/tests/data/text/corpus/09-mixed-bidi.txt)
nacar_unit_test(NAME runtime-reactive SOURCES runtime-reactive-builder-test.cc runtime-reactive-graph-test.cc runtime-reactive-bench-test.cc ../support/bench-metrics.cc DEPENDS nacar::runtime-reactive)
target_include_directories(nacar-test-runtime-reactive PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_benchmark(nacar-test-runtime-reactive ARGUMENTS "[.bench]")
nacar_unit_test(NAME runtime-reactive-property SOURCES runtime-reactive-property-test.cc ../support/property.cc DEPENDS nacar::runtime-reactive)
target_include_directories(nacar-test-runtime-reactive-property PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
if(NACAR_PLATFORM MATCHES "^(linux|windows|macos)$")
  nacar_unit_test(NAME platform SOURCES platform-start-test.cc platform-window-test.cc platform-events-test.cc platform-wait-test.cc platform-clipboard-test.cc platform-wake-test.cc platform-present-test.cc ../support/platform-move.cc DEPENDS nacar::platform)
  target_include_directories(nacar-test-platform PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
nacar_unit_test(NAME text-fonts SOURCES text-fonts-discovery-test.cc DEPENDS nacar::text-fonts)
nacar_unit_test(NAME text-font-axis-values SOURCES text-font-axis-values-test.cc DEPENDS nacar::text-fonts)
nacar_unit_test(NAME text-fonts-ranking SOURCES text-fonts-ranking-test.cc DEPENDS nacar::text-fonts)
nacar_unit_test(NAME text-fonts-system SOURCES text-fonts-system-test.cc DEPENDS nacar::text-fonts nacar::text Freetype::Freetype)
nacar_unit_test(NAME text-fonts-file-faces SOURCES text-fonts-file-faces-test.cc text-fonts-face-coverage-test.cc ../support/scratch-directory.cc DEPENDS nacar::text-fonts nacar::text Freetype::Freetype)
target_include_directories(nacar-test-text-fonts-file-faces PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
nacar_embed_files(TARGET nacar-test-text-fonts-file-faces NAME textFileFaceFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf)
target_compile_definitions(nacar-test-text-fonts-system PRIVATE NACAR_FONT_FACE_NAMES)
if(NACAR_PLATFORM MATCHES "^(macos|ios|android)$")
  target_compile_definitions(nacar-test-text-fonts-system PRIVATE NACAR_FONT_COVERAGE_LISTING)
endif()
if(NACAR_PLATFORM MATCHES "^(macos|ios)$")
  target_compile_definitions(nacar-test-text-fonts-system PRIVATE NACAR_FONT_CORE_TEXT)
endif()
if(NACAR_PLATFORM STREQUAL "linux")
  nacar_unit_test(NAME text-fonts-fontconfig SOURCES text-fonts-fontconfig-test.cc DEPENDS nacar::text-fonts)
  add_library(nacar-test-fake-fontconfig SHARED ../support/foreign/fake-fontconfig.cc)
  target_include_directories(nacar-test-fake-fontconfig SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/tests/support/foreign)
  target_compile_definitions(nacar-test-fake-fontconfig PRIVATE NACAR_FAKE_VARIABLE_FONT="${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf")
  target_compile_definitions(nacar-test-text-fonts-fontconfig PRIVATE NACAR_FAKE_VARIABLE_FONT="${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf")
  target_compile_definitions(nacar-test-text-fonts-fontconfig PRIVATE NACAR_FAKE_FONTCONFIG="$<TARGET_FILE:nacar-test-fake-fontconfig>")
  add_dependencies(nacar-test-text-fonts-fontconfig nacar-test-fake-fontconfig)
  target_link_libraries(nacar-test-text-fonts-fontconfig PRIVATE nacar-test-fake-fontconfig)
  add_library(nacar-test-fake-fontconfig-legacy SHARED ../support/foreign/fake-fontconfig.cc)
  target_include_directories(nacar-test-fake-fontconfig-legacy SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/tests/support/foreign)
  target_compile_definitions(nacar-test-fake-fontconfig-legacy PRIVATE NACAR_FAKE_LEGACY)
  target_compile_definitions(nacar-test-fake-fontconfig-legacy PRIVATE NACAR_FAKE_VARIABLE_FONT="${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf")
  target_compile_definitions(nacar-test-text-fonts-fontconfig PRIVATE NACAR_FAKE_FONTCONFIG_LEGACY="$<TARGET_FILE:nacar-test-fake-fontconfig-legacy>")
  add_dependencies(nacar-test-text-fonts-fontconfig nacar-test-fake-fontconfig-legacy)
  add_library(nacar-test-fake-fontconfig-no-charset SHARED ../support/foreign/fake-fontconfig.cc)
  target_include_directories(nacar-test-fake-fontconfig-no-charset SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/tests/support/foreign)
  target_compile_definitions(nacar-test-fake-fontconfig-no-charset PRIVATE NACAR_FAKE_NO_CHARSET_HAS_CHAR)
  target_compile_definitions(nacar-test-fake-fontconfig-no-charset PRIVATE NACAR_FAKE_VARIABLE_FONT="${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-variable.ttf")
  target_compile_definitions(nacar-test-text-fonts-fontconfig PRIVATE NACAR_FAKE_FONTCONFIG_NO_CHARSET_HAS_CHAR="$<TARGET_FILE:nacar-test-fake-fontconfig-no-charset>")
  add_dependencies(nacar-test-text-fonts-fontconfig nacar-test-fake-fontconfig-no-charset)
  set(NACAR_FONTCONFIG_REAL_DIR ${PROJECT_BINARY_DIR}/tests/fontconfig-real)
  nacar_unit_test(NAME text-fonts-fontconfig-real SOURCES text-fonts-fontconfig-real-test.cc DEPENDS nacar::text-fonts TEST_PROPERTIES ENVIRONMENT "FONTCONFIG_FILE=${NACAR_FONTCONFIG_REAL_DIR}/fonts.conf" RUN_SERIAL TRUE)
  target_compile_definitions(nacar-test-text-fonts-fontconfig-real PRIVATE NACAR_FONTCONFIG_REAL_DIR="${NACAR_FONTCONFIG_REAL_DIR}")
  nacar_embed_files(TARGET nacar-test-text-fonts-fontconfig-real NAME fontconfigRealFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf)
endif()
if(NACAR_PLATFORM STREQUAL "linux")
  nacar_unit_test(NAME platform-no-display SOURCES platform-no-display-test.cc DEPENDS nacar::platform NO_DISPLAY)
endif()
if(NACAR_PLATFORM MATCHES "^(linux|windows|macos)$")
  set(NACAR_GPU_VALIDATION_SETTINGS ${CMAKE_CURRENT_BINARY_DIR}/gpu-validation/vk_layer_settings.txt)
  file(WRITE ${NACAR_GPU_VALIDATION_SETTINGS} "khronos_validation.debug_action = VK_DBG_LAYER_ACTION_LOG_MSG\nkhronos_validation.report_flags = info,warn,error,perf\n")
  set(NACAR_GPU_EXPECTED_FORMATS_SOURCE gpu-embedded-formats-${NACAR_PLATFORM}-test.cc)
  nacar_unit_test(NAME gpu-device SOURCES gpu-device-test.cc ${NACAR_LSAN_HOOK_SOURCES} ${NACAR_GPU_EXPECTED_FORMATS_SOURCE} DEPENDS nacar::gpu nacar::base-json
    TEST_PROPERTIES ENVIRONMENT "VK_LAYER_SETTINGS_PATH=${NACAR_GPU_VALIDATION_SETTINGS}" ${NACAR_GPU_DRIVER_PROPERTIES} FAIL_REGULAR_EXPRESSION "Validation (Error|Warning|Performance)")
  target_include_directories(nacar-test-gpu-device PRIVATE ${PROJECT_SOURCE_DIR}/tests/support ${NACAR_EMBED_DIR})
  nacar_unit_test(NAME gpu-shader-format SOURCES gpu-shader-format-test.cc DEPENDS nacar::gpu)
  target_include_directories(nacar-test-gpu-shader-format PRIVATE ${PROJECT_SOURCE_DIR}/tests/support ${NACAR_EMBED_DIR})
  if(NACAR_PLATFORM STREQUAL "linux")
    add_test(NAME gpu-device-no-driver COMMAND nacar-test-gpu-device "[.no-driver]")
    set_tests_properties(gpu-device-no-driver PROPERTIES
      ENVIRONMENT "VK_DRIVER_FILES=/nonexistent/nacar-no-driver.json")
    nacar_unit_test(NAME gpu-device-fault SOURCES gpu-device-fault-test.cc ../support/gpu-sdl-fault.cc
      ${NACAR_LSAN_HOOK_SOURCES} DEPENDS nacar::gpu nacar::base-json
      TEST_PROPERTIES ENVIRONMENT "VK_LAYER_SETTINGS_PATH=${NACAR_GPU_VALIDATION_SETTINGS}" ${NACAR_GPU_DRIVER_PROPERTIES} FAIL_REGULAR_EXPRESSION "Validation (Error|Warning|Performance)")
    target_include_directories(nacar-test-gpu-device-fault PRIVATE ${PROJECT_SOURCE_DIR}/tests/support ${NACAR_EMBED_DIR})
    target_link_options(nacar-test-gpu-device-fault PRIVATE "LINKER:--wrap=SDL_InitSubSystem,--wrap=SDL_CreateProperties,--wrap=SDL_CreateGPUTransferBuffer,--wrap=SDL_CreateGPUBuffer,--wrap=SDL_CreateGPUTexture,--wrap=SDL_CreateGPUShader,--wrap=SDL_CreateGPUGraphicsPipeline,--wrap=SDL_WaitForGPUFences,--wrap=SDL_AcquireGPUCommandBuffer,--wrap=SDL_MapGPUTransferBuffer,--wrap=SDL_SubmitGPUCommandBufferAndAcquireFence,--wrap=SDL_WaitForGPUIdle")
  endif()
  nacar_unit_test(NAME gpu-render SOURCES gpu-render-test.cc ../support/render-canvas.cc ${NACAR_LSAN_HOOK_SOURCES} DEPENDS nacar::gpu nacar::render nacar::render-gpu nacar::base-json
    TEST_PROPERTIES ENVIRONMENT "VK_LAYER_SETTINGS_PATH=${NACAR_GPU_VALIDATION_SETTINGS}" ${NACAR_GPU_DRIVER_PROPERTIES} FAIL_REGULAR_EXPRESSION "Validation (Error|Warning|Performance)")
  target_include_directories(nacar-test-gpu-render PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
endif()
