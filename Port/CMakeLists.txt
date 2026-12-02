# Portable build of the rodecomp client (Windows x64 + Linux x86_64, Vulkan).
#
# Phase 1 (skeleton): an SDL3 window that a Vulkan swapchain clears to a colour.
# Later phases add Source/ translation units (see docs/NOTES.md / docs/STATUS.md).
cmake_minimum_required(VERSION 3.25)

# Configurable on its own (`cmake -S Port`) or through the root CMakeLists.txt.
project(rodecomp_port LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "The rodecomp port targets 64-bit platforms only. "
                      "Use scripts/exe/build_exe.py for the matching x86 build.")
endif()

option(RODECOMP_PORT_BUILD_TESTS "Build the port's unit and smoke tests" ON)
option(RODECOMP_PORT_SYSTEM_DEPS "Try find_package() for SDL3 / Vulkan-Headers before downloading them" OFF)
option(RODECOMP_PORT_BUILD_CLIENT "Compile the decompiled client sources (Source/, ThirdParty/)" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PortCompilerOptions)
include(PortDependencies)
include(CaravanFeatures)

add_subdirectory(compat)
add_subdirectory(platform)
add_subdirectory(render/vulkan)
add_subdirectory(render/d3d9)
add_subdirectory(media/granny)
add_subdirectory(audio)
add_subdirectory(app)

if(RODECOMP_PORT_BUILD_CLIENT)
  add_subdirectory(client)
endif()

if(RODECOMP_PORT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
