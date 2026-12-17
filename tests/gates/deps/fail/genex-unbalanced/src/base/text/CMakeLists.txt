nacar_module(NAME base-text SOURCES utf8.cc DEPENDS nacar::base-error $<$<BOOL:1>:nacar::base-error)
