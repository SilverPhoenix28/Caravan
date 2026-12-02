// Direct3D 9 fixed-function pixel stage: two texture stages
// (D3DTSS_COLOROP / ALPHAOP with their arguments), specular add, vertex fog
// and the alpha test. Semantics follow the Direct3D 9 documentation for
// D3DTEXTUREOP and D3DTA; unbound textures read white, like Direct3D.
#version 450
#extension GL_GOOGLE_include_directive : require

#include "FixedFunctionCommon.glsl"

layout(set = 0, binding = 0) uniform sampler2D texture0;
layout(set = 0, binding = 1) uniform sampler2D texture1;

layout(location = 0) in vec4 inDiffuse;
layout(location = 1) in vec4 inSpecular;
layout(location = 2) in vec2 inUv0;
layout(location = 3) in vec2 inUv1;

layout(location = 0) out vec4 outColor;

// D3DTEXTUREOP
const uint TOP_DISABLE = 1u;
const uint TOP_SELECTARG1 = 2u;
const uint TOP_SELECTARG2 = 3u;
const uint TOP_MODULATE = 4u;
const uint TOP_MODULATE2X = 5u;
const uint TOP_MODULATE4X = 6u;
const uint TOP_ADD = 7u;
const uint TOP_ADDSIGNED = 8u;
const uint TOP_ADDSIGNED2X = 9u;
const uint TOP_SUBTRACT = 10u;
const uint TOP_ADDSMOOTH = 11u;
const uint TOP_BLENDDIFFUSEALPHA = 12u;
const uint TOP_BLENDTEXTUREALPHA = 13u;
const uint TOP_BLENDFACTORALPHA = 14u;
const uint TOP_BLENDTEXTUREALPHAPM = 15u;
const uint TOP_BLENDCURRENTALPHA = 16u;
const uint TOP_MODULATEALPHA_ADDCOLOR = 18u;
const uint TOP_MODULATECOLOR_ADDALPHA = 19u;
const uint TOP_MODULATEINVALPHA_ADDCOLOR = 20u;
const uint TOP_MODULATEINVCOLOR_ADDALPHA = 21u;
const uint TOP_DOTPRODUCT3 = 24u;

// D3DTA
const uint TA_SELECTMASK = 0x0Fu;
const uint TA_DIFFUSE = 0u;
const uint TA_CURRENT = 1u;
const uint TA_TEXTURE = 2u;
const uint TA_TFACTOR = 3u;
const uint TA_SPECULAR = 4u;
const uint TA_COMPLEMENT = 0x10u;
const uint TA_ALPHAREPLICATE = 0x20u;

vec4 Argument(uint argument, vec4 current, vec4 texel) {
  vec4 value;
  switch (argument & TA_SELECTMASK) {
    case TA_DIFFUSE: value = inDiffuse; break;
    case TA_CURRENT: value = current; break;
    case TA_TEXTURE: value = texel; break;
    case TA_TFACTOR: value = constants.textureFactor; break;
    case TA_SPECULAR: value = inSpecular; break;
    default: value = current; break;
  }
  if ((argument & TA_COMPLEMENT) != 0u) {
    value = 1.0 - value;
  }
  if ((argument & TA_ALPHAREPLICATE) != 0u) {
    value = vec4(value.a);
  }
  return value;
}

