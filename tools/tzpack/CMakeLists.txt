nacar_module(NAME tools-tzpack SOURCES tzpack.cc DEPENDS nacar::base-time nacar::base-error fmt::fmt)

add_executable(nacar-tzpack main.cc)
target_link_libraries(nacar-tzpack PRIVATE nacar::tools-tzpack)
target_compile_options(nacar-tzpack PRIVATE -fno-exceptions -fno-rtti)
nacar_apply_platform(nacar-tzpack)
nacar_apply_warnings(nacar-tzpack)
nacar_apply_sanitizers(nacar-tzpack)
nacar_apply_hardening(nacar-tzpack)
nacar_apply_release(nacar-tzpack)

nacar_tzdata_update_target(nacar-tzpack)
