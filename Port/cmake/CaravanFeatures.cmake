# Caravan's optional capabilities (Port/features), chosen at build time.
#
# Each one changes the client's behaviour at a hook point in Source/ (see
# Port/features/CaravanHooks.h); all are off by default, which keeps the
# client's own behaviour. Port/tools/caravan_wizard.py asks for them and
# builds the client:
#
#   cmake --preset linux-gcc -DCARAVAN_CLIENTINFO=ON -DCARAVAN_DATA_INI=ON
#
# They follow the rodecomp-plugins of the same purpose
# (https://github.com/rodecomp/rodecomp-plugins).

option(CARAVAN_CLIENTINFO
  "Read clientinfo.xml: server address and port, langtype, GM lists, loading screens, <readfolder>" OFF)
set(CARAVAN_CLIENTINFO_NAME "clientinfo.xml" CACHE STRING
  "With CARAVAN_CLIENTINFO: the file read in its place, relative to the data folder (e.g. sclientinfo.xml, or System/myinfo.xml)")
option(CARAVAN_READ_DATA_FOLDER_FIRST
  "Read loose files in the data folder before the GRF archives" OFF)
option(CARAVAN_DATA_INI
  "Load the GRF archives listed in DATA.INI's [Data] section instead of data.grf only" OFF)
set(CARAVAN_DATA_INI_FILE "" CACHE FILEPATH
  "With CARAVAN_DATA_INI: a DATA.INI to build into the client, used in place of the client folder's (which then is not needed)")
option(CARAVAN_TRANSLATE_TEXT
  "Show the Korean texts built into the client in English" OFF)
option(CARAVAN_CUSTOM_PATHS
  "Load the files named in a built-in CustomPaths.toml in place of the client's (e.g. SystemEN item names)" OFF)
set(CARAVAN_CUSTOM_PATHS_FILE "" CACHE FILEPATH
  "With CARAVAN_CUSTOM_PATHS: the CustomPaths.toml built into the client (empty: Port/features/defaults/CustomPaths.toml)")
option(CARAVAN_SERVICE_FIXES
  "Make any langtype behave like the Korean client, as a built-in ServiceFixes.toml says (Korean ExternalSettings, ...)" OFF)
set(CARAVAN_SERVICE_FIXES_FILE "" CACHE FILEPATH
  "With CARAVAN_SERVICE_FIXES: the ServiceFixes.toml built into the client (empty: Port/features/defaults/ServiceFixes.toml)")
option(CARAVAN_SKIP_EULA
  "Start at the login step, without the licence agreement (EULA) or the warning screen" OFF)
option(CARAVAN_SKIP_SSO
  "Log in with the account and password typed in the login window (plain login packet), not SSO" OFF)
option(CARAVAN_MULTIPLE_INSTANCES
  "Let several clients run at the same time (Windows; Linux and macOS always allow it)" OFF)
option(CARAVAN_NO_CONSOLE
  "Windows: start the client without a console window (GUI subsystem); logs still reach a terminal that started it" OFF)
option(CARAVAN_TEXT_CODE_PAGE
  "Keep the client's text in one code page for every langtype (accents typed in the chat with the English langtypes, no 'English only' refusal)" OFF)
set(CARAVAN_TEXT_CODE_PAGE_NUMBER "1252" CACHE STRING
  "With CARAVAN_TEXT_CODE_PAGE: the code page (1252 Western European, 1250, 1251, 1254, ...)")

option(CARAVAN_FPS_COUNTER
  "/fps chat command shows and hides a frame rate counter in the top-right corner" OFF)
option(CARAVAN_PNG_SCREENSHOTS
  "Save screenshots (Print Screen) as lossless PNG instead of JPEG" OFF)
option(CARAVAN_INVENTORY_ICON_TABS
  "Draw the inventory's tabs as icons (basic_interface\\tab_pri_01..04.bmp from the data folder), like later clients" OFF)

option(CARAVAN_AURA_LIMITS
  "Choose the max-level aura from job and base level ranges (the Auras plugin's AuraLimits) instead of the game's rules" OFF)
set(CARAVAN_AURAS_FILE "" CACHE FILEPATH
  "With CARAVAN_AURA_LIMITS: the Auras.toml built into the client (empty: Port/features/defaults/Auras.toml)")
option(CARAVAN_FLAG_EMOTES
  "Choose the flag emoticon of each flag hotkey (Ctrl+1..9) for every langtype, as a built-in FlagEmotes.toml says" OFF)
set(CARAVAN_FLAG_EMOTES_FILE "" CACHE FILEPATH
  "With CARAVAN_FLAG_EMOTES: the FlagEmotes.toml built into the client (empty: Port/features/defaults/FlagEmotes.toml)")

