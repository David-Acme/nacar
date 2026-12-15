include(${NACAR_TZDATA_DIR}/pin.cmake)

file(MAKE_DIRECTORY ${NACAR_TZDATA_WORK})
set(NACAR_TZDATA_TARBALL ${NACAR_TZDATA_WORK}/tzdata-${NACAR_TZDATA_VERSION}.tar.gz)
file(DOWNLOAD ${NACAR_TZDATA_URL} ${NACAR_TZDATA_TARBALL}
  EXPECTED_HASH SHA256=${NACAR_TZDATA_SHA256} TLS_VERIFY ON STATUS NACAR_DOWNLOAD_STATUS)
list(GET NACAR_DOWNLOAD_STATUS 0 NACAR_DOWNLOAD_CODE)
if(NOT NACAR_DOWNLOAD_CODE EQUAL 0)
  message(FATAL_ERROR "tzdata download or SHA256 check failed: ${NACAR_DOWNLOAD_STATUS}")
endif()

set(NACAR_TZDATA_SOURCE_TREE ${NACAR_TZDATA_WORK}/source)
set(NACAR_TZDATA_ZONEINFO ${NACAR_TZDATA_WORK}/zoneinfo)
execute_process(COMMAND ${CMAKE_COMMAND} -E rm -rf ${NACAR_TZDATA_SOURCE_TREE} ${NACAR_TZDATA_ZONEINFO})
file(MAKE_DIRECTORY ${NACAR_TZDATA_SOURCE_TREE})
execute_process(COMMAND ${CMAKE_COMMAND} -E tar xzf ${NACAR_TZDATA_TARBALL}
  WORKING_DIRECTORY ${NACAR_TZDATA_SOURCE_TREE} RESULT_VARIABLE NACAR_TAR_RESULT)
if(NOT NACAR_TAR_RESULT EQUAL 0)
  message(FATAL_ERROR "cannot extract ${NACAR_TZDATA_TARBALL}")
endif()

execute_process(COMMAND ${NACAR_ZIC} -b slim -d ${NACAR_TZDATA_ZONEINFO}
    africa antarctica asia australasia europe northamerica southamerica etcetera factory backward
  WORKING_DIRECTORY ${NACAR_TZDATA_SOURCE_TREE} RESULT_VARIABLE NACAR_ZIC_RESULT)
if(NOT NACAR_ZIC_RESULT EQUAL 0)
  message(FATAL_ERROR "zic failed with ${NACAR_ZIC_RESULT}")
endif()

execute_process(COMMAND ${NACAR_TZPACK} ${NACAR_TZDATA_ZONEINFO} ${NACAR_TZDATA_VERSION} ${NACAR_TZDATA_DIR}/bundle.bin
  RESULT_VARIABLE NACAR_PACK_RESULT)
if(NOT NACAR_PACK_RESULT EQUAL 0)
  message(FATAL_ERROR "nacar-tzpack failed with ${NACAR_PACK_RESULT}")
endif()

set(NACAR_CLDR_XML ${NACAR_TZDATA_WORK}/windowsZones.xml)
file(DOWNLOAD ${NACAR_CLDR_URL} ${NACAR_CLDR_XML}
  EXPECTED_HASH SHA256=${NACAR_CLDR_SHA256} TLS_VERIFY ON STATUS NACAR_CLDR_STATUS)
list(GET NACAR_CLDR_STATUS 0 NACAR_CLDR_CODE)
if(NOT NACAR_CLDR_CODE EQUAL 0)
  message(FATAL_ERROR "CLDR download or SHA256 check failed: ${NACAR_CLDR_STATUS}")
endif()
file(READ ${NACAR_CLDR_XML} NACAR_CLDR_TEXT)
string(REGEX MATCHALL "<mapZone other=\"[^\"]*\" territory=\"001\" type=\"[^\"]*\"" NACAR_CLDR_MATCHES "${NACAR_CLDR_TEXT}")
set(NACAR_WINDOWS_ENTRIES)
foreach(NACAR_CLDR_MATCH IN LISTS NACAR_CLDR_MATCHES)
  string(REGEX REPLACE "<mapZone other=\"([^\"]*)\".* type=\"([^\" ]*)\"" "    {.windowsName = \"\\1\", .ianaName = \"\\2\"},\n" NACAR_WINDOWS_ENTRY "${NACAR_CLDR_MATCH}")
  string(APPEND NACAR_WINDOWS_ENTRIES "${NACAR_WINDOWS_ENTRY}")
endforeach()
file(WRITE ${NACAR_TZDATA_DIR}/windows-zones.hxx "#pragma once

#include <array>
#include <string_view>

namespace nacar::tz_detail
{
struct WindowsZone
{
  std::string_view windowsName;
  std::string_view ianaName;
};

inline constexpr auto WINDOWS_ZONES = std::to_array<WindowsZone>({
${NACAR_WINDOWS_ENTRIES}});
}
")
if(NACAR_CLANG_FORMAT)
  execute_process(COMMAND ${NACAR_CLANG_FORMAT} -i ${NACAR_TZDATA_DIR}/windows-zones.hxx)
endif()
message(STATUS "nacar-tzdata-update: IANA ${NACAR_TZDATA_VERSION}, CLDR windowsZones from ${NACAR_CLDR_URL}")
