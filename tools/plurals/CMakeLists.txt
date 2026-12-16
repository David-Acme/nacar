nacar_module(NAME tools-plurals SOURCES plurals.cc plural-rules.cc DEPENDS nacar::base-locale nacar::base-error fmt::fmt)
target_include_directories(nacar_tools_plurals PUBLIC ${PROJECT_SOURCE_DIR}/tools)

add_executable(nacar-plurals main.cc)
target_link_libraries(nacar-plurals PRIVATE nacar::tools-plurals)
nacar_apply_no_exceptions(nacar-plurals)
nacar_apply_platform(nacar-plurals)
nacar_apply_warnings(nacar-plurals)
nacar_apply_sanitizers(nacar-plurals)
nacar_apply_hardening(nacar-plurals)
nacar_apply_release(nacar-plurals)

nacar_plurals_update_target(nacar-plurals)
