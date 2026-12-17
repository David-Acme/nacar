nacar_module(NAME runtime-vm SOURCES program.cc blob.cc verifier.cc interpreter.cc machine.cc loader.cc DEPENDS nacar::base-error nacar::runtime-catalog nacar::runtime-reactive)
