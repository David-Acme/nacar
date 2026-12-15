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
