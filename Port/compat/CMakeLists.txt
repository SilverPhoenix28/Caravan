# Implementations behind the compat shims, linked into caravan. Headers in this
# folder are found through the client target's include path.
#   XtimeTicks.cpp     _Xtime_get_ticks for the redirected MSVC chrono internals
#   crypto/            MD5, RC4, AES for the Linux CryptoAPI / BCrypt shims
#   ../net/            redirect of the official server names (ServerRedirect),
#                      the HTTP client behind the libcurl stand-in (HttpClient)
#   registry/          the port's store for the client's registry settings
add_library(port_compat STATIC
  XtimeTicks.cpp
  crypto/PortCrypto.cpp
  crypto/PortCrypto.h
  ../net/HttpClient.cpp
  ../net/HttpClient.h
  ../net/ServerRedirect.cpp
  ../net/ServerRedirect.h
  registry/PortRegistry.cpp
  registry/PortRegistry.h
)
add_library(port::compat ALIAS port_compat)
target_link_libraries(port_compat PUBLIC rodecomp_port_options port::platform)
if(WIN32)
  target_link_libraries(port_compat PUBLIC ws2_32)
endif()

# Linux: the Win32 API the client calls, on POSIX and SDL3 (linux/impl/). An
# OBJECT library so every file is linked into caravan: HostPathInterpose.c
# replaces libc functions, which an archive member would only do by accident.
if(NOT WIN32)
  add_library(port_win32_linux OBJECT
    linux/impl/Advapi32.cpp
    linux/impl/Gdi32.cpp
    linux/impl/Gdi32Internal.h
    linux/impl/GdiText.cpp
    linux/impl/HostPath.cpp
    $<$<NOT:$<PLATFORM_ID:Darwin>>:${CMAKE_CURRENT_SOURCE_DIR}/linux/impl/HostPathInterpose.c>
    linux/impl/Kernel32Files.cpp
    linux/impl/Kernel32Sync.cpp
    linux/impl/Kernel32System.cpp
    linux/impl/Misc.cpp
    linux/impl/Text.cpp
    linux/impl/User32.cpp
    linux/impl/Win32Internal.h
  )
  target_include_directories(port_win32_linux PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/linux"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${rodecomp_port_SOURCE_DIR}"
  )
  # Same MSVC-compatibility prelude as Source/'s units, so the shims see the
  # declarations (msvc/MsvcCrt.h) they implement exactly as the client does.
  target_compile_options(port_win32_linux PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/PortPrelude.h>")
  # Text (GdiText.cpp): FreeType and fontconfig from the system, like every
  # other Linux program (fontconfig needs the system's font configuration).
  find_package(Freetype REQUIRED)
  find_package(Fontconfig REQUIRED)
  target_link_libraries(port_win32_linux PUBLIC rodecomp_port_options port::platform SDL3::SDL3 Freetype::Freetype Fontconfig::Fontconfig
                                                ${CMAKE_DL_LIBS})
  if(APPLE)
    # glibc has iconv built in (Text.cpp); Darwin ships it as libiconv.
    target_link_libraries(port_win32_linux PUBLIC iconv)
  endif()

  # macOS: libcaravan_launch.dylib, the code that must run before the
  # executable's own:
  #   - the libc interposers (HostPathInterpose.c) only reach other images
  #     (libc++'s fstream) from a dylib loaded at launch, not from the
  #     executable. They call back into the executable for the translation,
  #     bound at run time (-U);
  #   - the data folder switch (app/DataFolder.cpp) must precede the client's
  #     global constructors. Mach-O ignores init_priority and runs the
  #     executable's initializers in link order (client objects first), but
  #     runs every dylib's initializers before the executable's.
  # It sits next to caravan (@rpath = @executable_path).
  if(APPLE)
    add_library(port_launch SHARED
      linux/impl/HostPathInterpose.c
      ../app/DataFolder.cpp
      ../app/DataFolder.h)
    set_target_properties(port_launch PROPERTIES
      OUTPUT_NAME caravan_launch
      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
      INSTALL_NAME_DIR "@rpath"
      C_VISIBILITY_PRESET hidden)
    target_include_directories(port_launch PRIVATE "${rodecomp_port_SOURCE_DIR}")
    target_compile_features(port_launch PRIVATE cxx_std_20)
    target_link_options(port_launch PRIVATE "LINKER:-U,_rodecomp_port_host_path")
    target_link_libraries(port_win32_linux PUBLIC port_launch)
  endif()
endif()
