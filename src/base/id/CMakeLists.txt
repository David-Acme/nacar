nacar_platform_source(NACAR_SECURE_RANDOM_SOURCE secure-random)

nacar_module(NAME base-id SOURCES uuid7.cc secure-random.cc ${NACAR_SECURE_RANDOM_SOURCE} DEPENDS nacar::base-error nacar::base-time)

if(NACAR_PLATFORM STREQUAL "windows")
  target_link_libraries(nacar_base_id PRIVATE bcrypt)
endif()
