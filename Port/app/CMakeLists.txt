# port_vkclear: the phase-1 Vulkan smoke test (window + swapchain + clear).
# The client executable `caravan` is defined in Port/client (it needs the client
# objects). A console subsystem is kept on Windows for now so logs are visible;
# the GUI-subsystem packaging is part of phase 8.
add_executable(port_vkclear VkClearMain.cpp)
target_link_libraries(port_vkclear PRIVATE port::vulkan port::platform SDL3::SDL3 rodecomp_port_options)
set_target_properties(port_vkclear PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
