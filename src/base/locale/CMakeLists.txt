nacar_embed_plurals(NACAR_PLURALS_BUNDLE_SOURCE)
nacar_module(NAME base-locale-plurals SOURCES ${NACAR_PLURALS_BUNDLE_SOURCE})
nacar_module(NAME base-locale SOURCES locale-tag.cc plural.cc plural-operands.cc plural-table.cc DEPENDS nacar::base-error nacar::base-locale-plurals)
