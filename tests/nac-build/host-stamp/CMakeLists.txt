cmake_minimum_required(VERSION 3.28)

project(nacar-host-stamp VERSION ${NACAR_PROBE_VERSION} LANGUAGES CXX)

set(NACAR_FINGERPRINT_ROOT "${NACAR_SOURCE_TREE}")
include(${NACAR_CMAKE_DIR}/nacar-embed.cmake)
include(${NACAR_CMAKE_DIR}/nacar-fingerprint.cmake)
include(${NACAR_CMAKE_DIR}/nacar-nac.cmake)

add_library(nacar-host-stamp-probe STATIC ${CMAKE_CURRENT_SOURCE_DIR}/../invalid/probe.cc)
nacar_compile_nac(TARGET nacar-host-stamp-probe NAME stampProbe NAMESPACE nacar::test::stamp SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../sources/card.nac)
