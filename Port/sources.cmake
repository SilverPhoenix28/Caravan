# Which translation units of the matching build the port compiles.
#
# The list comes from data/compile.json at configure time, so units the decomp
# server adds on merge are picked up automatically. Per unit we reuse the
# include directories, defines and language (/TP = C++) of its compile shape.
#
# The linkage preludes (Source/Linkage/<unit>.h) are deliberately NOT forced
# in: they only exist to steer template instantiation and inlining so the
# matching build lands on the original bytes, and they name MSVC 14.29 STL
# internals (std::_Swc_base, std::_Rng_from_urng, ...) that newer STLs and
# libstdc++ do not have. C++ units get Port/compat/PortPrelude.h instead.
# Their #include lines are the exception: upstream drops an include from a unit
# when its prelude already has it, so the unit does not compile without them.
# rodecomp_prelude_includes() below copies only those lines.
#
# Everything the port *replaces* is listed in RODECOMP_PORT_EXCLUDED below,
# with the reason. Keep that list explicit: a unit leaves the port build only
# with a written reason and a replacement plan.
#
# Produces:
#   RODECOMP_PORT_UNITS     absolute paths of the units to compile
#   RODECOMP_PORT_EXCLUDED  repo-relative units (or prefixes ending in /) left out
# and sets the per-file properties on every unit (call from the directory that
# creates the target, since source properties are directory-scoped).

set(RODECOMP_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(RODECOMP_ROOT "${RODECOMP_ROOT}" ABSOLUTE)

# Writes <binary dir>/prelude_includes/<unit>.h with the #include lines of the
# unit's Source/Linkage prelude (keeping extern "C" blocks) and returns its path
# in `out`, or an empty string when the unit has no prelude or no includes.
function(rodecomp_prelude_includes unit out)
  set(${out} "" PARENT_SCOPE)
  set(_prelude "${RODECOMP_ROOT}/Source/Linkage/${unit}.h")
  if(NOT EXISTS "${_prelude}")
    return()
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_prelude}")
  file(STRINGS "${_prelude}" _lines REGEX "^(#[ \t]*include|extern \"C\" {$|}$)")
  set(_text "")
  set(_in_extern_c FALSE)
  foreach(_line IN LISTS _lines)
    if(_line MATCHES "^#")
      # Not wanted: shared Linkage headers (instantiations), MSVC STL internals
      # and the DirectDraw surface header (the DX7 units are excluded). A bare
      # "file" is relative to the unit's own directory; the unit includes it.
      if(NOT _line MATCHES "\"Linkage/|\"[^/\"]*\"|<x(memory|locale|utility|tree|string|stddef)>|\"Render/DX7/SurfaceDX7\\.h\"")
        string(APPEND _text "${_line}\n")
      endif()
    elseif(_line MATCHES "^extern")
      set(_in_extern_c TRUE)
      string(APPEND _text "${_line}\n")
    elseif(_in_extern_c)
      set(_in_extern_c FALSE)
      string(APPEND _text "}\n")
    endif()
  endforeach()
  if(NOT _text MATCHES "#")
    return()
  endif()
  set(_output "${CMAKE_CURRENT_BINARY_DIR}/prelude_includes/${unit}.h")
  # Rewritten only when it changes, so a configure does not rebuild the units.
  file(CONFIGURE OUTPUT "${_output}" CONTENT "#pragma once\n${_text}" @ONLY)
  set(${out} "${_output}" PARENT_SCOPE)
endfunction()

