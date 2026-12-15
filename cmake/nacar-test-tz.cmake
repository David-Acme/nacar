set(NACAR_TEST_TZ "" CACHE STRING "Time zone for every registered test: empty (inherit), a zone name, or random")
set(NACAR_TEST_TZ_SEED "" CACHE STRING "Seed that picks the zone when NACAR_TEST_TZ is random")

if(NOT "${NACAR_TEST_TZ}" MATCHES "^(|random|[A-Za-z0-9_+:,<>./-]+)$")
  message(FATAL_ERROR "NACAR_TEST_TZ must be empty, random or a time zone name")
endif()

set(NACAR_TEST_TZ_ZONES
  UTC
  Pacific/Kiritimati
  Pacific/Pago_Pago
  Asia/Kathmandu
  America/St_Johns
  Australia/Lord_Howe
  Europe/Dublin
  Africa/Casablanca
  America/Santiago
  Antarctica/Troll
  America/New_York
  Asia/Kolkata)

if("${NACAR_TEST_TZ}" STREQUAL "random")
  if("${NACAR_TEST_TZ_SEED}" STREQUAL "")
    string(TIMESTAMP NACAR_TEST_TZ_NOW "%Y%m%d%H%M%S" UTC)
    set(NACAR_TEST_TZ_SEED "${NACAR_TEST_TZ_NOW}" CACHE STRING "Seed that picks the zone when NACAR_TEST_TZ is random" FORCE)
  endif()
  string(MD5 NACAR_TEST_TZ_HASH "${NACAR_TEST_TZ_SEED}")
  string(SUBSTRING "${NACAR_TEST_TZ_HASH}" 0 8 NACAR_TEST_TZ_HEX)
  list(LENGTH NACAR_TEST_TZ_ZONES NACAR_TEST_TZ_COUNT)
  math(EXPR NACAR_TEST_TZ_INDEX "0x${NACAR_TEST_TZ_HEX} % ${NACAR_TEST_TZ_COUNT}")
  list(GET NACAR_TEST_TZ_ZONES ${NACAR_TEST_TZ_INDEX} NACAR_TEST_TZ_VALUE)
  message(STATUS "Test time zone: ${NACAR_TEST_TZ_VALUE} (NACAR_TEST_TZ=random, NACAR_TEST_TZ_SEED=${NACAR_TEST_TZ_SEED})")
elseif("${NACAR_TEST_TZ}" STREQUAL "")
  set(NACAR_TEST_TZ_VALUE "")
  message(STATUS "Test time zone: inherited from the environment")
else()
  set(NACAR_TEST_TZ_VALUE "${NACAR_TEST_TZ}")
  message(STATUS "Test time zone: ${NACAR_TEST_TZ_VALUE} (NACAR_TEST_TZ)")
endif()

set(NACAR_TEST_TZ_STAMP ${PROJECT_BINARY_DIR}/generated/test-tz.txt)
file(CONFIGURE OUTPUT ${NACAR_TEST_TZ_STAMP} CONTENT "${NACAR_TEST_TZ_VALUE}\n")
if("${NACAR_TEST_TZ_VALUE}" STREQUAL "")
  set(NACAR_TEST_TZ_PROPERTIES "")
else()
  set(NACAR_TEST_TZ_PROPERTIES ENVIRONMENT "TZ=${NACAR_TEST_TZ_VALUE}")
endif()

function(nacar_test_time_zone_defaults DIRECTORY_PATH)
  if("${NACAR_TEST_TZ_VALUE}" STREQUAL "")
    return()
  endif()
  get_property(NACAR_TZ_TESTS DIRECTORY "${DIRECTORY_PATH}" PROPERTY TESTS)
  foreach(NACAR_TZ_TEST IN LISTS NACAR_TZ_TESTS)
    get_test_property(${NACAR_TZ_TEST} ENVIRONMENT DIRECTORY "${DIRECTORY_PATH}" NACAR_TZ_ENVIRONMENT)
    if("${NACAR_TZ_ENVIRONMENT}" STREQUAL "NOTFOUND")
      set(NACAR_TZ_ENVIRONMENT "")
    endif()
    if(NOT "${NACAR_TZ_ENVIRONMENT}" MATCHES "(^|;)TZ=")
      list(APPEND NACAR_TZ_ENVIRONMENT "TZ=${NACAR_TEST_TZ_VALUE}")
      set_tests_properties(${NACAR_TZ_TEST} DIRECTORY "${DIRECTORY_PATH}"
        PROPERTIES ENVIRONMENT "${NACAR_TZ_ENVIRONMENT}")
    endif()
  endforeach()
  get_property(NACAR_TZ_SUBDIRECTORIES DIRECTORY "${DIRECTORY_PATH}" PROPERTY SUBDIRECTORIES)
  foreach(NACAR_TZ_SUBDIRECTORY IN LISTS NACAR_TZ_SUBDIRECTORIES)
    nacar_test_time_zone_defaults("${NACAR_TZ_SUBDIRECTORY}")
  endforeach()
endfunction()
