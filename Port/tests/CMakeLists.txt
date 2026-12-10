# Port tests. GPU tests exit with 77 (reported as "skipped") when no Vulkan
# driver is available; CI installs lavapipe on Linux so they really run there.

function(port_add_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE port::vulkan rodecomp_port_options)
  set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endfunction()

port_add_test(port_swapchain_selection_test SwapchainSelectionTest.cpp TestMain.h)
# The /fps counter's text image and frame counter, and Caravan's chat command
# parsing (features/ChatCommands.h, header only).
port_add_test(port_fps_overlay_test FpsOverlayTest.cpp TestMain.h)
target_include_directories(port_fps_overlay_test PRIVATE "${rodecomp_port_SOURCE_DIR}")
port_add_test(port_vulkan_headless_clear_test VulkanHeadlessClearTest.cpp TestMain.h)
set_tests_properties(port_vulkan_headless_clear_test PROPERTIES LABELS gpu)
port_add_test(port_registry_test RegistryTest.cpp TestMain.h)
target_link_libraries(port_registry_test PRIVATE port::compat)
set_tests_properties(port_registry_test PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
port_add_test(port_msvc1429_random_test Msvc1429RandomTest.cpp TestMain.h)
target_include_directories(port_msvc1429_random_test PRIVATE "${rodecomp_port_SOURCE_DIR}/compat")
port_add_test(port_crypto_test CryptoTest.cpp TestMain.h)
target_link_libraries(port_crypto_test PRIVATE port::compat)
if(WIN32)
  target_link_libraries(port_crypto_test PRIVATE bcrypt advapi32)
endif()

# The CP949 literal converter used for Clang builds.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME port_cp949_literals_test COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cp949_literals_test.py")
endif()

# Audio (Port/audio) on miniaudio's null backend: no sound device needed.
port_add_test(port_audio_test AudioTest.cpp TestMain.h)
target_link_libraries(port_audio_test PRIVATE port::audio)
set_tests_properties(port_audio_test PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

# Caravan's optional capabilities: the client-independent parts (Port/features).
port_add_test(port_features_test FeaturesTest.cpp TestMain.h
  "${rodecomp_port_SOURCE_DIR}/features/AuraLimits.cpp"
  "${rodecomp_port_SOURCE_DIR}/features/CustomPaths.cpp"
  "${rodecomp_port_SOURCE_DIR}/features/DataIni.cpp"
  "${rodecomp_port_SOURCE_DIR}/features/PluginSettings.cpp"
  "${rodecomp_port_SOURCE_DIR}/features/TextPatterns.cpp")
target_include_directories(port_features_test PRIVATE "${rodecomp_port_SOURCE_DIR}")

# The HTTP client behind the libcurl stand-in (Port/net/HttpClient), against
# a server on the loopback interface.
port_add_test(port_http_client_test HttpClientTest.cpp TestMain.h)
target_link_libraries(port_http_client_test PRIVATE port::compat)
target_include_directories(port_http_client_test PRIVATE "${rodecomp_port_SOURCE_DIR}")
