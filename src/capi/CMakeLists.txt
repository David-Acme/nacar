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

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "libnacar exports are pinned only for Linux in F0-A: add abi/<platform>.map for ${CMAKE_SYSTEM_NAME}")
endif()
target_link_options(nacar_runtime PRIVATE -Wl,--version-script=${PROJECT_SOURCE_DIR}/abi/nacar-linux.map)
set_target_properties(nacar_runtime PROPERTIES LINK_DEPENDS ${PROJECT_SOURCE_DIR}/abi/nacar-linux.map)
target_link_libraries(nacar_runtime PUBLIC nacar::base-error)
nacar_apply_platform(nacar_runtime)
target_compile_options(nacar_runtime PRIVATE -fno-exceptions -fno-rtti)

nacar_apply_warnings(nacar_runtime)
nacar_apply_sanitizers(nacar_runtime)
nacar_apply_hardening(nacar_runtime)
nacar_apply_release(nacar_runtime)
