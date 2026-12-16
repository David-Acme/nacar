nacar_embed_plurals(NACAR_PLURALS_BUNDLE_SOURCE)
nacar_module(NAME base-locale-plurals SOURCES ${NACAR_PLURALS_BUNDLE_SOURCE})
nacar_platform_source(NACAR_LOCALE_PLATFORM_SOURCE locale)
nacar_module(NAME base-locale SOURCES locale-icu.cc locale-invariant.cc locale-tag.cc locale.cc plural.cc plural-operands.cc plural-table.cc ${NACAR_LOCALE_PLATFORM_SOURCE} DEPENDS nacar::base-error nacar::base-locale-plurals nacar::base-money nacar::base-time)