# --- Exclusions -----------------------------------------------------------------
# Prefix entries end in "/". Reasons are in docs/NOTES.md ("Planned exclusions").
set(RODECOMP_PORT_EXCLUDED
  # Direct3D 7 backend (DirectDraw): not ported. The Direct3D 9 backend is
  # compiled as is, on the port's Direct3D 9 over Vulkan (Port/render/d3d9);
  # DCSurface.cpp's DX7 choice is mapped to it (Port/render/shadow).
  Source/Render/DX7/
  # Embedded Internet Explorer (ActiveX IWebBrowser2): replaced by a stub that
  # opens the system browser.
  Source/Client/Browser/
  # Stove launcher / payment SDK (BaseSDK.dll, IAPSDK.dll): stubbed, so login
  # against a private server works without it.
  Source/Client/Stove/
  # Anti-cheat and protector integration: compiled out, never reimplemented.
  # Inert link stubs in Port/stubs/SecurityStubs.cpp. GGHash* is GameGuard's
  # file-hash check, FileSignatureVerifier its signature check of RagHash.dat.
  Source/Security/NProtectGameGuardMgr.cpp
  Source/Security/ProcessSecurity.cpp
  Source/Security/ThemidaMgr.cpp
  Source/Security/FileSignatureVerifier.cpp
  # KeyboardSecurity loads SoftCamp's keyboard protection (SCSKAppLink.dll); no
  # unit uses the class, so it has no stand-in.
  Source/Client/Input/KeyboardSecurity.cpp
  Source/Utility/Hash/GGHashMgr.cpp
  Source/Utility/Hash/GGHash.cpp
  # The stand-alone Lua interpreter: it defines main().
  ThirdParty/lua/src/lua.c
  # dbghelp minidumps: replaced by Port/platform's portable crash logger.
  Source/Client/Application/UnhandledExceptionHandler.cpp
)

# Units compiled from a port copy instead of the original (same compile shape).
#   unit;replacement pairs, replacement relative to Port/.
set(RODECOMP_PORT_REPLACED
  # Lua 5.1 loader for the client's 32-bit bytecode (4-byte size_t).
  "ThirdParty/lua/src/lundump.c;thirdparty/lua/lundump.c"
  # Emits a __forceinline constructor other units call (Clang).
  "Source/UI/Party/MiniPartyPlacement.cpp;client/linkage/MiniPartyPlacement.cpp"
  # Emits CSession::GetTraitStat, defined inline there and called elsewhere.
  "Source/UI/Acceptance/UIChooseSellBuyWnd.cpp;client/linkage/UIChooseSellBuyWnd.cpp"
  # Keeps the excluded browser's COM header (IDispatch) out of the unit.
  "Source/Contents/Effects/Skills/HitLineEffect.cpp;client/linkage/HitLineEffect.cpp"
)
if(APPLE)
  list(APPEND RODECOMP_PORT_REPLACED
    # Apple arm64 C++ ABI: a key function defined inline moves the vtable to
    # another unit that does not emit it (see the file).
    "Source/UI/Buttons/UIStaticItem.cpp;client/linkage/UIStaticItem.cpp"
  )
endif()

function(_rodecomp_port_is_excluded unit out)
  foreach(entry IN LISTS RODECOMP_PORT_EXCLUDED)
    if(entry MATCHES "/$")
      string(LENGTH "${entry}" length)
      string(SUBSTRING "${unit}" 0 ${length} prefix)
      if(prefix STREQUAL entry)
        set(${out} TRUE PARENT_SCOPE)
        return()
      endif()
    elseif(unit STREQUAL entry)
      set(${out} TRUE PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${out} FALSE PARENT_SCOPE)
endfunction()

# --- Read data/compile.json -------------------------------------------------------
set(_compile_json_path "${RODECOMP_ROOT}/data/compile.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_compile_json_path}")
file(READ "${_compile_json_path}" _compile_json)

# Per shape: include directories, defines, and whether /TP forces C++.
string(JSON _shape_count LENGTH "${_compile_json}" shapes)
math(EXPR _shape_last "${_shape_count} - 1")
foreach(shape RANGE ${_shape_last})
  set(_includes "")
  set(_defines "")
  set(_is_cxx FALSE)
  string(JSON _flag_count LENGTH "${_compile_json}" shapes ${shape})
  math(EXPR _flag_last "${_flag_count} - 1")
  foreach(flag_index RANGE ${_flag_last})
    string(JSON _flag GET "${_compile_json}" shapes ${shape} ${flag_index})
    if(_flag MATCHES "^[-/]I(.*)$")
      string(REPLACE "\${SRC}" "${RODECOMP_ROOT}" _dir "${CMAKE_MATCH_1}")
      list(APPEND _includes "${_dir}")
    elseif(_flag MATCHES "^[-/]D(.*)$")
      set(_define "${CMAKE_MATCH_1}")
      # WIN32/_WINDOWS select Windows code paths in zlib, libpng and Lua; the
      # compiler already defines _WIN32 where that is right.
      if(NOT _define MATCHES "^(WIN32|_WINDOWS)$")
        list(APPEND _defines "${_define}")
      endif()
    elseif(_flag STREQUAL "/TP")
      set(_is_cxx TRUE)
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _defines)
  set(_shape_${shape}_includes "${_includes}")
  set(_shape_${shape}_defines "${_defines}")
  set(_shape_${shape}_cxx ${_is_cxx})
