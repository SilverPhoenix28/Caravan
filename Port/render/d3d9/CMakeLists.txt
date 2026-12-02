# Vulkan backend of the port's Direct3D 9 (VkBackend). The D3D9 interfaces
# themselves (D3D9*.cpp, D3DX.cpp) are compiled with the client glue
# (Port/client/CMakeLists.txt), since they see the client's d3d9.h.
add_library(port_d3d9_backend STATIC
  VkBackend.cpp
  VkBackend.h
  shaders/FixedFunctionSpirv.h
)
add_library(port::d3d9_backend ALIAS port_d3d9_backend)
target_link_libraries(port_d3d9_backend
  PUBLIC port::vulkan rodecomp_port_options
  PRIVATE SDL3::SDL3
)

# Regenerate the checked-in SPIR-V when glslangValidator is available
# (target `port_shaders`; not part of the default build).
find_program(RODECOMP_GLSLANG glslangValidator)
find_package(Python3 COMPONENTS Interpreter)
if(RODECOMP_GLSLANG AND Python3_FOUND)
  add_custom_target(port_shaders
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compile_shaders.py" "${RODECOMP_GLSLANG}"
    COMMENT "Compiling the fixed-function shaders to SPIR-V"
    VERBATIM)
endif()
