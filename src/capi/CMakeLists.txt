add_library(nacar_runtime SHARED app.cc version.cc)
add_library(nacar::runtime ALIAS nacar_runtime)

set_target_properties(nacar_runtime PROPERTIES
  OUTPUT_NAME nacar
  C_VISIBILITY_PRESET hidden
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)

target_include_directories(nacar_runtime
  PUBLIC ${PROJECT_SOURCE_DIR}/include
  PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_compile_definitions(nacar_runtime PRIVATE
  NACAR_BUILDING_RUNTIME
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})

include(${PROJECT_SOURCE_DIR}/cmake/nacar-export-list.cmake)
nacar_export_list(nacar_runtime ${PROJECT_SOURCE_DIR}/abi/nacar.symbols)
target_link_libraries(nacar_runtime PUBLIC nacar::base-error)
nacar_apply_platform(nacar_runtime)
target_compile_options(nacar_runtime PRIVATE -fno-exceptions -fno-rtti)

nacar_apply_warnings(nacar_runtime)
nacar_apply_sanitizers(nacar_runtime)
nacar_apply_hardening(nacar_runtime)
nacar_apply_release(nacar_runtime)
