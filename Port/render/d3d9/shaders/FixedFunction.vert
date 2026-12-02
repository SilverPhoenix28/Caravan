// Direct3D 9 fixed-function vertex stage for pretransformed vertices
// (D3DFVF_XYZRHW): the client projects everything on the CPU
// (CRenderer::Project), so there is no transform or lighting to emulate.
//
// Compiled to SPIR-V by Port/render/d3d9/shaders/compile_shaders.py; the result
// (FixedFunctionSpirv.h) is checked in so builds need no shader compiler.
#version 450
#extension GL_GOOGLE_include_directive : require

#include "FixedFunctionCommon.glsl"

layout(location = 0) in vec4 inPosition;  // x, y (pixels), z (0..1), rhw
layout(location = 1) in vec4 inDiffuse;
layout(location = 2) in vec4 inSpecular;
layout(location = 3) in vec2 inUv0;
layout(location = 4) in vec2 inUv1;

layout(location = 0) out vec4 outDiffuse;
layout(location = 1) out vec4 outSpecular;
layout(location = 2) out vec2 outUv0;
layout(location = 3) out vec2 outUv1;

void main() {
  // Direct3D 9 puts pixel centres on integer coordinates, Vulkan on .5.
  vec2 ndc = (inPosition.xy + 0.5) / vec2(constants.targetWidth, constants.targetHeight) * 2.0 - 1.0;
  // w = 1 / rhw keeps interpolation perspective-correct, as in Direct3D.
  float w = inPosition.w != 0.0 ? 1.0 / inPosition.w : 1.0;
  gl_Position = vec4(ndc * w, inPosition.z * w, w);

  outDiffuse = (constants.flags & FLAG_HAS_DIFFUSE) != 0u ? inDiffuse : vec4(1.0);
  outSpecular = (constants.flags & FLAG_HAS_SPECULAR) != 0u ? inSpecular : vec4(0.0);
  outUv0 = inUv0;
  outUv1 = inUv1;
}
