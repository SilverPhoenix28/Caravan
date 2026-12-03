# Compiler settings shared by every port target.
#
# `rodecomp_port_options` is an INTERFACE target: link it to get C++20, the
# RODECOMP_PORT define and the warning set. Port code is UTF-8 on every
# compiler. Source/ translation units added in phase 2 get their own
# execution-charset handling (CP949), see docs/NOTES.md.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
  # Release builds link the DLL CRT like the original client does.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()

add_library(rodecomp_port_options INTERFACE)
target_compile_features(rodecomp_port_options INTERFACE cxx_std_20)
target_compile_definitions(rodecomp_port_options INTERFACE
  RODECOMP_PORT=1
  $<$<PLATFORM_ID:Windows>:NOMINMAX>
  $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN>
  $<$<PLATFORM_ID:Windows>:_CRT_SECURE_NO_WARNINGS>
)

if(MSVC)
  target_compile_options(rodecomp_port_options INTERFACE
    /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /EHsc
  )
else()
  # -fsigned-char: port code shares the client's structures and text, whose
  # `char` is signed (MSVC); Linux on arm64 makes it unsigned by default.
  target_compile_options(rodecomp_port_options INTERFACE
    -Wall -Wextra -Wno-missing-field-initializers -fsigned-char
  )
endif()

# AddressSanitizer for every target (client units included), for hunting
# memory errors in the decompiled code on 64-bit. Use a separate build tree.
# MSVC: run with the ASan runtime DLL of the toolset on PATH.
option(RODECOMP_PORT_ASAN "Build with AddressSanitizer" OFF)
if(RODECOMP_PORT_ASAN)
  if(MSVC)
    add_compile_options(/fsanitize=address)
    add_link_options(/INCREMENTAL:NO)
  else()
    # Recoverable, so known original bugs (docs/NOTES.md) can be logged and skipped
    # with ASAN_OPTIONS=halt_on_error=0.
    add_compile_options(-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address -fsanitize-recover=address)
  endif()
endif()

# ThreadSanitizer, for data races between the client's threads (resource
# loader, timers, audio) that x86's strong memory model hides and arm64 may
# not. GCC / Clang only; use a separate build tree, and not with ASan.
option(RODECOMP_PORT_TSAN "Build with ThreadSanitizer" OFF)
if(RODECOMP_PORT_TSAN)
  if(MSVC)
    message(FATAL_ERROR "RODECOMP_PORT_TSAN: ThreadSanitizer needs GCC or Clang")
  endif()
  if(RODECOMP_PORT_ASAN)
    message(FATAL_ERROR "RODECOMP_PORT_TSAN and RODECOMP_PORT_ASAN cannot be combined")
  endif()
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()
