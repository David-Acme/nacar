if(MSVC)
  set(NACAR_PLATFORM_CHECK_STANDARD_LIBRARY msvc-stl)
elseif(NACAR_USES_LIBCXX)
  set(NACAR_PLATFORM_CHECK_STANDARD_LIBRARY libc++)
else()
  set(NACAR_PLATFORM_CHECK_STANDARD_LIBRARY libstdc++)
endif()

add_executable(nacar-platform-check platform-check.cc)
target_compile_definitions(nacar-platform-check PRIVATE
  NACAR_PLATFORM_CHECK_PLATFORM="${NACAR_PLATFORM}"
  NACAR_PLATFORM_CHECK_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
  NACAR_PLATFORM_CHECK_STANDARD_LIBRARY="${NACAR_PLATFORM_CHECK_STANDARD_LIBRARY}")
target_link_libraries(nacar-platform-check PRIVATE
  nacar::runtime nacar::base-id nacar::base-time fmt::fmt)
if(MSVC)
  target_compile_options(nacar-platform-check PRIVATE /EHs-c- /GR-)
else()
  target_compile_options(nacar-platform-check PRIVATE -fno-exceptions -fno-rtti)
endif()
set_target_properties(nacar-platform-check PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
nacar_apply_platform(nacar-platform-check)
nacar_apply_warnings(nacar-platform-check)
nacar_apply_sanitizers(nacar-platform-check)
nacar_apply_hardening(nacar-platform-check)
nacar_apply_release(nacar-platform-check)

install(TARGETS nacar-platform-check RUNTIME DESTINATION bin)
add_test(NAME platform-check COMMAND nacar-platform-check)
