nacar_module(NAME base-json SOURCES parse.cc value.cc writer.cc DEPENDS nacar::base-error nacar::base-text nacar::base-validate yyjson::yyjson)
