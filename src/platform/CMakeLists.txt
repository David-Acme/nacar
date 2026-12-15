find_package(SDL3 REQUIRED)
nacar_module(NAME platform SOURCES platform.cc events.cc clipboard.cc DEPENDS nacar::base-error nacar::base-text SDL3::SDL3)