endforeach()

# Clang (and clang-cl) cannot emit CP949 string literals, so units with
# non-ASCII text are compiled from copies whose narrow literals are rewritten as
# CP949 escapes (Port/cmake/cp949_literals.py). MSVC and GCC compile the
# originals with a CP949 execution charset. No Source/ header has non-ASCII
# literals, so only .cpp units need copies.
set(RODECOMP_PORT_CP949_COPIES OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang$")  # Clang, clang-cl, Apple Clang
  set(RODECOMP_PORT_CP949_COPIES ON)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  set(_cp949_script "${CMAKE_CURRENT_LIST_DIR}/cmake/cp949_literals.py")
  # Which units need a copy is decided at configure time. The script prints
  # forward-slash paths, which compare equal to the unit paths below.
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${_cp949_script}" list "${RODECOMP_ROOT}/Source"
                  OUTPUT_VARIABLE _cp949_units OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" _cp949_units "${_cp949_units}")
endif()

# Units.
set(RODECOMP_PORT_SHADOW_DIR "${CMAKE_CURRENT_LIST_DIR}/render/shadow")
set(RODECOMP_PORT_COMPAT_DIR "${CMAKE_CURRENT_LIST_DIR}/compat")
set(_port_prelude "${RODECOMP_PORT_COMPAT_DIR}/PortPrelude.h")
set(RODECOMP_PORT_UNITS "")
set(_excluded_count 0)
string(JSON _unit_count LENGTH "${_compile_json}" units)
math(EXPR _unit_last "${_unit_count} - 1")
foreach(unit_index RANGE ${_unit_last})
  string(JSON _unit MEMBER "${_compile_json}" units ${unit_index})
  string(JSON _shape GET "${_compile_json}" units "${_unit}")

  _rodecomp_port_is_excluded("${_unit}" _excluded)
  if(_excluded)
    math(EXPR _excluded_count "${_excluded_count} + 1")
    continue()
  endif()

  set(_path "${RODECOMP_ROOT}/${_unit}")
  set(_extra_includes "")
  set(_original_copy "")
  set(_original_copy_include "")
  list(FIND RODECOMP_PORT_REPLACED "${_unit}" _replaced_index)
  if(NOT _replaced_index EQUAL -1)
    math(EXPR _replacement_index "${_replaced_index} + 1")
    list(GET RODECOMP_PORT_REPLACED ${_replacement_index} _replacement)
    # Headers next to the original are still found through the shape's -I.
    get_filename_component(_extra_includes "${_path}" DIRECTORY)
    # A replacement #includes its original ("UI/Acceptance/X.cpp", found
    # through the shape's -I<top folder>). With Clang that original must be
    # the CP949-literal copy too, or its Korean literals stay UTF-8 and every
    # resource name in them misses (UITipboxWnd: null checkbox bitmap, crash).
    # The copy goes under a mirror of the unit's path whose top folder is
    # searched before the shape's, so the same #include line finds it.
    if(RODECOMP_PORT_CP949_COPIES AND "${_path}" IN_LIST _cp949_units)
      set(_copy_root "${CMAKE_CURRENT_BINARY_DIR}/cp949-replaced")
      set(_original_copy "${_copy_root}/${_unit}")
      add_custom_command(
        OUTPUT "${_original_copy}"
        COMMAND "${Python3_EXECUTABLE}" "${_cp949_script}" convert "${_path}" "${_original_copy}"
        DEPENDS "${_path}" "${_cp949_script}"
        COMMENT "CP949 literals: ${_unit} (included by ${_replacement})"
        VERBATIM)
      string(REGEX MATCH "^[^/]+" _top "${_unit}")
      set(_original_copy_include "${_copy_root}/${_top}")
    endif()
    set(_path "${CMAKE_CURRENT_LIST_DIR}/${_replacement}")
  endif()
  if(RODECOMP_PORT_CP949_COPIES AND "${_path}" IN_LIST _cp949_units)
    set(_copy "${CMAKE_CURRENT_BINARY_DIR}/cp949/${_unit}")
    add_custom_command(
      OUTPUT "${_copy}"
      COMMAND "${Python3_EXECUTABLE}" "${_cp949_script}" convert "${_path}" "${_copy}"
      DEPENDS "${_path}" "${_cp949_script}"
      COMMENT "CP949 literals: ${_unit}"
      VERBATIM)
    # The copy lives elsewhere, so also search the original's directory for
    # headers included relative to it.
    get_filename_component(_extra_includes "${_path}" DIRECTORY)
    set(_path "${_copy}")
  endif()
  list(APPEND RODECOMP_PORT_UNITS "${_path}")

  # Per-file include directories come before the target's on the command line,
  # so the shadow headers (Port/render/shadow) go first in this list.
  set_property(SOURCE "${_path}" APPEND PROPERTY INCLUDE_DIRECTORIES "${RODECOMP_PORT_SHADOW_DIR}" ${_original_copy_include} ${_shape_${_shape}_includes} ${_extra_includes})
  if(_original_copy)
    # Generated in this directory, so the dependency also runs the command.
    set_property(SOURCE "${_path}" APPEND PROPERTY OBJECT_DEPENDS "${_original_copy}")
  endif()
  set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_DEFINITIONS ${_shape_${_shape}_defines})
  if(_shape_${_shape}_cxx)
    set_property(SOURCE "${_path}" PROPERTY LANGUAGE CXX)
    set(_preludes "${_port_prelude}")
    # The includes of the unit's original prelude (see the file header).
    rodecomp_prelude_includes("${_unit}" _include_prelude)
    if(_include_prelude)
      list(APPEND _preludes "${_include_prelude}")
    endif()
    # Port linkage prelude of this unit, if any (Port/client/linkage/<unit>.h):
    # explicit instantiations the original's Source/Linkage prelude provided.
    set(_linkage_prelude "${CMAKE_CURRENT_LIST_DIR}/client/linkage/${_unit}.h")
    if(EXISTS "${_linkage_prelude}")
      list(APPEND _preludes "${_linkage_prelude}")
    endif()
    foreach(_prelude IN LISTS _preludes)
      if(MSVC)
        set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_OPTIONS "/FI${_prelude}")
      else()
        set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_OPTIONS -include "${_prelude}")
      endif()
    endforeach()
  elseif(NOT MSVC)
    # C units (zlib, libpng, Lua): only the keyword shims. The vendored libpng
    # carries __declspec(noinline) from the decompilation.
    set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_OPTIONS -include "${RODECOMP_PORT_COMPAT_DIR}/msvc/MsvcExtensions.h")
  endif()
