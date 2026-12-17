function(nacar_platform_case)
  cmake_parse_arguments(ARG "" "NAME;SYSTEM;PLATFORM;FORMAT;EXPECT;ERROR" "FILES" ${ARGN})
  add_test(NAME platform-${ARG_NAME} COMMAND ${CMAKE_COMMAND}
    -DSYSTEM=${ARG_SYSTEM} -DSTEM=widget "-DFILES=${ARG_FILES}"
    -DPLATFORM=${ARG_PLATFORM} -DFORMAT=${ARG_FORMAT} -DEXPECT=${ARG_EXPECT} "-DERROR=${ARG_ERROR}"
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/work/${ARG_NAME}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/platform-check.cmake)
endfunction()

nacar_platform_case(NAME linux-selects-linux-over-posix SYSTEM Linux
  FILES "widget-linux.cc;widget-posix.cc" PLATFORM linux FORMAT elf EXPECT widget-linux.cc)
nacar_platform_case(NAME linux-falls-back-to-posix SYSTEM Linux
  FILES "widget-posix.cc" PLATFORM linux FORMAT elf EXPECT widget-posix.cc)
nacar_platform_case(NAME linux-ignores-windows-file SYSTEM Linux
  FILES "widget-windows.cc" ERROR "nacar has no widget source for platform linux: add widget-linux.cc in")
nacar_platform_case(NAME android-selects-android-over-linux SYSTEM Android
  FILES "widget-android.cc;widget-linux.cc;widget-posix.cc" PLATFORM android FORMAT elf EXPECT widget-android.cc)
nacar_platform_case(NAME android-reuses-linux-file SYSTEM Android
  FILES "widget-linux.cc;widget-posix.cc" PLATFORM android FORMAT elf EXPECT widget-linux.cc)
nacar_platform_case(NAME android-falls-back-to-posix SYSTEM Android
  FILES "widget-posix.cc" PLATFORM android FORMAT elf EXPECT widget-posix.cc)
nacar_platform_case(NAME android-missing-source-names-file SYSTEM Android
  FILES "" ERROR "nacar has no widget source for platform android: add widget-android.cc in")
nacar_platform_case(NAME macos-selects-macos-over-apple SYSTEM Darwin
  FILES "widget-macos.cc;widget-apple.cc;widget-posix.cc" PLATFORM macos FORMAT macho EXPECT widget-macos.cc)
nacar_platform_case(NAME macos-uses-apple-file SYSTEM Darwin
  FILES "widget-apple.cc;widget-posix.cc" PLATFORM macos FORMAT macho EXPECT widget-apple.cc)
nacar_platform_case(NAME macos-falls-back-to-posix SYSTEM Darwin
  FILES "widget-posix.cc" PLATFORM macos FORMAT macho EXPECT widget-posix.cc)
nacar_platform_case(NAME ios-selects-ios-over-apple SYSTEM iOS
  FILES "widget-ios.cc;widget-apple.cc;widget-posix.cc" PLATFORM ios FORMAT macho EXPECT widget-ios.cc)
nacar_platform_case(NAME ios-uses-apple-file SYSTEM iOS
  FILES "widget-apple.cc;widget-posix.cc" PLATFORM ios FORMAT macho EXPECT widget-apple.cc)
nacar_platform_case(NAME windows-selects-windows SYSTEM Windows
  FILES "widget-windows.cc" PLATFORM windows FORMAT pe EXPECT widget-windows.cc)
nacar_platform_case(NAME windows-has-no-posix-fallback SYSTEM Windows
  FILES "widget-posix.cc" ERROR "nacar has no widget source for platform windows: add widget-windows.cc in")
nacar_platform_case(NAME unknown-system-fails SYSTEM Plan9
  FILES "widget-linux.cc" ERROR "nacar does not support CMAKE_SYSTEM_NAME 'Plan9'")
nacar_platform_case(NAME empty-system-fails SYSTEM ""
  FILES "widget-linux.cc" ERROR "nacar does not support CMAKE_SYSTEM_NAME ''")

add_executable(nacar-test-tzpack-read tzpack-read.cc)
target_include_directories(nacar-test-tzpack-read PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(nacar-test-tzpack-read PRIVATE nacar::base-time fmt::fmt)
nacar_apply_platform(nacar-test-tzpack-read)
nacar_apply_warnings(nacar-test-tzpack-read)
nacar_apply_sanitizers(nacar-test-tzpack-read)
nacar_apply_hardening(nacar-test-tzpack-read)
nacar_apply_release(nacar-test-tzpack-read)
nacar_apply_tail_calls(nacar-test-tzpack-read)

foreach(TZPACK_CASE IN ITEMS usage missing-tree invalid-version unwritable-output packs)
  add_test(NAME tools-tzpack-cli-${TZPACK_CASE} COMMAND ${CMAKE_COMMAND}
    -DTOOL=$<TARGET_FILE:nacar-tzpack>
    -DREADER=$<TARGET_FILE:nacar-test-tzpack-read>
    -DCASE=${TZPACK_CASE}
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tzpack-cli/${TZPACK_CASE}
    -DEMULATOR=$<TARGET_PROPERTY:nacar-tzpack,CROSSCOMPILING_EMULATOR>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tzpack-check.cmake)
endforeach()

foreach(FIND_CASE IN ITEMS stray-control stray-blocked nested-system-search)
  add_test(NAME cmake-find-conan-package-${FIND_CASE} COMMAND ${CMAKE_COMMAND}
    -DCASE=${FIND_CASE}
    -DMODULE=${PROJECT_SOURCE_DIR}/cmake/nacar-find-conan-package.cmake
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/find-conan-package/${FIND_CASE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/find-conan-package-check.cmake)
endforeach()

foreach(EMBED_CASE IN ITEMS default qualified single digit-start trailing-colons leading-colons empty space)
  add_test(NAME cmake-embed-namespace-${EMBED_CASE} COMMAND ${CMAKE_COMMAND}
    -DCASE=${EMBED_CASE}
    -DGENERATOR=${CMAKE_GENERATOR}
    -DMODULE=${PROJECT_SOURCE_DIR}/cmake/nacar-embed.cmake
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/embed-namespace/${EMBED_CASE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/embed-namespace-check.cmake)
endforeach()

if(NACAR_PLATFORM STREQUAL "linux")
  find_program(NACAR_READELF NAMES readelf llvm-readelf REQUIRED)
  add_test(NAME platform-linkage-no-x11-wayland-glib COMMAND ${CMAKE_COMMAND}
    -DREADELF=${NACAR_READELF}
    "-DFILES=$<TARGET_FILE:nacar-test-platform>;$<TARGET_FILE:nacar-test-platform-window>;$<TARGET_FILE:nacar-test-platform-no-display>"
    -P ${PROJECT_SOURCE_DIR}/cmake/nacar-check-linkage.cmake)
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/tidy-configure-case.cmake)
nacar_tidy_configure_case(NAME tidy-off-clang-unreachable CASE off TIDY OFF)
