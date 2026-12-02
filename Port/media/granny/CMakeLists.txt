# The port's Granny2 (.gr2) reader: container, Oodle0 decompression and the
# model / animation data the client's Granny API calls need (see the files).
# Independent of the client sources; the C API the client calls is in
# Port/stubs (compiled with the client glue).
add_library(port_granny STATIC
  Gr2File.cpp
  Gr2File.h
  Oodle0.cpp
  Oodle0.h
  Runtime.cpp
  Runtime.h
  Texture.cpp
  Texture.h
  WaveletTexture.cpp
  WaveletTexture.h
)
add_library(port::granny ALIAS port_granny)
target_include_directories(port_granny PUBLIC "${rodecomp_port_SOURCE_DIR}")
target_link_libraries(port_granny PUBLIC rodecomp_port_options)
target_compile_features(port_granny PUBLIC cxx_std_20)

# Development tool: dumps .gr2 files (sections and object tree).
add_executable(port_gr2_probe "${rodecomp_port_SOURCE_DIR}/tools/gr2probe/Gr2Probe.cpp")
target_link_libraries(port_gr2_probe PRIVATE port::granny port::stb)
set_target_properties(port_gr2_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
