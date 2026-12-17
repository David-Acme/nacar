nacar_module(NAME app SOURCES frame-loop.cc frame-snapshot.cc render-worker.cc DEPENDS nacar::platform nacar::frame nacar::render nacar::scene nacar::base-memory nacar::base-error Threads::Threads)
