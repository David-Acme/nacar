add_library(nacar_capi SHARED app.cc)
add_library(nacar::capi ALIAS nacar_capi)
target_link_libraries(nacar_capi PUBLIC nacar::scene)
