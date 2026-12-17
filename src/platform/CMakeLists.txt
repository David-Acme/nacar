nacar_find_sdl3()
nacar_module(NAME platform SOURCES platform.cc events.cc clipboard.cc DEPENDS nacar::base-error nacar::base-text nacar-sdl3)