set(CARAVAN_FEATURE_OPTIONS
  CARAVAN_CLIENTINFO
  CARAVAN_READ_DATA_FOLDER_FIRST
  CARAVAN_DATA_INI
  CARAVAN_TRANSLATE_TEXT
  CARAVAN_CUSTOM_PATHS
  CARAVAN_SERVICE_FIXES
  CARAVAN_SKIP_EULA
  CARAVAN_SKIP_SSO
  CARAVAN_MULTIPLE_INSTANCES
  CARAVAN_NO_CONSOLE
  CARAVAN_TEXT_CODE_PAGE
  CARAVAN_FPS_COUNTER
  CARAVAN_PNG_SCREENSHOTS
  CARAVAN_INVENTORY_ICON_TABS
  CARAVAN_AURA_LIMITS
  CARAVAN_FLAG_EMOTES
)

if(CARAVAN_TEXT_CODE_PAGE AND NOT CARAVAN_TEXT_CODE_PAGE_NUMBER MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "CARAVAN_TEXT_CODE_PAGE_NUMBER: '${CARAVAN_TEXT_CODE_PAGE_NUMBER}' is not a code page number")
endif()

# Settings files built into the client (CARAVAN_*_FILE): the file's bytes
# become a string literal of a generated header (escaped byte by byte, so
# CP949 names survive any compiler's execution charset). Editing the file
# reconfigures. Only the file's name goes into the client (its log line), not
# the builder's folders.
set(_caravan_generated "${CMAKE_BINARY_DIR}/caravan-generated")
set(_caravan_embedded "")

