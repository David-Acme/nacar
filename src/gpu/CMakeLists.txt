nacar_find_sdl3()
find_program(NACAR_SLANGC NAMES slangc REQUIRED)
find_program(NACAR_SPIRV_VAL NAMES spirv-val)

set(NACAR_GPU_SHADER_DIR ${PROJECT_BINARY_DIR}/generated/shaders)
set(NACAR_GPU_SHADER_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/shaders/common.slang
  ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rect.slang
  ${CMAKE_CURRENT_SOURCE_DIR}/shaders/shadow.slang)
set(NACAR_GPU_SHADER_FILES)

if(NOT NACAR_PLATFORM STREQUAL "macos")
  foreach(NACAR_GPU_STEM rect shadow)
    set(NACAR_GPU_SPIRV ${NACAR_GPU_SHADER_DIR}/${NACAR_GPU_STEM}.spv)
    set(NACAR_GPU_SPIRV_VALIDATE)
    if(NACAR_SPIRV_VAL)
      set(NACAR_GPU_SPIRV_VALIDATE COMMAND ${NACAR_SPIRV_VAL} --target-env vulkan1.0 ${NACAR_GPU_SPIRV})
    endif()
    add_custom_command(
      OUTPUT ${NACAR_GPU_SPIRV}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SHADER_DIR}
      COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NACAR_GPU_STEM}.slang
        -target spirv -profile spirv_1_0 -entry vertexMain -entry fragmentMain
        -o ${NACAR_GPU_SPIRV}
      ${NACAR_GPU_SPIRV_VALIDATE}
      DEPENDS ${NACAR_GPU_SHADER_SOURCES}
      VERBATIM)
    list(APPEND NACAR_GPU_SHADER_FILES ${NACAR_GPU_SPIRV})
  endforeach()
endif()

if(NACAR_PLATFORM STREQUAL "windows")
  find_file(NACAR_DXCOMPILER NAMES libdxcompiler.so dxcompiler.dll PATHS ${CMAKE_PROGRAM_PATH} NO_DEFAULT_PATH)
  if(NOT NACAR_DXCOMPILER)
    message(FATAL_ERROR "the DXC compiler library is not on CMAKE_PROGRAM_PATH: the dxc tool requirement is missing")
  endif()
  get_filename_component(NACAR_DXC_DIR ${NACAR_DXCOMPILER} DIRECTORY)
  foreach(NACAR_GPU_STEM rect shadow)
    set(NACAR_GPU_DXIL_VERTEX ${NACAR_GPU_SHADER_DIR}/${NACAR_GPU_STEM}.vertex.dxil)
    set(NACAR_GPU_DXIL_FRAGMENT ${NACAR_GPU_SHADER_DIR}/${NACAR_GPU_STEM}.fragment.dxil)
    add_custom_command(
      OUTPUT ${NACAR_GPU_DXIL_VERTEX}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SHADER_DIR}
      COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NACAR_GPU_STEM}.slang
        -dxc-path ${NACAR_DXC_DIR} -DNACAR_TARGET_D3D12 -DNACAR_STAGE_VERTEX
        -target dxil -profile sm_6_0 -stage vertex -entry vertexMain
        -o ${NACAR_GPU_DXIL_VERTEX}
      DEPENDS ${NACAR_GPU_SHADER_SOURCES}
      VERBATIM)
    add_custom_command(
      OUTPUT ${NACAR_GPU_DXIL_FRAGMENT}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SHADER_DIR}
      COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NACAR_GPU_STEM}.slang
        -dxc-path ${NACAR_DXC_DIR} -DNACAR_TARGET_D3D12 -DNACAR_STAGE_FRAGMENT
        -target dxil -profile sm_6_0 -stage fragment -entry fragmentMain
        -o ${NACAR_GPU_DXIL_FRAGMENT}
      DEPENDS ${NACAR_GPU_SHADER_SOURCES}
      VERBATIM)
    list(APPEND NACAR_GPU_SHADER_FILES ${NACAR_GPU_DXIL_VERTEX} ${NACAR_GPU_DXIL_FRAGMENT})
  endforeach()
