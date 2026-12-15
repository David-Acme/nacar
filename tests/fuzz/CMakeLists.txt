nacar_fuzz_target(NAME base-text-utf8 SOURCES base-text-utf8-fuzz.cc DEPENDS nacar::base-text)
nacar_fuzz_target(NAME base-time-tzif SOURCES base-time-tzif-fuzz.cc DEPENDS nacar::base-time)
nacar_fuzz_target(NAME base-time-packed-tzdata SOURCES base-time-packed-tzdata-fuzz.cc DEPENDS nacar::base-time)
nacar_fuzz_target(NAME base-time-posix-tz SOURCES base-time-posix-tz-fuzz.cc DEPENDS nacar::base-time)
