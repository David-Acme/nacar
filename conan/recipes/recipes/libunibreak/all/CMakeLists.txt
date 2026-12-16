cmake_minimum_required(VERSION 3.16)
project(libunibreak C)

set(LIBUNIBREAK_SOURCES
  src/unibreakbase.c
  src/unibreakdef.c
  src/linebreak.c
  src/linebreakdata.c
  src/linebreakdef.c
  src/eastasianwidthdef.c
  src/emojidef.c
  src/graphemebreak.c
  src/wordbreak.c
)

set(LIBUNIBREAK_HEADERS
  src/unibreakbase.h
  src/unibreakdef.h
  src/linebreak.h
  src/graphemebreak.h
  src/wordbreak.h
)

add_library(unibreak STATIC ${LIBUNIBREAK_SOURCES})
target_include_directories(unibreak PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(unibreak PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  PUBLIC_HEADER "${LIBUNIBREAK_HEADERS}"
)

install(TARGETS unibreak ARCHIVE DESTINATION lib PUBLIC_HEADER DESTINATION include)
