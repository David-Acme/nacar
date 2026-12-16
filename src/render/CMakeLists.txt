nacar_module(NAME render SOURCES blend.cc deterministic-math.cc gradient.cc paint.cc shadow.cc shape.cc validate.cc DEPENDS nacar::base-error)
if(NOT MSVC)
  target_compile_options(nacar_render PRIVATE -ffp-contract=off)
endif()
