cmake_minimum_required(VERSION 3.15)
project(EffekseerRendererSDLGPU)

# Renderer for SDL3's GPU API. Depends only on SDL3 (SDL3::SDL3 or SDL3::SDL3-static)
# and Effekseer. The shaders in EffekseerRendererSDLGPU/ShaderHeader are generated from the
# DX11 HLSL by EffekseerRendererSDLGPU/compile.py (dxc + spirv-cross), not at build time.

file(GLOB_RECURSE LOCAL_HEADERS_SDLGPU *.h)
file(GLOB_RECURSE LOCAL_SOURCES_SDLGPU *.cpp)

filterfolder("${LOCAL_HEADERS_SDLGPU}")
filterfolder("${LOCAL_SOURCES_SDLGPU}")

set(LOCAL_SOURCES ${LOCAL_HEADERS_SDLGPU} ${LOCAL_SOURCES_SDLGPU})

set(PublicHeaders
    EffekseerRendererSDLGPU.h
    EffekseerRendererSDLGPU/EffekseerRendererSDLGPU.Base.Pre.h
    EffekseerRendererSDLGPU/EffekseerRendererSDLGPU.Renderer.h)

if(NOT TARGET SDL3::SDL3 AND NOT TARGET SDL3::SDL3-static)
  find_package(SDL3 REQUIRED CONFIG)
endif()

add_library(${PROJECT_NAME} STATIC ${LOCAL_SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE ${EFK_THIRDPARTY_INCLUDES})
set_target_properties(${PROJECT_NAME} PROPERTIES PUBLIC_HEADER
                                                 "${PublicHeaders}")
target_link_libraries(${PROJECT_NAME} PUBLIC Effekseer EffekseerRendererCommon)
if(TARGET SDL3::SDL3)
  target_link_libraries(${PROJECT_NAME} PUBLIC SDL3::SDL3)
else()
  target_link_libraries(${PROJECT_NAME} PUBLIC SDL3::SDL3-static)
endif()

target_include_directories(
  ${PROJECT_NAME} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
                         $<INSTALL_INTERFACE:include>)

if(CLANG_FORMAT_ENABLED)
  clang_format(${PROJECT_NAME})
endif()

warnerror(${PROJECT_NAME})

foreach(file ${PublicHeaders})
  get_filename_component(dir ${file} DIRECTORY)
  install(FILES ${file} DESTINATION include/${dir})
endforeach()

install(
  TARGETS ${PROJECT_NAME}
  EXPORT ${PROJECT_NAME}-export
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib)

install(
  EXPORT ${PROJECT_NAME}-export
  FILE ${PROJECT_NAME}-config.cmake
  DESTINATION lib/cmake
  EXPORT_LINK_INTERFACE_LIBRARIES)
