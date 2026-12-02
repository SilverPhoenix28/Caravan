// IDirect3D9Ex and Direct3DCreate9Ex. See D3D9Objects.h.
//
// One adapter. Display modes come from the platform layer
// (Port/platform/DisplayModes.h), every size at 60 Hz in X8R8G8B8.
#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "platform/DisplayModes.h"
#include "platform/Log.h"
#include "render/d3d9/D3D9Objects.h"

namespace port::d3d9vk {

namespace {

// Distinct sizes only: Windows lists every size once per refresh rate and
// scaling mode (317 entries for 18 sizes on one desktop), and the modes we
// report are all 60 Hz anyway. The client sorts and deduplicates the sizes it
// gets, so this changes nothing it sees.
std::vector<DisplaySize> Modes() {
  std::vector<DisplaySize> sizes = EnumerateDisplaySizes();
  std::sort(sizes.begin(), sizes.end(), [](const DisplaySize& a, const DisplaySize& b) {
    return a.width != b.width ? a.width < b.width : a.height < b.height;
  });
  sizes.erase(std::unique(sizes.begin(), sizes.end(),
                          [](const DisplaySize& a, const DisplaySize& b) { return a.width == b.width && a.height == b.height; }),
              sizes.end());
  if (sizes.empty()) {
    sizes.push_back(DisplaySize{1024, 768});
  }
  return sizes;
}

bool SupportedFormat(D3DFORMAT format) {
  return BytesPerPixel(format) != 0;
}

}  // namespace

void FillCaps(D3DCAPS9* caps, UINT maxTextureSize) {
  std::memset(caps, 0, sizeof(*caps));
  caps->DeviceType = D3DDEVTYPE_HAL;
  caps->Caps = D3DCAPS_READ_SCANLINE;
  caps->Caps2 = D3DCAPS2_DYNAMICTEXTURES | D3DCAPS2_FULLSCREENGAMMA;
  caps->PresentationIntervals = D3DPRESENT_INTERVAL_ONE | D3DPRESENT_INTERVAL_IMMEDIATE;
  caps->DevCaps = D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_DRAWPRIMTLVERTEX;
  caps->PrimitiveMiscCaps = D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW | D3DPMISCCAPS_COLORWRITEENABLE |
                            D3DPMISCCAPS_BLENDOP;
  caps->RasterCaps = D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_FOGRANGE | D3DPRASTERCAPS_ZTEST;
  caps->ZCmpCaps = 0xFF;
  caps->AlphaCmpCaps = 0xFF;
  caps->SrcBlendCaps = 0x1FFF;
  caps->DestBlendCaps = 0x1FFF;
  caps->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;
  caps->TextureCaps = D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_MIPMAP;
  caps->TextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR |
                            D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR;
  caps->TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_BORDER;
  caps->MaxTextureWidth = maxTextureSize;
  caps->MaxTextureHeight = maxTextureSize;
  caps->MaxTextureAspectRatio = 0;
  caps->MaxTextureBlendStages = 2;
  caps->MaxSimultaneousTextures = 2;
  caps->FVFCaps = 2;
  caps->TextureOpCaps = 0x03FFFFFF;
  caps->MaxActiveLights = 8;
  caps->MaxPrimitiveCount = 0xFFFFF;
  caps->MaxVertexIndex = 0xFFFF;
  caps->MaxStreams = 1;
  caps->MaxStreamStride = 256;
  caps->NumSimultaneousRTs = 1;
}

// --- IUnknown ----------------------------------------------------------------------------

HRESULT Direct3D9::QueryInterface(REFIID, void** object) {
  if (object == nullptr) return E_POINTER;
  *object = static_cast<IDirect3D9Ex*>(this);
  AddRef();
  return S_OK;
}

ULONG Direct3D9::AddRef() {
  return ++references_;
}

ULONG Direct3D9::Release() {
  const ULONG count = --references_;
  if (count == 0) {
    delete this;
  }
  return count;
}

// --- adapters ----------------------------------------------------------------------------

HRESULT Direct3D9::RegisterSoftwareDevice(void*) {
  return D3DERR_INVALIDCALL;
}

UINT Direct3D9::GetAdapterCount() {
  return 1;
}

HRESULT Direct3D9::GetAdapterIdentifier(UINT adapter, DWORD, D3DADAPTER_IDENTIFIER9* identifier) {
  if (adapter != 0 || identifier == nullptr) return D3DERR_INVALIDCALL;
  std::memset(identifier, 0, sizeof(*identifier));
  std::strncpy(identifier->Driver, "rodecomp-vulkan", sizeof(identifier->Driver) - 1);
  std::strncpy(identifier->Description, "Vulkan", sizeof(identifier->Description) - 1);
  std::strncpy(identifier->DeviceName, "\\\\.\\DISPLAY1", sizeof(identifier->DeviceName) - 1);
  // A fixed identity, so the client's saved device selection keeps matching.
  identifier->DeviceIdentifier = GUID{0x7266c0d3, 0x9e1b, 0x4b6a, {0x9a, 0x3d, 0x52, 0x4f, 0x56, 0x4b, 0x30, 0x31}};
  return D3D_OK;
}

// Enumerating the platform's modes is slow (about 10 ms for one pass of
// EnumDisplaySettings on Windows), and the client asks for the count and then
// for each mode by index. Enumerating on every EnumAdapterModes call froze the
// graphics options window for seconds (one pass per mode). The count takes a
// fresh snapshot, the per-index calls read it, as Direct3D's own list behaves.
const std::vector<DisplaySize>& Direct3D9::AdapterModes(bool refresh) {
  if (refresh || modes_.empty()) {
    modes_ = Modes();
  }
  return modes_;
}

UINT Direct3D9::GetAdapterModeCount(UINT adapter, D3DFORMAT format) {
  if (adapter != 0 || format != D3DFMT_X8R8G8B8) return 0;
  return static_cast<UINT>(AdapterModes(true).size());
}

HRESULT Direct3D9::EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* displayMode) {
  const std::vector<DisplaySize>& modes = AdapterModes(false);
  if (adapter != 0 || format != D3DFMT_X8R8G8B8 || displayMode == nullptr || mode >= modes.size()) {
    return D3DERR_INVALIDCALL;
  }
  displayMode->Width = modes[mode].width;
  displayMode->Height = modes[mode].height;
  displayMode->RefreshRate = 60;
  displayMode->Format = D3DFMT_X8R8G8B8;
  return D3D_OK;
}

