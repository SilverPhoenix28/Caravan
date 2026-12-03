# Third-party dependencies of the port, pinned by release and SHA-256.
#
# Phase 1 needs SDL3, Vulkan-Headers and volk; phase 3 adds stb_image; phase 7 adds
# miniaudio. VulkanMemoryAllocator, glslang and FreeType arrive with the phases that use them.
#
# Bumping a version: change the tag and the hash together. Compute the hash with
# `curl -sL <url> | sha256sum`.

include(FetchContent)

set(_port_find_args "")
if(RODECOMP_PORT_SYSTEM_DEPS)
  set(_port_find_args FIND_PACKAGE_ARGS CONFIG)
endif()

# --- Vulkan-Headers ---------------------------------------------------------
# Provides Vulkan::Headers. No Vulkan SDK is needed to build: the loader is
# opened at run time by volk / SDL.
FetchContent_Declare(VulkanHeaders
  URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz
  URL_HASH SHA256=4a078be12bef21cfebc09d878b77a63cff9d68f899254a0b00d0e37ef73e7f7e
  ${_port_find_args}
)

# --- volk (meta-loader) -----------------------------------------------------
# Built here as a static library from volk.c. SOURCE_SUBDIR points at a folder
# without a CMakeLists.txt so FetchContent only downloads it.
FetchContent_Declare(volk
  URL https://github.com/zeux/volk/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz
  URL_HASH SHA256=1547d8d74395d4048fb3f4a6313da56db626e89b55db238d0d7e8944c8a645f3
  SOURCE_SUBDIR do-not-add-subdirectory
)

# --- SDL3 -------------------------------------------------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
  URL_HASH SHA256=57f2e10625fcc9190e3393d1c28dc9162e86c72414c50fff679d3e3c3519c349
  ${_port_find_args}
)

# --- stb (stb_image) ---------------------------------------------------------
# Decodes JPEG for the port's ijl15 replacement (Port/media). stb has no
# release tags: pinned to a commit. Header-only, so nothing is added.
FetchContent_Declare(stb
  URL https://github.com/nothings/stb/archive/6b5799bae8a1fe3792691ef4b72ae26434c3e799.tar.gz
  URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9
  SOURCE_SUBDIR do-not-add-subdirectory
)

# --- miniaudio ----------------------------------------------------------------
# Audio output and the WAV / MP3 decoders (Port/audio). Public domain or MIT-0.
# Built here as a static library from miniaudio.c (Port/audio/CMakeLists.txt);
# its own CMake project is not used.
FetchContent_Declare(miniaudio
  URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
  URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
  SOURCE_SUBDIR do-not-add-subdirectory
)

# --- sse2neon (arm64 only) ------------------------------------------------------
# The SSE intrinsics of Source/ on NEON (compat/arm64). Header-only, MIT.
# Decided by the target, not the build machine: CMAKE_SYSTEM_PROCESSOR is the
# host's when not cross-compiling, so an x86_64 macOS build on Apple Silicon
# would see "arm64". Apple: CMAKE_OSX_ARCHITECTURES (one architecture; a
# universal build needs Homebrew libraries for both, see docs/NOTES.md);
# MSVC: the compiler's target; elsewhere: the processor.
set(_port_arm64_deps "")
set(_port_target_arch "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  list(LENGTH CMAKE_OSX_ARCHITECTURES _port_arch_count)
  if(_port_arch_count GREATER 1)
    message(FATAL_ERROR "CMAKE_OSX_ARCHITECTURES='${CMAKE_OSX_ARCHITECTURES}': build one architecture per tree "
                        "(macos-clang for arm64, macos-clang-x64 for x86_64)")
  endif()
  set(_port_target_arch "${CMAKE_OSX_ARCHITECTURES}")
elseif(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
  set(_port_target_arch "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
endif()
if(_port_target_arch MATCHES "^(arm64|aarch64|ARM64)$")
  set(RODECOMP_PORT_ARM64 ON)
  FetchContent_Declare(sse2neon
    URL https://github.com/DLTcollab/sse2neon/archive/refs/tags/v1.8.0.tar.gz
    URL_HASH SHA256=e251746e3b761f3f0de1ad462b1efe53532341b6b0498d394765fceb85ce8a46
    SOURCE_SUBDIR do-not-add-subdirectory
  )
  list(APPEND _port_arm64_deps sse2neon)
else()
  set(RODECOMP_PORT_ARM64 OFF)
endif()
message(STATUS "Port: target architecture ${_port_target_arch} (NEON stand-ins for SSE: ${RODECOMP_PORT_ARM64})")

FetchContent_MakeAvailable(VulkanHeaders volk SDL3 stb miniaudio ${_port_arm64_deps})

if(NOT TARGET Vulkan::Headers)
  message(FATAL_ERROR "Vulkan::Headers target not found")
endif()

add_library(port_volk STATIC "${volk_SOURCE_DIR}/volk.c")
add_library(port::volk ALIAS port_volk)
target_include_directories(port_volk SYSTEM PUBLIC "${volk_SOURCE_DIR}")
target_compile_definitions(port_volk PUBLIC VK_NO_PROTOTYPES)
target_link_libraries(port_volk PUBLIC Vulkan::Headers ${CMAKE_DL_LIBS})

# arm64: <emmintrin.h> & co. resolve to compat/arm64 (sse2neon) for the
# client units; linked by rodecomp_client_compile_settings.
add_library(port_arm64_intrinsics INTERFACE)
if(RODECOMP_PORT_ARM64)
  target_include_directories(port_arm64_intrinsics INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}/../compat/arm64")
  target_include_directories(port_arm64_intrinsics SYSTEM INTERFACE "${sse2neon_SOURCE_DIR}")
endif()

add_library(port_stb INTERFACE)
add_library(port::stb ALIAS port_stb)
target_include_directories(port_stb SYSTEM INTERFACE "${stb_SOURCE_DIR}")