# caravan_embed_file(<capability option> <file variable> <header> <symbol> [<default file>])
# writes <header> with `k<symbol>` (the text) and `k<symbol>Source` (the file
# name), and defines <file variable without _FILE>_EMBEDDED for the features
# unit. With a default file, an empty variable builds that one in.
function(caravan_embed_file option file_var header symbol)
  set(_file "${${file_var}}")
  if(NOT ${option})
    if(_file)
      message(WARNING "${file_var} is set but ${option} is OFF: the file is not built in")
    endif()
    return()
  endif()
  if(NOT _file AND ARGC GREATER 4)
    set(_file "${ARGV4}")
  endif()
  if(NOT _file)
    return()
  endif()
  file(REAL_PATH "${_file}" _path BASE_DIRECTORY "${CMAKE_SOURCE_DIR}" EXPAND_TILDE)
  if(NOT EXISTS "${_path}" OR IS_DIRECTORY "${_path}")
    message(FATAL_ERROR "${file_var}: ${_path} is not a file")
  endif()
  set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_path}")
  file(READ "${_path}" _hex HEX)
  string(LENGTH "${_hex}" _hex_length)
  if(_hex_length EQUAL 0)
    message(FATAL_ERROR "${file_var}: ${_path} is empty")
  endif()
  # "\xNN" per byte, one literal piece per 32 bytes (MSVC limits a piece's length).
  set(_escaped "")
  math(EXPR _last "${_hex_length} / 2 - 1")
  foreach(_index RANGE 0 ${_last})
    math(EXPR _offset "${_index} * 2")
    string(SUBSTRING "${_hex}" ${_offset} 2 _byte)
    string(APPEND _escaped "\\x${_byte}")
    math(EXPR _column "(${_index} + 1) % 32")
    if(_column EQUAL 0 AND NOT _index EQUAL _last)
      string(APPEND _escaped "\"\n    \"")
    endif()
  endforeach()
  get_filename_component(_name "${_path}" NAME)
  file(CONFIGURE OUTPUT "${_caravan_generated}/${header}" CONTENT
"// Generated by Port/cmake/CaravanFeatures.cmake from ${file_var} (@_name@).
#pragma once
inline constexpr char k${symbol}[] =
    \"@_escaped@\";
inline constexpr const char* k${symbol}Source = \"@_name@\";
" @ONLY)
  string(REGEX REPLACE "_FILE$" "_EMBEDDED" _definition "${file_var}")
  set(_caravan_embedded ${_caravan_embedded} ${_definition} PARENT_SCOPE)
  message(STATUS "Caravan: ${_name} built in from ${_path}")
endfunction()

caravan_embed_file(CARAVAN_DATA_INI CARAVAN_DATA_INI_FILE CaravanDataIni.h CaravanEmbeddedDataIni)
# The plugin settings are always built in, so the client never depends on the
# RO folder having a plugins/ folder (without it the Korean item names came back).
set(_caravan_defaults "${CMAKE_CURRENT_LIST_DIR}/../features/defaults")
caravan_embed_file(CARAVAN_CUSTOM_PATHS CARAVAN_CUSTOM_PATHS_FILE CaravanCustomPaths.h CaravanEmbeddedCustomPaths
  "${_caravan_defaults}/CustomPaths.toml")
caravan_embed_file(CARAVAN_SERVICE_FIXES CARAVAN_SERVICE_FIXES_FILE CaravanServiceFixes.h CaravanEmbeddedServiceFixes
  "${_caravan_defaults}/ServiceFixes.toml")
caravan_embed_file(CARAVAN_AURA_LIMITS CARAVAN_AURAS_FILE CaravanAuras.h CaravanEmbeddedAuras
  "${_caravan_defaults}/Auras.toml")
caravan_embed_file(CARAVAN_FLAG_EMOTES CARAVAN_FLAG_EMOTES_FILE CaravanFlagEmotes.h CaravanEmbeddedFlagEmotes
  "${_caravan_defaults}/FlagEmotes.toml")

# The capabilities that are one plugin each, with that plugin's settings as a
# <Plugin>.toml built into the client: <option>_FILE picks the file, empty
# builds in Port/features/defaults/<Plugin>.toml (the plugin's own defaults
# unless the file says otherwise). The unit Port/features/plugins/<Plugin>.cpp
# implements the capability; it includes Caravan<Plugin>.h, whose
# kCaravanEmbedded<Plugin> is the file's text.
macro(caravan_plugin_capability option plugin description)
  option(${option} "${description}" OFF)
  set(${option}_FILE "" CACHE FILEPATH
    "With ${option}: the ${plugin}.toml built into the client (empty: Port/features/defaults/${plugin}.toml)")
  list(APPEND CARAVAN_FEATURE_OPTIONS ${option})
  # Always compiled: with the option off the unit's hook functions only
  # return "nothing to do".
  list(APPEND CARAVAN_PLUGIN_SOURCES "${_caravan_defaults}/../plugins/${plugin}.cpp")
  if(${option})
    list(APPEND _caravan_plugin_names ${plugin})
  endif()
  caravan_embed_file(${option} ${option}_FILE Caravan${plugin}.h CaravanEmbedded${plugin}
    "${_caravan_defaults}/${plugin}.toml")
endmacro()

caravan_plugin_capability(CARAVAN_DISABLE_DORAM DisableDoram
  "No Doram race on the character creation screen (as if ExternalSettings' MakeableRace.Doram were false)")
caravan_plugin_capability(CARAVAN_FREE_INDOOR_CAMERA FreeIndoorCamera
  "Outdoor camera (free rotation, outdoor zoom and pitch) on the maps of indoorRswTable.txt too")
caravan_plugin_capability(CARAVAN_CHAT_FILTERS ChatFilters
  "No manner.txt swear filter; optionally no look-alike name warnings on whispers")
caravan_plugin_capability(CARAVAN_CHAT_REPEAT ChatRepeat
  "Change how often the same chat line may be sent in a row (unlimited by default)")
caravan_plugin_capability(CARAVAN_FIX_MINIMAP_WINDOW_FPS FixMinimapWindowFps
  "The minimap window repaints only when something on it changes, not every frame on maps with town buttons")
caravan_plugin_capability(CARAVAN_CAM_ANGLE CamAngle
  "Starting camera angle and Shift+right-drag tilt range")
caravan_plugin_capability(CARAVAN_CLIENT_FIXES ClientFixes
  "Fix item description wrapping with an unclosed '[' and the Tetra Vortex black screen")
caravan_plugin_capability(CARAVAN_KOREAN_NOTICES KoreanNotices
  "No Korean hourly banner; optionally no hourly play-time notice and no Korean help lines after login")
caravan_plugin_capability(CARAVAN_HIDE_FEATURES HideFeatures
  "No Cash Shop, no Roulette, no Gravity images on the login screen (each a setting)")
caravan_plugin_capability(CARAVAN_SLASH_COMMANDS SlashCommands
  "/who on every service type, no build date in /buildinfo, optionally unknown /commands sent as chat")
caravan_plugin_capability(CARAVAN_CHAT_BOX_LIMITS ChatBoxLimits
  "Longer chat, chat room, whisper and NPC input boxes, longer NPC dialog text")
caravan_plugin_capability(CARAVAN_INPUT_LIMITS InputLimits
  "Short account IDs, passwords and character names, spaces in guild names, non-ASCII names on langtype 1")
caravan_plugin_capability(CARAVAN_CHARACTER_DELETION CharacterDeletion
  "Character deletion: confirm with the e-mail on every service type, show the wait as a countdown")
caravan_plugin_capability(CARAVAN_AP_BAR_ALL_JOBS ApBarAllJobs
  "AP bar in the basic info window and player gauge for every job (or for none)")
caravan_plugin_capability(CARAVAN_NETWORK_TWEAKS NetworkTweaks
  "TCP_NODELAY, proxy mode, the client's MD5 at login, packet id keys (each a setting)")
caravan_plugin_capability(CARAVAN_VSYNC VSync
  "/vsync chat command turns vertical sync on and off (MAILBOX or IMMEDIATE Vulkan swapchain when off); on at start-up by default")
caravan_plugin_capability(CARAVAN_WINDOW_FRAME WindowFrame
  "Main window: custom title, minimize/close buttons, small title bar, borderless full screen")
caravan_plugin_capability(CARAVAN_IGNORE_ERRORS IgnoreErrors
  "Lua, palette, quest, resource (and entry queue) error boxes only logged, not shown")
caravan_plugin_capability(CARAVAN_DATA_TWEAKS DataTweaks
  "Data limits and loading: emblem size, headgear view ids, 3D monster bones, EffectTool, status icons, item info per server, captcha buffer, homunculus AI skills")

# The clientinfo.xml name, as a generated header (a string with backslashes
# survives that better than a -D on every compiler's command line). "/" is
# accepted for "\\", the client's separator; ".." and absolute paths are not,
# since the name is looked up in the data folder and the GRF archives.
if(NOT CARAVAN_CLIENTINFO_NAME)
  set(CARAVAN_CLIENTINFO_NAME "clientinfo.xml" CACHE STRING "" FORCE)
endif()
if(CARAVAN_CLIENTINFO)
  string(REPLACE "/" "\\" _caravan_clientinfo_name "${CARAVAN_CLIENTINFO_NAME}")
  if(NOT _caravan_clientinfo_name MATCHES "^[A-Za-z0-9_][A-Za-z0-9_. ()\\-]*$"
     OR _caravan_clientinfo_name MATCHES "\\.\\.|\\\\$")
    message(FATAL_ERROR "CARAVAN_CLIENTINFO_NAME: '${CARAVAN_CLIENTINFO_NAME}' is not a file name inside the data "
                        "folder (letters, digits, _ . - ( ) spaces and / or \\ between folders; no '..')")
  endif()
  string(REPLACE "\\" "\\\\" _caravan_clientinfo_literal "${_caravan_clientinfo_name}")
  file(CONFIGURE OUTPUT "${_caravan_generated}/CaravanClientInfoName.h" CONTENT
"// Generated by Port/cmake/CaravanFeatures.cmake from CARAVAN_CLIENTINFO_NAME.
#pragma once
inline constexpr char kCaravanClientInfoName[] = \"@_caravan_clientinfo_literal@\";
" @ONLY)
  list(APPEND _caravan_embedded CARAVAN_CLIENTINFO_NAME_EMBEDDED)
  if(NOT CARAVAN_CLIENTINFO_NAME STREQUAL "clientinfo.xml")
    message(STATUS "Caravan: clientinfo.xml read as ${_caravan_clientinfo_name}")
  endif()
elseif(NOT CARAVAN_CLIENTINFO_NAME STREQUAL "clientinfo.xml")
  message(WARNING "CARAVAN_CLIENTINFO_NAME is set but CARAVAN_CLIENTINFO is OFF: the name is not used")
endif()

set(_caravan_enabled "")
foreach(_feature IN LISTS CARAVAN_FEATURE_OPTIONS)
  if(${_feature})
    list(APPEND _caravan_enabled "${_feature}")
  endif()
endforeach()
if(_caravan_enabled)
  string(REPLACE ";" ", " _caravan_list "${_caravan_enabled}")
  message(STATUS "Caravan capabilities: ${_caravan_list}")
else()
  message(STATUS "Caravan capabilities: none (the client's own behaviour)")
endif()

# Compile definitions for the unit that implements the capabilities.
function(caravan_apply_features target)
  foreach(_feature IN LISTS CARAVAN_FEATURE_OPTIONS)
    if(${_feature})
      target_compile_definitions(${target} PRIVATE ${_feature}=1)
    endif()
  endforeach()
  if(CARAVAN_TEXT_CODE_PAGE)
    target_compile_definitions(${target} PRIVATE CARAVAN_TEXT_CODE_PAGE_NUMBER=${CARAVAN_TEXT_CODE_PAGE_NUMBER}u)
  endif()
  if(_caravan_plugin_names)
    # For the capabilities log line: the plugin capabilities built in.
    string(REPLACE ";" ", " _names "${_caravan_plugin_names}")
    target_compile_definitions(${target} PRIVATE "CARAVAN_PLUGIN_CAPABILITY_NAMES=\"${_names}\"")
  endif()
  foreach(_definition IN LISTS _caravan_embedded)
    target_compile_definitions(${target} PRIVATE ${_definition}=1)
  endforeach()
  if(_caravan_embedded)
    target_include_directories(${target} PRIVATE "${_caravan_generated}")
  endif()
endfunction()
