configure_file(log-config.hxx.in ${CMAKE_CURRENT_BINARY_DIR}/generated/nacar/base/log/log-config.hxx @ONLY)
nacar_module(NAME base-log SOURCES log.cc capture-sink.cc DEPENDS nacar::base-time fmt::fmt)
target_include_directories(nacar_base_log PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)
