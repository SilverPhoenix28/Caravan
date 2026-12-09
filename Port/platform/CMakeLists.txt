# Platform layer (SDL3): logging, the window, display modes.
add_library(port_platform STATIC
  DisplayModes.cpp
  DisplayModes.h
  Log.cpp
  Log.h
  MainWindowFrame.cpp
  MainWindowFrame.h
  MessageBoxFilter.cpp
  MessageBoxFilter.h
  NoDestroy.h
  VulkanLibrary.cpp
  VulkanLibrary.h
  Window.cpp
  Window.h
)
add_library(port::platform ALIAS port_platform)

target_include_directories(port_platform PUBLIC "${rodecomp_port_SOURCE_DIR}")
target_link_libraries(port_platform
  PUBLIC rodecomp_port_options port::volk
  PRIVATE SDL3::SDL3
)
