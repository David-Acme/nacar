function(nacar_apply_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /permissive- /W4 /utf-8 /Zc:__cplusplus)
    if(NACAR_WERROR)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:-pedantic-errors>
      $<$<COMPILE_LANGUAGE:CXX>:-Wall>
      $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
      $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>
      $<$<COMPILE_LANGUAGE:CXX>:-Wconversion>
      $<$<COMPILE_LANGUAGE:CXX>:-Wsign-conversion>
      $<$<COMPILE_LANGUAGE:CXX>:-Wshadow>
      $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>
      $<$<COMPILE_LANGUAGE:CXX>:-Wold-style-cast>
      $<$<COMPILE_LANGUAGE:CXX>:-Wcast-align>
      $<$<COMPILE_LANGUAGE:CXX>:-Woverloaded-virtual>
      $<$<COMPILE_LANGUAGE:CXX>:-Wnull-dereference>
      $<$<COMPILE_LANGUAGE:CXX>:-Wdouble-promotion>
      $<$<COMPILE_LANGUAGE:CXX>:-Wformat=2>
      $<$<COMPILE_LANGUAGE:CXX>:-Wimplicit-fallthrough>
      $<$<COMPILE_LANGUAGE:CXX>:-Wmissing-field-initializers>)
    if(NACAR_WERROR)
      target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Werror>)
    endif()
  endif()
endfunction()
