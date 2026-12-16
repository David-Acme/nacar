include(CheckCXXSourceCompiles)
set(CMAKE_TRY_COMPILE_CONFIGURATION "${CMAKE_BUILD_TYPE}")
check_cxx_source_compiles("
#include <vector>
#if defined(_MSVC_STL_VERSION) && (!defined(_ITERATOR_DEBUG_LEVEL) || _ITERATOR_DEBUG_LEVEL != 0)
#error container proxies
#endif
int main() { return 0; }
" NACAR_STL_WITHOUT_CONTAINER_PROXIES)

if(NACAR_SANITIZE STREQUAL "thread")
  message(STATUS "The allocation tests are skipped under ThreadSanitizer: its runtime defines operator new and delete, which the counter also defines")
elseif(NOT NACAR_STL_WITHOUT_CONTAINER_PROXIES)
  message(STATUS "The allocation tests are skipped with the MSVC STL at _ITERATOR_DEBUG_LEVEL other than 0: every container construction allocates a _Container_proxy, so the counter does not measure nacar")
else()
  add_library(nacar-test-allocation-counter STATIC allocation-counter.cc)
  target_include_directories(nacar-test-allocation-counter PUBLIC ${PROJECT_SOURCE_DIR}/tests/support)
  nacar_apply_platform(nacar-test-allocation-counter)
  nacar_apply_warnings(nacar-test-allocation-counter)

  nacar_unit_test(NAME base-memory-alloc SOURCES base-memory-alloc-test.cc DEPENDS nacar::base-memory nacar-test-allocation-counter)
  nacar_unit_test(NAME runtime-reactive-alloc SOURCES runtime-reactive-alloc-test.cc DEPENDS nacar::runtime-reactive nacar-test-allocation-counter)
  nacar_unit_test(NAME runtime-vm-alloc SOURCES runtime-vm-alloc-test.cc DEPENDS nacar::runtime-vm nacar-test-allocation-counter)
  nacar_unit_test(NAME render-alloc SOURCES render-alloc-test.cc ../support/render-canvas.cc DEPENDS nacar::render nacar-test-allocation-counter)
  nacar_unit_test(NAME glyph-cache-alloc SOURCES glyph-cache-alloc-test.cc DEPENDS nacar::text nacar::render-atlas Freetype::Freetype nacar-test-allocation-counter)
  nacar_unit_test(NAME text-fonts-alloc SOURCES text-fonts-alloc-test.cc DEPENDS nacar::text-fonts nacar-test-allocation-counter)
  if(NACAR_PLATFORM STREQUAL "linux")
    target_compile_definitions(nacar-test-text-fonts-alloc PRIVATE NACAR_LINUX_LOOKUP_ALLOCATION_TEST)
  endif()
  target_include_directories(nacar-test-glyph-cache-alloc PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
  nacar_embed_files(TARGET nacar-test-glyph-cache-alloc NAME glyphCacheAllocFonts FILES ${PROJECT_SOURCE_DIR}/tests/data/fonts/nacar-test-sans.ttf)
  nacar_unit_test(NAME text-paragraph-alloc SOURCES text-paragraph-alloc-test.cc DEPENDS nacar::text-paragraph nacar::text nacar-test-allocation-counter Freetype::Freetype)
  target_include_directories(nacar-test-text-paragraph-alloc PRIVATE ${PROJECT_SOURCE_DIR}/tests/support)
  nacar_embed_files(TARGET nacar-test-text-paragraph-alloc NAME paragraphAllocFiles FILES ${PROJECT_SOURCE_DIR}/tests/data/text/fonts/nacar-test-bidi.ttf)
  nacar_unit_test(NAME scene-alloc SOURCES scene-alloc-test.cc DEPENDS nacar::scene nacar-test-allocation-counter)
  nacar_unit_test(NAME layout-alloc SOURCES layout-alloc-test.cc DEPENDS nacar::layout nacar-test-allocation-counter)
  nacar_unit_test(NAME frame-alloc SOURCES frame-alloc-test.cc ../support/render-canvas.cc DEPENDS nacar::frame nacar::scene nacar::render nacar-test-allocation-counter)
endif()
