include(CheckIPOSupported)

check_ipo_supported(RESULT NACAR_IPO_SUPPORTED LANGUAGES CXX)
if(NACAR_IPO_SUPPORTED)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

function(nacar_apply_release target)
  if(MSVC)
    return()
  endif()
  target_compile_options(${target} PRIVATE $<$<CONFIG:Release>:-ffunction-sections -fdata-sections>)
  target_link_options(${target} PRIVATE $<$<CONFIG:Release>:-Wl,--gc-sections>)
endfunction()
