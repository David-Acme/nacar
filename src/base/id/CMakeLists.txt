if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(NACAR_SECURE_RANDOM_SOURCE secure-random-linux.cc)
else()
  message(FATAL_ERROR "nacar base-id has no secure random source for ${CMAKE_SYSTEM_NAME}")
endif()

nacar_module(NAME base-id SOURCES uuid7.cc secure-random.cc ${NACAR_SECURE_RANDOM_SOURCE} DEPENDS nacar::base-error nacar::base-time)
