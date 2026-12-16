add_library(nacar_capi SHARED app.cc version.cc)
add_library(nacar::capi ALIAS nacar_capi)

set_target_properties(nacar_capi PROPERTIES
  OUTPUT_NAME nacar
  C_VISIBILITY_PRESET hidden
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)

target_include_directories(nacar_capi
  PUBLIC ${PROJECT_SOURCE_DIR}/include
  PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_compile_definitions(nacar_capi PRIVATE
  NACAR_BUILDING_CAPI
  NACAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  NACAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  NACAR_VERSION_PATCH=${PROJECT_VERSION_PATCH})

include(${PROJECT_SOURCE_DIR}/cmake/nacar-export-list.cmake)
nacar_export_list(nacar_capi ${PROJECT_SOURCE_DIR}/abi/nacar.symbols)
target_link_libraries(nacar_capi PUBLIC nacar::base-error)
nacar_apply_platform(nacar_capi)
nacar_apply_no_exceptions(nacar_capi)

nacar_apply_warnings(nacar_capi)
nacar_apply_sanitizers(nacar_capi)
nacar_apply_hardening(nacar_capi)
nacar_apply_release(nacar_capi)
