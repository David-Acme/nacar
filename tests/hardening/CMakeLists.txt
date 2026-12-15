add_executable(nacar-hardening-bounds-probe bounds-probe.cc)
nacar_apply_platform(nacar-hardening-bounds-probe)
nacar_apply_warnings(nacar-hardening-bounds-probe)
nacar_apply_sanitizers(nacar-hardening-bounds-probe)
nacar_apply_hardening(nacar-hardening-bounds-probe)
nacar_apply_release(nacar-hardening-bounds-probe)
nacar_link_crt_reports(nacar-hardening-bounds-probe)
add_test(NAME hardening-bounds
  COMMAND ${CMAKE_COMMAND} -DPROBE=$<TARGET_FILE:nacar-hardening-bounds-probe>
  -DTARGET_SYSTEM=${CMAKE_SYSTEM_NAME}
  -DEMULATOR=$<TARGET_PROPERTY:nacar-hardening-bounds-probe,CROSSCOMPILING_EMULATOR>
  -P ${PROJECT_SOURCE_DIR}/cmake/nacar-hardening-check.cmake)
