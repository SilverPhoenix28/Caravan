# Sound for the port: miniaudio (device output, WAV / MP3 decoding) and the
# mixer the client's Miles calls run on. The Miles C API itself
# (MilesApi.cpp) is compiled with the client glue (Port/client), because it
# needs the client's MilesSoundInfo and the client's compile settings.

# miniaudio as a C library. Only playback and decoding are used: the engine,
# node graph, resource manager, encoders, generators and FLAC are left out.
add_library(port_miniaudio STATIC "${miniaudio_SOURCE_DIR}/miniaudio.c")
target_include_directories(port_miniaudio SYSTEM PUBLIC "${miniaudio_SOURCE_DIR}")
target_compile_definitions(port_miniaudio PUBLIC
  MA_NO_ENGINE MA_NO_NODE_GRAPH MA_NO_RESOURCE_MANAGER MA_NO_ENCODING MA_NO_GENERATION MA_NO_FLAC)
if(NOT WIN32)
  # Backends (ALSA, PulseAudio, JACK, ...) are opened with dlopen at run time.
  find_package(Threads REQUIRED)
  target_link_libraries(port_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()
if(MSVC)
  target_compile_options(port_miniaudio PRIVATE /W0)
else()
  target_compile_options(port_miniaudio PRIVATE -w)
endif()

add_library(port_audio STATIC
  Mixer.cpp
  Mixer.h
  WaveFile.cpp
  WaveFile.h
)
add_library(port::audio ALIAS port_audio)
target_include_directories(port_audio PUBLIC "${rodecomp_port_SOURCE_DIR}")
target_link_libraries(port_audio PUBLIC rodecomp_port_options PRIVATE port_miniaudio port::platform)
target_compile_features(port_audio PUBLIC cxx_std_20)
