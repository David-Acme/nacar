nacar_module(NAME frame SOURCES display-list-builder.cc repaint-rects.cc frame-paint.cc text-store.cc DEPENDS nacar::scene nacar::render nacar::base-error nacar::layout nacar::text nacar::text-fonts nacar::text-paragraph nacar::render-atlas)
if(NOT MSVC)
  target_compile_options(nacar_frame PRIVATE -ffp-contract=off)
endif()
