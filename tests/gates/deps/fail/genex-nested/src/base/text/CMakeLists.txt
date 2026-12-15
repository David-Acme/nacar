nacar_module(NAME base-text SOURCES utf8.cc DEPENDS $<$<PLATFORM_ID:Linux>:$<$<CONFIG:Debug>:nacar::layout>>)
