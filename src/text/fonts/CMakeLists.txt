nacar_platform_source(NACAR_FONTS_PLATFORM_SOURCE fonts)
nacar_module(NAME text-fonts SOURCES font-discovery.cc ${NACAR_FONTS_PLATFORM_SOURCE} DEPENDS nacar::base-error nacar::base-text)
