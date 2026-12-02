// Shared declarations of the fixed-function shaders. Must match
// port::d3d9vk::FixedFunctionConstants (VkBackend.h).

layout(push_constant) uniform Constants {
  float targetWidth;
  float targetHeight;
  float alphaReference;  // D3DRS_ALPHAREF / 255
  float unused0;
  // [stage 0 color, stage 0 alpha, stage 1 color, stage 1 alpha]:
  // op | arg1 << 8 | arg2 << 16 (D3DTOP_*, D3DTA_*).
  uvec4 stages;
  uint flags;
  uint unused1;
  uint unused2;
  uint unused3;
  vec4 fogColor;
  vec4 textureFactor;
} constants;

const uint FLAG_ALPHA_TEST = 1u << 0;
const uint FLAG_ALPHA_FUNC_SHIFT = 1u;
const uint FLAG_FOG = 1u << 5;
const uint FLAG_TEXTURE0 = 1u << 6;
const uint FLAG_TEXTURE1 = 1u << 7;
const uint FLAG_STAGE0_UV1 = 1u << 8;
const uint FLAG_STAGE1_UV1 = 1u << 9;
const uint FLAG_HAS_DIFFUSE = 1u << 10;
const uint FLAG_HAS_SPECULAR = 1u << 11;
const uint FLAG_SPECULAR_ADD = 1u << 12;
