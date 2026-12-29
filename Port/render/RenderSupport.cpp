// Definitions the client needs from the Direct3D 7 units, which the port
// excludes (Source/Render/DX7; the Direct3D 9 units are compiled, on the port's
// Direct3D 9 over Vulkan in render/d3d9).
//
// Only backend-neutral pieces are here: configuration globals, math helpers,
// the DX7 adapter and display mode lists (RenderAdapter.cpp / DisplayMode.cpp
// dispatch to them), and functions shared by both backends that the original
// keeps in DX7 units (copied unchanged).
#include <cmath>
#include <cstring>
#include <vector>

#include "Contents/Effects/Core/EffectLists.h"
#include "Render/DX7/RenderSystemDX7.h"
#include "Render/Device/DisplayMode.h"
#include "Render/Device/RenderAdapter.h"
#include "Render/DeviceContext/DCSurface.h"
#include "Render/Renderer.h"
#include "Render/Text/TextContext.h"
#include "Render/Textures/SpritePixels.h"
#include "Render/Textures/TextureCache.h"

// --- Globals owned by the DX7 units -------------------------------------------------
// (Source/Render/DX7/RenderSystemDX7.cpp, DeviceCapabilitiesDX7.cpp). Same zero
// initialisation; the registry / options code fills them in.
int g_configuredFullscreen;
int g_configuredScreenWidth;
int g_configuredScreenHeight;
int g_configuredBitsPerPixel;
// Multitexturing (two texture stages) is always available.
unsigned char g_multitexture = 1;

// The DX7 display mode cache; the port has none.
void ClearDirectDrawModes() {}

// --- Math helpers (Source/Utility/Math/ClientAngles.cpp) ----------------------------
// The originals are x87 inline assembly (fsin / fcos / fsqrt) that stores the
// result back into a float, so results are single precision. ClientAngles.cpp
// keeps them inside #if !defined(RODECOMP_PORT); these are the port's copies.
float ClientSin(float radians) { return std::sin(radians); }

float ClientCos(float radians) { return std::cos(radians); }

float SquareRoot(float value) { return std::sqrt(value); }

// --- Source/Render/DX7/DisplayModeDX7.cpp --------------------------------------------
// The DirectDraw mode list; the port reports the Direct3D 9 one.
std::vector<RenderResolutionInfo> EnumerateDisplayModesDX7(unsigned deviceIndex) {
  return EnumerateDisplayModesDX9(deviceIndex);
}

// --- Source/Render/DX7/RendererDX7Operations.cpp -------------------------------------
void CRenderer::ClearFrame() {
  g_effectMgr->ClearRetired();
  this->ClearQueues();
  this->commands.Rewind();
  this->primitives.Rewind();
  this->lightmapped.Rewind();
  this->vertices.Rewind();
}

// --- Source/Render/DX7/RendererPresentationDX7.cpp -----------------------------------
CTexture* TextureCache::Upload(int width, int height, const std::uint32_t* pixels, int format, int option, bool fullSize, bool dynamic, bool renderTarget) {
  const int outputWidth = fullSize ? width : width / g_textureReduction;
  const int outputHeight = fullSize ? height : height / g_textureReduction;

  CTexture* texture = GetRenderSystemHolder()->CreateTexture(outputWidth, outputHeight, format, dynamic, renderTarget);
  if (texture != nullptr) {
    texture->Upload(0, 0, width, height, pixels, option, 0);
    texture->fullSize = fullSize;
  }
  return texture;
}

// Screenshot captions: GDI text on the back buffer (same code as the original).
int CRenderer::DrawBackBufferText(int x, int y, const char* text, COLORREF color) {
  CDCSurface surface(GetRenderSystemHolder()->BackBufferSurface());
  TextContext context(surface);
  context.SetFont(0, 12, 0, 0);
  SetTextColor(context.Dc(), color);
  TextOutA(context.Dc(), x, y, text, static_cast<int>(std::strlen(text)));
  return 0;
}

// --- Source/Render/DX7/RenderAdapterDX7.cpp ------------------------------------------
// There is no DirectDraw: no DX7 adapters (the options window lists Direct3D 9).
std::vector<RenderAdapterInfo> EnumerateAdaptersDX7() {
  return {};
}

// --- Source/Render/DX7/RendererDX7Operations.cpp -------------------------------------
// Alpha-blends `overlay` over `base` (CRendererDX9::ClearWorld uses it for fog).
std::uint32_t CRenderer::BlendColor(std::uint32_t base, std::uint32_t overlay) {
  std::uint32_t result = base;
  const float alpha = static_cast<float>(static_cast<int>(overlay >> 24)) / 255.0f;
  const float inverse = 1.0f - alpha;
  auto* channels = reinterpret_cast<unsigned char*>(&result);
  channels[2] = static_cast<unsigned char>(static_cast<int>(static_cast<float>(channels[2]) * inverse + static_cast<float>(static_cast<unsigned char>(overlay >> 16)) * alpha));
  channels[1] = static_cast<unsigned char>(static_cast<int>(static_cast<float>(static_cast<unsigned char>(overlay >> 8)) * alpha + static_cast<float>(channels[1]) * inverse));
  channels[0] = static_cast<unsigned char>(static_cast<int>(static_cast<float>(channels[0]) * inverse + static_cast<float>(static_cast<unsigned char>(overlay)) * alpha));
  return result;
}
