nacar_module(NAME tools-gates SOURCES source-scanner.cc source-files.cc comments-gate.cc banned-gate.cc layout-gate.cc file-tree.cc tree-gate.cc DEPENDS nacar::base-error fmt::fmt)

add_executable(nacar-gate main.cc)
target_link_libraries(nacar-gate PRIVATE nacar::tools-gates)
target_compile_options(nacar-gate PRIVATE -fno-exceptions -fno-rtti)
nacar_apply_warnings(nacar-gate)
nacar_apply_sanitizers(nacar-gate)
nacar_apply_hardening(nacar-gate)
nacar_apply_release(nacar-gate)
