macro(nacar_find_conan_package)
  find_package(${ARGV} REQUIRED CONFIG
    NO_SYSTEM_ENVIRONMENT_PATH
    NO_CMAKE_SYSTEM_PATH
    NO_CMAKE_PACKAGE_REGISTRY
    NO_CMAKE_SYSTEM_PACKAGE_REGISTRY)
endmacro()

macro(nacar_find_sdl3)
  if(NOT TARGET nacar-sdl3)
    nacar_find_conan_package(SDL3)
    add_library(nacar-sdl3 INTERFACE)
    target_link_libraries(nacar-sdl3 INTERFACE SDL3::SDL3)
    if(NACAR_PLATFORM STREQUAL "macos")
      target_link_libraries(nacar-sdl3 INTERFACE "-framework IOKit")
    endif()
  endif()
endmacro()
