nacar_platform_source(NACAR_TZ_SOURCE tz-source)
nacar_embed_tzdata(NACAR_TZDATA_BUNDLE_SOURCE)
nacar_module(NAME base-time SOURCES chrono-time-zone.cc civil-date.cc civil-time.cc fixed-zone.cc instant.cc packed-tzdata.cc posix-tz.cc system-clock.cc time-zone.cc tz-source.cc tz-source-bundled.cc ${NACAR_TZ_SOURCE} ${NACAR_TZDATA_BUNDLE_SOURCE} tzif.cc zone-fields.cc DEPENDS nacar::base-error fmt::fmt)
target_include_directories(nacar_base_time PRIVATE ${NACAR_TZDATA_GENERATED})
