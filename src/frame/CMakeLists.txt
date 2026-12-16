nacar_module(NAME frame SOURCES display-list-builder.cc repaint-rects.cc frame-paint.cc DEPENDS nacar::scene nacar::render nacar::base-error nacar::layout)
if(NOT MSVC)
  target_compile_options(nacar_frame PRIVATE -ffp-contract=off)
endif()