HRESULT Direct3D9::GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) {
  if (adapter != 0 || mode == nullptr) return D3DERR_INVALIDCALL;
  // The largest mode stands for the desktop.
  const std::vector<DisplaySize>& modes = AdapterModes(true);
  const DisplaySize& largest = *std::max_element(modes.begin(), modes.end(), [](const DisplaySize& a, const DisplaySize& b) {
    return a.width * a.height < b.width * b.height;
  });
  mode->Width = largest.width;
  mode->Height = largest.height;
  mode->RefreshRate = 60;
  mode->Format = D3DFMT_X8R8G8B8;
  return D3D_OK;
}

UINT Direct3D9::GetAdapterModeCountEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter) {
  if (filter != nullptr && filter->ScanLineOrdering == D3DSCANLINEORDERING_INTERLACED) return 0;
  return GetAdapterModeCount(adapter, filter != nullptr ? filter->Format : D3DFMT_X8R8G8B8);
}

HRESULT Direct3D9::EnumAdapterModesEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter, UINT mode, D3DDISPLAYMODEEX* displayMode) {
  if (displayMode == nullptr) return D3DERR_INVALIDCALL;
  D3DDISPLAYMODE plain{};
  const HRESULT result = EnumAdapterModes(adapter, filter != nullptr ? filter->Format : D3DFMT_X8R8G8B8, mode, &plain);
  if (FAILED(result)) return result;
  displayMode->Width = plain.Width;
  displayMode->Height = plain.Height;
  displayMode->RefreshRate = plain.RefreshRate;
  displayMode->Format = plain.Format;
  displayMode->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE;
  return D3D_OK;
}

