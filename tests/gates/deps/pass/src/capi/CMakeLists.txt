add_library(nacar_runtime SHARED app.cc)
add_library(nacar::runtime ALIAS nacar_runtime)
target_link_libraries(nacar_runtime PUBLIC nacar::scene)
