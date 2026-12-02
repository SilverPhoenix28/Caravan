# Implementations behind the compat shims, linked into ragexe. Headers in this
# folder are found through the client target's include path.
#   XtimeTicks.cpp     _Xtime_get_ticks for the redirected MSVC chrono internals
#   crypto/            MD5, RC4, AES for the Linux CryptoAPI / BCrypt shims
#   ../net/            redirect of the official server names (ServerRedirect)
#   registry/          the port's store for the client's registry settings
add_library(port_compat STATIC
  XtimeTicks.cpp
  crypto/PortCrypto.cpp
  crypto/PortCrypto.h
  ../net/ServerRedirect.cpp
  ../net/ServerRedirect.h
  registry/PortRegistry.cpp
  registry/PortRegistry.h
)
add_library(port::compat ALIAS port_compat)
target_link_libraries(port_compat PUBLIC rodecomp_port_options port::platform)

# Linux: the Win32 API the client calls, on POSIX and SDL3 (linux/impl/). An
# OBJECT library so every file is linked into ragexe: HostPathInterpose.c
# replaces libc functions, which an archive member would only do by accident.
if(NOT WIN32)
  add_library(port_win32_linux OBJECT
    linux/impl/Advapi32.cpp
    linux/impl/Gdi32.cpp
    linux/impl/Gdi32Internal.h
    linux/impl/GdiText.cpp
    linux/impl/HostPath.cpp
    linux/impl/HostPathInterpose.c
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
endif()