// Applies one D3DTEXTUREOP. `current` and `texel` are needed by the blend ops.
vec4 Operation(uint op, vec4 a1, vec4 a2, vec4 current, vec4 texel) {
  switch (op) {
    case TOP_SELECTARG1: return a1;
    case TOP_SELECTARG2: return a2;
    case TOP_MODULATE: return a1 * a2;
    case TOP_MODULATE2X: return a1 * a2 * 2.0;
    case TOP_MODULATE4X: return a1 * a2 * 4.0;
    case TOP_ADD: return a1 + a2;
    case TOP_ADDSIGNED: return a1 + a2 - 0.5;
    case TOP_ADDSIGNED2X: return (a1 + a2 - 0.5) * 2.0;
    case TOP_SUBTRACT: return a1 - a2;
    case TOP_ADDSMOOTH: return a1 + a2 - a1 * a2;
    case TOP_BLENDDIFFUSEALPHA: return mix(a2, a1, inDiffuse.a);
    case TOP_BLENDTEXTUREALPHA: return mix(a2, a1, texel.a);
    case TOP_BLENDFACTORALPHA: return mix(a2, a1, constants.textureFactor.a);
    case TOP_BLENDTEXTUREALPHAPM: return a1 + a2 * (1.0 - texel.a);
    case TOP_BLENDCURRENTALPHA: return mix(a2, a1, current.a);
    case TOP_MODULATEALPHA_ADDCOLOR: return vec4(a1.rgb + a1.a * a2.rgb, a1.a);
    case TOP_MODULATECOLOR_ADDALPHA: return vec4(a1.rgb * a2.rgb + a1.a, a1.a);
    case TOP_MODULATEINVALPHA_ADDCOLOR: return vec4((1.0 - a1.a) * a2.rgb + a1.rgb, a1.a);
    case TOP_MODULATEINVCOLOR_ADDALPHA: return vec4((1.0 - a1.rgb) * a2.rgb + a1.a, a1.a);
    case TOP_DOTPRODUCT3: return vec4(clamp(4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5), 0.0, 1.0));
    default: return a1;
  }
}

// One texture stage; returns false when the stage is disabled (it and all
// later stages are skipped).
bool Stage(uint colorState, uint alphaState, vec4 texel, inout vec4 current) {
  uint colorOp = colorState & 0xFFu;
  if (colorOp == TOP_DISABLE) {
    return false;
  }
  vec4 color = Operation(colorOp, Argument((colorState >> 8) & 0xFFu, current, texel),
                         Argument((colorState >> 16) & 0xFFu, current, texel), current, texel);
  float alpha = current.a;
  uint alphaOp = alphaState & 0xFFu;
  if (alphaOp != TOP_DISABLE) {
    alpha = Operation(alphaOp, Argument((alphaState >> 8) & 0xFFu, current, texel),
                      Argument((alphaState >> 16) & 0xFFu, current, texel), current, texel).a;
  }
  current = clamp(vec4(color.rgb, alpha), 0.0, 1.0);
  return true;
}

bool AlphaTest(float alpha) {
  // Direct3D compares the 8-bit alpha with ALPHAREF.
  float value = floor(alpha * 255.0 + 0.5);
  float reference = floor(constants.alphaReference * 255.0 + 0.5);
  switch ((constants.flags >> FLAG_ALPHA_FUNC_SHIFT) & 0xFu) {
    case 1u: return false;                 // NEVER
    case 2u: return value < reference;     // LESS
    case 3u: return value == reference;    // EQUAL
    case 4u: return value <= reference;    // LESSEQUAL
    case 5u: return value > reference;     // GREATER
    case 6u: return value != reference;    // NOTEQUAL
    case 7u: return value >= reference;    // GREATEREQUAL
    default: return true;                  // ALWAYS
  }
}

void main() {
  uint flags = constants.flags;
  vec4 texel0 = vec4(1.0);
  vec4 texel1 = vec4(1.0);
  if ((flags & FLAG_TEXTURE0) != 0u) {
    texel0 = texture(texture0, (flags & FLAG_STAGE0_UV1) != 0u ? inUv1 : inUv0);
  }
  if ((flags & FLAG_TEXTURE1) != 0u) {
    texel1 = texture(texture1, (flags & FLAG_STAGE1_UV1) != 0u ? inUv1 : inUv0);
  }

  vec4 current = inDiffuse;
  if (Stage(constants.stages.x, constants.stages.y, texel0, current)) {
    Stage(constants.stages.z, constants.stages.w, texel1, current);
  }

  if ((flags & FLAG_SPECULAR_ADD) != 0u) {
    current.rgb = clamp(current.rgb + inSpecular.rgb, 0.0, 1.0);
  }
  // Pretransformed vertices carry their fog factor in the specular alpha.
  if ((flags & FLAG_FOG) != 0u) {
    current.rgb = mix(constants.fogColor.rgb, current.rgb, clamp(inSpecular.a, 0.0, 1.0));
  }
  if ((flags & FLAG_ALPHA_TEST) != 0u && !AlphaTest(current.a)) {
    discard;
  }
  outColor = current;
}