HRESULT Direct3D9::GetAdapterDisplayModeEx(UINT adapter, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) {
  if (mode == nullptr) return D3DERR_INVALIDCALL;
  D3DDISPLAYMODE plain{};
  const HRESULT result = GetAdapterDisplayMode(adapter, &plain);
  if (FAILED(result)) return result;
  mode->Width = plain.Width;
  mode->Height = plain.Height;
  mode->RefreshRate = plain.RefreshRate;
  mode->Format = plain.Format;
  mode->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE;
  if (rotation != nullptr) *rotation = D3DDISPLAYROTATION_IDENTITY;
  return D3D_OK;
}

HRESULT Direct3D9::CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, BOOL) {
  return D3D_OK;
}

HRESULT Direct3D9::CheckDeviceFormat(UINT adapter, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE, D3DFORMAT format) {
  if (adapter != 0) return D3DERR_INVALIDCALL;
  // No automatic mipmaps: textures have one level on the GPU.
  if ((usage & D3DUSAGE_AUTOGENMIPMAP) != 0) return D3DERR_NOTAVAILABLE;
  if ((usage & D3DUSAGE_DEPTHSTENCIL) != 0) {
    return format == D3DFMT_D24S8 || format == D3DFMT_D24X8 || format == D3DFMT_D16 ? D3D_OK : D3DERR_NOTAVAILABLE;
  }
  return SupportedFormat(format) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE multisample, DWORD* levels) {
  if (levels != nullptr) *levels = 1;
  return multisample == D3DMULTISAMPLE_NONE ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D9::CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) {
  return D3D_OK;
}

HRESULT Direct3D9::CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) {
  return D3D_OK;
}

HRESULT Direct3D9::GetDeviceCaps(UINT adapter, D3DDEVTYPE, D3DCAPS9* caps) {
  if (adapter != 0 || caps == nullptr) return D3DERR_INVALIDCALL;
  FillCaps(caps, 8192);
  return D3D_OK;
}

HMONITOR Direct3D9::GetAdapterMonitor(UINT) {
  return nullptr;
}

HRESULT Direct3D9::GetAdapterLUID(UINT, LUID* luid) {
  if (luid == nullptr) return D3DERR_INVALIDCALL;
  std::memset(luid, 0, sizeof(*luid));
  return D3D_OK;
}

// --- devices -----------------------------------------------------------------------------

HRESULT Direct3D9::CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters,
                                IDirect3DDevice9** device) {
  IDirect3DDevice9Ex* created = nullptr;
  const HRESULT result = CreateDeviceEx(adapter, type, window, flags, parameters, nullptr, &created);
  if (device != nullptr) *device = created;
  return result;
}

HRESULT Direct3D9::CreateDeviceEx(UINT adapter, D3DDEVTYPE, HWND window, DWORD, D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX*,
                                  IDirect3DDevice9Ex** device) {
  if (adapter != 0 || parameters == nullptr || device == nullptr) return D3DERR_INVALIDCALL;
  *device = nullptr;
  HWND target = parameters->hDeviceWindow != nullptr ? parameters->hDeviceWindow : window;
  try {
    auto* created = new Device9(this, target, *parameters);
    *device = created;
    return D3D_OK;
  } catch (const std::exception& error) {
    PORT_LOG_ERROR("Vulkan device creation failed: %s", error.what());
    return D3DERR_NOTAVAILABLE;
  }
}

}  // namespace port::d3d9vk

extern "C" HRESULT WINAPI Direct3DCreate9Ex(UINT, IDirect3D9Ex** direct3D) {
  if (direct3D == nullptr) {
    return D3DERR_INVALIDCALL;
  }
  *direct3D = new port::d3d9vk::Direct3D9();
  return D3D_OK;
}
