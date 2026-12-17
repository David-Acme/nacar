nacar_module(NAME compiler-emit SOURCES emit.cc emit-expressions.cc emit-names.cc DEPENDS nacar::compiler-check nacar::compiler-syntax nacar::runtime-vm nacar::runtime-catalog nacar::base-error)
