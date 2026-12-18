nacar_find_conan_package(tomlplusplus)
nacar_platform_source(NACAR_PROJECT_FILES_PLATFORM_SOURCE project-files)

nacar_module(NAME tools-cli SOURCES manifest.cc manifest-rules.cc console.cc diagnostic.cc project-files.cc ${NACAR_PROJECT_FILES_PLATFORM_SOURCE} source-diagnostics.cc check-command.cc compile-command.cc cli.cc DEPENDS nacar::base-error nacar::base-validate nacar::base-json nacar::compiler-syntax nacar::compiler-check nacar::compiler-emit nacar::runtime-vm fmt::fmt tomlplusplus::tomlplusplus)
target_include_directories(nacar_tools_cli PUBLIC ${PROJECT_SOURCE_DIR}/tools PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(nacar_tools_cli PRIVATE
  TOML_EXCEPTIONS=0
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})
target_compile_options(nacar_tools_cli PRIVATE -UNDEBUG "-DTOML_ASSERT(expr)=((void)0)")

add_executable(nacar main.cc)
target_link_libraries(nacar PRIVATE nacar::tools-cli)
nacar_embed_source_fingerprint(nacar)
nacar_apply_no_exceptions(nacar)
nacar_apply_platform(nacar)
nacar_apply_warnings(nacar)
nacar_apply_sanitizers(nacar)
nacar_apply_hardening(nacar)
nacar_apply_release(nacar)