endif()

if(NACAR_PLATFORM STREQUAL "macos")
  execute_process(
    COMMAND xcrun --sdk macosx --find metal
    RESULT_VARIABLE NACAR_METAL_FIND_RESULT
    OUTPUT_VARIABLE NACAR_METAL
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT NACAR_METAL_FIND_RESULT EQUAL 0 OR NOT EXISTS "${NACAR_METAL}")
    message(FATAL_ERROR "xcrun cannot find the metal compiler: install Xcode and its Metal Toolchain component")
  endif()
  execute_process(
    COMMAND ${NACAR_METAL} -v
    RESULT_VARIABLE NACAR_METAL_PROBE_RESULT
    OUTPUT_QUIET
    ERROR_VARIABLE NACAR_METAL_PROBE)
  if(NOT NACAR_METAL_PROBE_RESULT EQUAL 0 OR NOT NACAR_METAL_PROBE MATCHES "Apple metal version")
    message(FATAL_ERROR "the metal compiler at ${NACAR_METAL} does not run: ${NACAR_METAL_PROBE}")
  endif()
  get_filename_component(NACAR_METAL_DIR ${NACAR_METAL} DIRECTORY)
  foreach(NACAR_GPU_STEM rect shadow)
    set(NACAR_GPU_METALLIB_VERTEX ${NACAR_GPU_SHADER_DIR}/${NACAR_GPU_STEM}.vertex.metallib)
    set(NACAR_GPU_METALLIB_FRAGMENT ${NACAR_GPU_SHADER_DIR}/${NACAR_GPU_STEM}.fragment.metallib)
    add_custom_command(
      OUTPUT ${NACAR_GPU_METALLIB_VERTEX}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SHADER_DIR}
      COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NACAR_GPU_STEM}.slang
        -metal-path ${NACAR_METAL_DIR} -DNACAR_TARGET_METAL -DNACAR_STAGE_VERTEX
        -target metallib -stage vertex -entry vertexMain
        -o ${NACAR_GPU_METALLIB_VERTEX}
      DEPENDS ${NACAR_GPU_SHADER_SOURCES}
      VERBATIM)
    add_custom_command(
      OUTPUT ${NACAR_GPU_METALLIB_FRAGMENT}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${NACAR_GPU_SHADER_DIR}
      COMMAND ${NACAR_SLANGC} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NACAR_GPU_STEM}.slang
        -metal-path ${NACAR_METAL_DIR} -DNACAR_TARGET_METAL -DNACAR_STAGE_FRAGMENT
        -target metallib -stage fragment -entry fragmentMain
        -o ${NACAR_GPU_METALLIB_FRAGMENT}
      DEPENDS ${NACAR_GPU_SHADER_SOURCES}
      VERBATIM)
    list(APPEND NACAR_GPU_SHADER_FILES ${NACAR_GPU_METALLIB_VERTEX} ${NACAR_GPU_METALLIB_FRAGMENT})
  endforeach()
endif()

if(NACAR_PLATFORM STREQUAL "macos")
  set(NACAR_GPU_HEADLESS_VIDEO_SOURCE headless-video-macos.cc)
else()
  set(NACAR_GPU_HEADLESS_VIDEO_SOURCE headless-video.cc)
endif()

nacar_module(NAME gpu SOURCES device.cc shader-format.cc ${NACAR_GPU_HEADLESS_VIDEO_SOURCE} DEPENDS nacar::base-error nacar::base-memory nacar-sdl3)
nacar_embed_files(TARGET nacar_gpu NAME gpuShaders NAMESPACE nacar::gpu::shaders FILES ${NACAR_GPU_SHADER_FILES})
