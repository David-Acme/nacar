find_package(SDL3 REQUIRED)
find_program(NACAR_SLANGC NAMES slangc REQUIRED)
find_program(NACAR_SPIRV_VAL NAMES spirv-val)

set(NACAR_GPU_SPIRV_DIR ${PROJECT_BINARY_DIR}/generated/shaders)
set(NACAR_GPU_RECT_SPIRV ${NACAR_GPU_SPIRV_DIR}/rect.spv)

set(NACAR_GPU_VALIDATE)
if(NACAR_SPIRV_VAL)
  set(NACAR_GPU_VALIDATE COMMAND ${NACAR_SPIRV_VAL} --target-env vulkan1.0 ${NACAR_GPU_RECT_SPIRV})
endif()

add_custom_command(
  OUTPUT ${NACAR_GPU_RECT_SPIRV}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SPIRV_DIR}
  COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rect.slang
    -target spirv -profile spirv_1_0 -entry vertexMain -entry fragmentMain
    -o ${NACAR_GPU_RECT_SPIRV}
  ${NACAR_GPU_VALIDATE}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rect.slang
  VERBATIM)

nacar_module(NAME gpu SOURCES device.cc DEPENDS nacar::base-error nacar::base-memory SDL3::SDL3)
nacar_embed_files(TARGET nacar_gpu NAME gpuShaders FILES ${NACAR_GPU_RECT_SPIRV})