endforeach()

list(LENGTH RODECOMP_PORT_UNITS _kept_count)
message(STATUS "rodecomp port: ${_kept_count} of ${_unit_count} units from data/compile.json, ${_excluded_count} excluded")
if(RODECOMP_PORT_CP949_COPIES)
  list(LENGTH _cp949_units _cp949_count)
  message(STATUS "rodecomp port: ${_cp949_count} units compiled from CP949-literal copies (Clang)")
endif()

# Port source files that include client headers (stubs, render glue, linkage)
# are compiled with the compile shape of a reference client unit, so they see
# the same include directories, defines, shadow headers and prelude.
function(rodecomp_port_client_glue)
  string(JSON _reference_shape GET "${_compile_json}" units "Source/Render/DeviceContext/DCSurface.cpp")
  foreach(_file IN LISTS ARGN)
    set_property(SOURCE "${_file}" APPEND PROPERTY INCLUDE_DIRECTORIES
                 "${RODECOMP_PORT_SHADOW_DIR}" ${_shape_${_reference_shape}_includes})
    set_property(SOURCE "${_file}" APPEND PROPERTY COMPILE_DEFINITIONS ${_shape_${_reference_shape}_defines})
    if(MSVC)
      set_property(SOURCE "${_file}" APPEND PROPERTY COMPILE_OPTIONS "/FI${_port_prelude}")
    else()
      set_property(SOURCE "${_file}" APPEND PROPERTY COMPILE_OPTIONS -include "${_port_prelude}")
    endif()
  endforeach()
endfunction()
