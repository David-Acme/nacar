nacar_module(NAME tools-tzpack SOURCES tzpack.cc DEPENDS nacar::base-time nacar::base-error fmt::fmt)
target_include_directories(nacar_tools_tzpack PUBLIC ${PROJECT_SOURCE_DIR}/tools)

add_executable(nacar-tzpack main.cc)
target_link_libraries(nacar-tzpack PRIVATE nacar::tools-tzpack)
nacar_apply_no_exceptions(nacar-tzpack)
nacar_apply_platform(nacar-tzpack)
nacar_apply_warnings(nacar-tzpack)
nacar_apply_sanitizers(nacar-tzpack)
nacar_apply_hardening(nacar-tzpack)
nacar_apply_release(nacar-tzpack)

nacar_tzdata_update_target(nacar-tzpack)
