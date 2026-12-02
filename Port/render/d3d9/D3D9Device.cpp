// IDirect3DDevice9Ex on VkBackend. See D3D9Objects.h.
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <string>

#include "platform/Log.h"
#include "render/d3d9/D3D9Objects.h"

#if !defined(_WIN32)
struct SDL_Window;
namespace port::win32 {
SDL_Window* SdlWindowFromHwnd(HWND window);
bool SetExclusiveFullscreen(HWND window, int width, int height, int refreshRate, bool enable);
}
#endif

namespace port::d3d9vk {

bool WritePng(const char* path, std::uint32_t width, std::uint32_t height, const std::uint32_t* bgra);
void RunInputScript(HWND window, std::uint64_t frame);

namespace {

constexpr std::uint32_t kAbsent = 0xFFFFFFFFu;

// Methods the client never calls.
#define PORT_D3D_UNUSED(name)       \
  do {                              \
    PORT_TODO("IDirect3DDevice9::" name); \
    return D3DERR_INVALIDCALL;      \
  } while (0)

DWORD FloatBits(float value) {
  return std::bit_cast<DWORD>(value);
}

float BitsFloat(DWORD value) {
  return std::bit_cast<float>(value);
}

VkBlendFactor BlendFactor(DWORD value) {
  switch (value) {
    case D3DBLEND_ZERO: return VK_BLEND_FACTOR_ZERO;
    case D3DBLEND_ONE: return VK_BLEND_FACTOR_ONE;
    case D3DBLEND_SRCCOLOR: return VK_BLEND_FACTOR_SRC_COLOR;
    case D3DBLEND_INVSRCCOLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case D3DBLEND_SRCALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
    case D3DBLEND_INVSRCALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    // The back buffer is X8R8G8B8: destination alpha reads as 1.
    case D3DBLEND_DESTALPHA: return VK_BLEND_FACTOR_ONE;
    case D3DBLEND_INVDESTALPHA: return VK_BLEND_FACTOR_ZERO;
    case D3DBLEND_DESTCOLOR: return VK_BLEND_FACTOR_DST_COLOR;
    case D3DBLEND_INVDESTCOLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case D3DBLEND_SRCALPHASAT: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default: return VK_BLEND_FACTOR_ONE;
  }
}

VkBlendOp BlendOp(DWORD value) {
  switch (value) {
    case D3DBLENDOP_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
    case D3DBLENDOP_REVSUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case D3DBLENDOP_MIN: return VK_BLEND_OP_MIN;
    case D3DBLENDOP_MAX: return VK_BLEND_OP_MAX;
    default: return VK_BLEND_OP_ADD;
  }
}

VkSamplerAddressMode AddressMode(DWORD value) {
  switch (value) {
    case D3DTADDRESS_WRAP: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case D3DTADDRESS_MIRROR: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case D3DTADDRESS_BORDER: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  }
}

VkFilter Filter(DWORD value) {
  return value == D3DTEXF_LINEAR || value == D3DTEXF_ANISOTROPIC ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
}

void ColorToFloats(D3DCOLOR color, float* output) {
  output[0] = static_cast<float>((color >> 16) & 255) / 255.0f;
  output[1] = static_cast<float>((color >> 8) & 255) / 255.0f;
  output[2] = static_cast<float>(color & 255) / 255.0f;
  output[3] = static_cast<float>(color >> 24) / 255.0f;
}

Surface9* AsSurface(IDirect3DSurface9* surface) {
  return static_cast<Surface9*>(surface);
}

Texture9* AsTexture(IDirect3DBaseTexture9* texture) {
  return static_cast<Texture9*>(static_cast<IDirect3DTexture9*>(texture));
}

Rect ToRect(CONST RECT* rect, const D3DSURFACE_DESC& desc) {
  if (rect == nullptr) {
    return Rect{0, 0, static_cast<std::int32_t>(desc.Width), static_cast<std::int32_t>(desc.Height)};
  }
  return Rect{rect->left, rect->top, rect->right, rect->bottom};
}

// Fullscreen like Direct3D 9's exclusive mode: the display switches to the
// back buffer's size while the device is fullscreen, and back afterwards.
// Windows: a temporary mode change (CDS_FULLSCREEN), which Windows also undoes
// if the process ends. Linux: SDL's exclusive fullscreen (on Wayland, where
// programs cannot change the mode, SDL scales instead).
bool ApplyDisplayMode(HWND window, const D3DPRESENT_PARAMETERS& parameters, bool fullscreen) {
#if defined(_WIN32)
  if (!fullscreen) {
    return ChangeDisplaySettingsExA(nullptr, nullptr, nullptr, 0, nullptr) == DISP_CHANGE_SUCCESSFUL;
  }
  DEVMODEA mode{};
  mode.dmSize = sizeof(mode);
  mode.dmPelsWidth = parameters.BackBufferWidth;
  mode.dmPelsHeight = parameters.BackBufferHeight;
  mode.dmBitsPerPel = 32;
  mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
  if (parameters.FullScreen_RefreshRateInHz != 0) {
    mode.dmDisplayFrequency = parameters.FullScreen_RefreshRateInHz;
    mode.dmFields |= DM_DISPLAYFREQUENCY;
  }
  LONG result = ChangeDisplaySettingsExA(nullptr, &mode, nullptr, CDS_FULLSCREEN, nullptr);
  if (result != DISP_CHANGE_SUCCESSFUL && (mode.dmFields & DM_DISPLAYFREQUENCY) != 0) {
    mode.dmFields &= ~DM_DISPLAYFREQUENCY;
    result = ChangeDisplaySettingsExA(nullptr, &mode, nullptr, CDS_FULLSCREEN, nullptr);
  }
  if (result != DISP_CHANGE_SUCCESSFUL) {
    PORT_LOG_WARN("Display mode %ux%u not set (ChangeDisplaySettingsEx %ld)", parameters.BackBufferWidth, parameters.BackBufferHeight, result);
    return false;
  }
  // The window covers the switched display.
  SetWindowPos(window, HWND_TOPMOST, 0, 0, static_cast<int>(parameters.BackBufferWidth), static_cast<int>(parameters.BackBufferHeight),
               SWP_NOACTIVATE);
  PORT_LOG_INFO("Fullscreen: display switched to %ux%u", parameters.BackBufferWidth, parameters.BackBufferHeight);
  return true;
#else
  return port::win32::SetExclusiveFullscreen(window, static_cast<int>(parameters.BackBufferWidth), static_cast<int>(parameters.BackBufferHeight),
                                             static_cast<int>(parameters.FullScreen_RefreshRateInHz), fullscreen);
#endif
}

}  // namespace

// --- construction ------------------------------------------------------------------------

Device9::Device9(Direct3D9* parent, HWND window, const D3DPRESENT_PARAMETERS& parameters)
    : parent_(parent), window_(window), parameters_(parameters) {
  parent_->AddRef();
  PresentTarget target;
  const char* headless = std::getenv("RODECOMP_HEADLESS");
  if (headless == nullptr || headless[0] != '1') {
#if defined(_WIN32)
    target.win32Window = window;
#else
    target.sdlWindow = port::win32::SdlWindowFromHwnd(window);
#endif
  }
  backend_ = std::make_unique<VkBackend>(target, parameters.PresentationInterval != D3DPRESENT_INTERVAL_IMMEDIATE);

  // Direct3D 9 default states (documented defaults of each state).
  renderStates_[D3DRS_ZENABLE] = parameters.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
  renderStates_[D3DRS_FILLMODE] = D3DFILL_SOLID;
  renderStates_[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
  renderStates_[D3DRS_ZWRITEENABLE] = TRUE;
  renderStates_[D3DRS_LASTPIXEL] = TRUE;
  renderStates_[D3DRS_SRCBLEND] = D3DBLEND_ONE;
  renderStates_[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
  renderStates_[D3DRS_CULLMODE] = D3DCULL_CCW;
  renderStates_[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
  renderStates_[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
  renderStates_[D3DRS_FOGSTART] = FloatBits(0.0f);
  renderStates_[D3DRS_FOGEND] = FloatBits(1.0f);
  renderStates_[D3DRS_FOGDENSITY] = FloatBits(1.0f);
  renderStates_[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
  renderStates_[D3DRS_STENCILMASK] = 0xFFFFFFFFu;
  renderStates_[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFFu;
  renderStates_[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
  renderStates_[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
  renderStates_[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
  renderStates_[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFFu;
  renderStates_[D3DRS_CLIPPING] = TRUE;
  renderStates_[D3DRS_LIGHTING] = TRUE;
  renderStates_[D3DRS_COLORVERTEX] = TRUE;
  renderStates_[D3DRS_LOCALVIEWER] = TRUE;
  renderStates_[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
  renderStates_[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
  renderStates_[D3DRS_POINTSIZE] = FloatBits(1.0f);
  renderStates_[D3DRS_POINTSIZE_MIN] = FloatBits(1.0f);
  renderStates_[D3DRS_POINTSCALE_A] = FloatBits(1.0f);
  renderStates_[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
  renderStates_[D3DRS_MULTISAMPLEMASK] = 0xFFFFFFFFu;
  renderStates_[D3DRS_POINTSIZE_MAX] = FloatBits(64.0f);
  renderStates_[D3DRS_COLORWRITEENABLE] = 0xF;
  renderStates_[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
  renderStates_[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
  renderStates_[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
  renderStates_[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
  for (DWORD stage = 0; stage < 8; ++stage) {
    stageStates_[stage][D3DTSS_COLOROP] = stage == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
    stageStates_[stage][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
    stageStates_[stage][D3DTSS_COLORARG2] = D3DTA_CURRENT;
    stageStates_[stage][D3DTSS_ALPHAOP] = stage == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
    stageStates_[stage][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
    stageStates_[stage][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
    stageStates_[stage][D3DTSS_TEXCOORDINDEX] = stage;
    samplerStates_[stage][D3DSAMP_ADDRESSU] = D3DTADDRESS_WRAP;
    samplerStates_[stage][D3DSAMP_ADDRESSV] = D3DTADDRESS_WRAP;
    samplerStates_[stage][D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
    samplerStates_[stage][D3DSAMP_MAGFILTER] = D3DTEXF_POINT;
    samplerStates_[stage][D3DSAMP_MINFILTER] = D3DTEXF_POINT;
    samplerStates_[stage][D3DSAMP_MIPFILTER] = D3DTEXF_NONE;
    samplerStates_[stage][D3DSAMP_MAXANISOTROPY] = 1;
  }
  for (D3DMATRIX& matrix : transforms_) {
    matrix._11 = matrix._22 = matrix._33 = matrix._44 = 1.0f;
  }

  CreateSwapChainSurfaces();
  if (!parameters_.Windowed) {
    displayModeChanged_ = ApplyDisplayMode(window_, parameters_, true);
  }

  screenshotPath_ = std::getenv("RODECOMP_SCREENSHOT");
  // RODECOMP_SCREENSHOT_FRAME: one frame number, or several separated by
  // commas (each later one is written to <path>.<frame>.png).
  if (const char* frames = std::getenv("RODECOMP_SCREENSHOT_FRAME")) {
    for (const char* cursor = frames; *cursor != '\0';) {
      char* end = nullptr;
      const std::uint64_t value = std::strtoull(cursor, &end, 10);
      if (end == cursor) break;
      if (value != 0) screenshotFrames_.push_back(value);
      cursor = *end == ',' ? end + 1 : end;
    }
  }
  if (screenshotPath_ != nullptr && screenshotFrames_.empty()) {
    screenshotFrames_.push_back(60);
  }
}

void Device9::CreateSwapChainSurfaces() {
  if (parameters_.BackBufferWidth == 0 || parameters_.BackBufferHeight == 0) {
    RECT client{};
    GetClientRect(window_, &client);
    parameters_.BackBufferWidth = std::max<LONG>(client.right - client.left, 1);
    parameters_.BackBufferHeight = std::max<LONG>(client.bottom - client.top, 1);
  }
  if (parameters_.BackBufferFormat == D3DFMT_UNKNOWN) {
    parameters_.BackBufferFormat = D3DFMT_X8R8G8B8;
  }
  const auto release = [](Surface9*& surface) {
    if (surface != nullptr) {
      surface->Release();
      surface = nullptr;
    }
  };
  release(renderTarget_);
  release(depthStencil_);
  release(backBuffer_);
  release(autoDepth_);
  backBuffer_ = new Surface9(this, parameters_.BackBufferWidth, parameters_.BackBufferHeight, parameters_.BackBufferFormat,
                             D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
  backBuffer_->Image();
  renderTarget_ = backBuffer_;
  renderTarget_->AddRef();
  if (parameters_.EnableAutoDepthStencil) {
    autoDepth_ = new Surface9(this, parameters_.BackBufferWidth, parameters_.BackBufferHeight, parameters_.AutoDepthStencilFormat,
                              D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
    autoDepth_->Image();
    depthStencil_ = autoDepth_;
    depthStencil_->AddRef();
  }
  viewport_ = D3DVIEWPORT9{0, 0, parameters_.BackBufferWidth, parameters_.BackBufferHeight, 0.0f, 1.0f};
  scissor_ = RECT{0, 0, static_cast<LONG>(parameters_.BackBufferWidth), static_cast<LONG>(parameters_.BackBufferHeight)};
}

Device9::~Device9() {
  if (displayModeChanged_) {
    ApplyDisplayMode(window_, parameters_, false);
  }
  backend_.reset();
  parent_->Release();
}

void Device9::ResourceReleased(GpuImage* image) {
  std::lock_guard lock(mutex_);
  backend_->DestroyImage(image);
}

void Device9::ReleasePrivateReference() {
  if (--privateReferences_ == 0 && references_ == 0) {
    delete this;
  }
}

// --- IUnknown ----------------------------------------------------------------------------

HRESULT Device9::QueryInterface(REFIID, void** object) {
  if (object == nullptr) return E_POINTER;
  *object = static_cast<IDirect3DDevice9Ex*>(this);
  AddRef();
  return S_OK;
}

ULONG Device9::AddRef() {
  return ++references_;
}

ULONG Device9::Release() {
  const ULONG count = --references_;
  if (count != 0) {
    return count;
  }
  // Drop the device's own holds; resources the client still owns keep the
  // device (and its Vulkan objects) alive through their private references.
  {
    std::lock_guard lock(mutex_);
    for (IDirect3DBaseTexture9*& texture : textures_) {
      if (texture != nullptr) {
        texture->Release();
        texture = nullptr;
      }
    }
  }
  ++privateReferences_;  // keep `this` alive while releasing the surfaces
  for (Surface9** surface : {&renderTarget_, &depthStencil_, &backBuffer_, &autoDepth_}) {
    if (*surface != nullptr) {
      (*surface)->Release();
      *surface = nullptr;
    }
  }
  ReleasePrivateReference();
  return 0;
}

// --- device information -----------------------------------------------------------------

HRESULT Device9::TestCooperativeLevel() { return D3D_OK; }
UINT Device9::GetAvailableTextureMem() { return 0x7FF00000u; }
HRESULT Device9::EvictManagedResources() { return D3D_OK; }

HRESULT Device9::GetDirect3D(IDirect3D9** direct3D) {
  if (direct3D == nullptr) return D3DERR_INVALIDCALL;
  parent_->AddRef();
  *direct3D = parent_;
  return D3D_OK;
}

HRESULT Device9::GetDeviceCaps(D3DCAPS9* caps) {
  if (caps == nullptr) return D3DERR_INVALIDCALL;
  FillCaps(caps, std::min<std::uint32_t>(backend_->MaxImageDimension(), 8192));
  return D3D_OK;
}

HRESULT Device9::GetDisplayMode(UINT, D3DDISPLAYMODE* mode) {
  return parent_->GetAdapterDisplayMode(0, mode);
}

HRESULT Device9::GetDisplayModeEx(UINT, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) {
  return parent_->GetAdapterDisplayModeEx(0, mode, rotation);
}

HRESULT Device9::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) {
  if (parameters == nullptr) return D3DERR_INVALIDCALL;
  std::memset(parameters, 0, sizeof(*parameters));
  parameters->DeviceType = D3DDEVTYPE_HAL;
  parameters->hFocusWindow = window_;
  parameters->BehaviorFlags = D3DCREATE_HARDWARE_VERTEXPROCESSING;
  return D3D_OK;
}

HRESULT Device9::SetCursorProperties(UINT, UINT, IDirect3DSurface9*) { PORT_D3D_UNUSED("SetCursorProperties"); }
void Device9::SetCursorPosition(int, int, DWORD) {}
BOOL Device9::ShowCursor(BOOL) { return FALSE; }
HRESULT Device9::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**) { PORT_D3D_UNUSED("CreateAdditionalSwapChain"); }
HRESULT Device9::GetSwapChain(UINT, IDirect3DSwapChain9**) { PORT_D3D_UNUSED("GetSwapChain"); }
UINT Device9::GetNumberOfSwapChains() { return 1; }

HRESULT Device9::Reset(D3DPRESENT_PARAMETERS* parameters) {
  return ResetEx(parameters, nullptr);
}

HRESULT Device9::ResetEx(D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX*) {
  if (parameters == nullptr) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  backend_->SetTarget(nullptr, nullptr);
  parameters_ = *parameters;
  CreateSwapChainSurfaces();
  if (!parameters_.Windowed) {
    displayModeChanged_ = ApplyDisplayMode(window_, parameters_, true) || displayModeChanged_;
  } else if (displayModeChanged_) {
    ApplyDisplayMode(window_, parameters_, false);
    displayModeChanged_ = false;
  }
  *parameters = parameters_;
  return D3D_OK;
}

HRESULT Device9::Present(CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*) {
  std::lock_guard lock(mutex_);
  backBuffer_->SyncToGpu();
  const std::uint64_t frame = backend_->FrameNumber() + 1;
  if (const auto found = std::find(screenshotFrames_.begin(), screenshotFrames_.end(), frame);
      screenshotPath_ != nullptr && found != screenshotFrames_.end()) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(parameters_.BackBufferWidth) * parameters_.BackBufferHeight);
    backend_->Read(backBuffer_->Image(), pixels.data());
    const std::string path = found == screenshotFrames_.begin() ? std::string(screenshotPath_)
                                                                : std::string(screenshotPath_) + "." + std::to_string(frame) + ".png";
    if (WritePng(path.c_str(), parameters_.BackBufferWidth, parameters_.BackBufferHeight, pixels.data())) {
      PORT_LOG_INFO("Screenshot of frame %llu written to %s", static_cast<unsigned long long>(frame), path.c_str());
    }
  }
  backend_->Present(backBuffer_->Image());
  RunInputScript(window_, frame);

  // --frames N (RODECOMP_EXIT_AFTER_FRAMES): close the window after N frames.
  static const long long exitAfter = [] {
    const char* value = std::getenv("RODECOMP_EXIT_AFTER_FRAMES");
    return value != nullptr ? std::atoll(value) : 0;
  }();
  if (exitAfter > 0 && static_cast<long long>(frame) == exitAfter) {
    PORT_LOG_INFO("Presented %lld frame(s), closing the window (RODECOMP_EXIT_AFTER_FRAMES)", exitAfter);
    PostMessageA(window_, WM_CLOSE, 0, 0);
  }
  return D3D_OK;
}

HRESULT Device9::PresentEx(CONST RECT* source, CONST RECT* destination, HWND window, CONST RGNDATA* dirty, DWORD) {
  return Present(source, destination, window, dirty);
}

HRESULT Device9::GetBackBuffer(UINT, UINT index, D3DBACKBUFFER_TYPE, IDirect3DSurface9** surface) {
  if (surface == nullptr || index != 0) return D3DERR_INVALIDCALL;
  backBuffer_->AddRef();
  *surface = backBuffer_;
  return D3D_OK;
}

HRESULT Device9::GetRasterStatus(UINT, D3DRASTER_STATUS* status) {
  if (status == nullptr) return D3DERR_INVALIDCALL;
  std::memset(status, 0, sizeof(*status));
  status->InVBlank = TRUE;
  return D3D_OK;
}

HRESULT Device9::SetDialogBoxMode(BOOL) { return D3D_OK; }
void Device9::SetGammaRamp(UINT, DWORD, CONST D3DGAMMARAMP*) {}
void Device9::GetGammaRamp(UINT, D3DGAMMARAMP* ramp) {
  if (ramp != nullptr) {
    for (int index = 0; index < 256; ++index) {
      ramp->red[index] = ramp->green[index] = ramp->blue[index] = static_cast<WORD>(index * 257);
    }
  }
}

// --- resources ---------------------------------------------------------------------------

HRESULT Device9::CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                               IDirect3DTexture9** texture, HANDLE*) {
  if (texture == nullptr || width == 0 || height == 0 || BytesPerPixel(format) == 0) {
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(mutex_);
  *texture = new Texture9(this, width, height, levels, usage, format, pool);
  return D3D_OK;
}

HRESULT Device9::CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9**, HANDLE*) {
  PORT_D3D_UNUSED("CreateVolumeTexture");
}
HRESULT Device9::CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9**, HANDLE*) { PORT_D3D_UNUSED("CreateCubeTexture"); }
HRESULT Device9::CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9**, HANDLE*) { PORT_D3D_UNUSED("CreateVertexBuffer"); }
HRESULT Device9::CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9**, HANDLE*) { PORT_D3D_UNUSED("CreateIndexBuffer"); }

HRESULT Device9::CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9** surface,
                                    HANDLE*) {
  return CreateRenderTargetEx(width, height, format, D3DMULTISAMPLE_NONE, 0, TRUE, surface, nullptr, 0);
}

HRESULT Device9::CreateRenderTargetEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9** surface,
                                      HANDLE*, DWORD) {
  if (surface == nullptr || BytesPerPixel(format) == 0) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  *surface = new Surface9(this, width, height, format, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
  return D3D_OK;
}

HRESULT Device9::CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                           IDirect3DSurface9** surface, HANDLE*) {
  return CreateDepthStencilSurfaceEx(width, height, format, D3DMULTISAMPLE_NONE, 0, FALSE, surface, nullptr, 0);
}

HRESULT Device9::CreateDepthStencilSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                             IDirect3DSurface9** surface, HANDLE*, DWORD) {
  if (surface == nullptr) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  *surface = new Surface9(this, width, height, format, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
  return D3D_OK;
}

HRESULT Device9::CreateOffscreenPlainSurface(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface, HANDLE*) {
  return CreateOffscreenPlainSurfaceEx(width, height, format, pool, surface, nullptr, 0);
}

HRESULT Device9::CreateOffscreenPlainSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface, HANDLE*,
                                               DWORD) {
  if (surface == nullptr || width == 0 || height == 0 || BytesPerPixel(format) == 0) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  *surface = new Surface9(this, width, height, format, 0, pool);
  return D3D_OK;
}

HRESULT Device9::UpdateSurface(IDirect3DSurface9* sourceInterface, CONST RECT* sourceRect, IDirect3DSurface9* destinationInterface,
                               CONST POINT* destinationPoint) {
  Surface9* source = AsSurface(sourceInterface);
  Surface9* destination = AsSurface(destinationInterface);
  if (source == nullptr || destination == nullptr || source->Desc().Format != destination->Desc().Format) {
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(mutex_);
  const Rect from = ToRect(sourceRect, source->Desc());
  const LONG x = destinationPoint != nullptr ? destinationPoint->x : 0;
  const LONG y = destinationPoint != nullptr ? destinationPoint->y : 0;
  const LONG width = std::min<LONG>(from.right - from.left, static_cast<LONG>(destination->Desc().Width) - x);
  const LONG height = std::min<LONG>(from.bottom - from.top, static_cast<LONG>(destination->Desc().Height) - y);
  if (width <= 0 || height <= 0) {
    return D3D_OK;
  }
  source->SyncToCpu();
  destination->SyncToCpu();
  const UINT bytes = BytesPerPixel(source->Desc().Format);
  for (LONG row = 0; row < height; ++row) {
    std::memcpy(destination->Memory() + static_cast<std::size_t>(y + row) * destination->Pitch() + static_cast<std::size_t>(x) * bytes,
                source->Memory() + static_cast<std::size_t>(from.top + row) * source->Pitch() + static_cast<std::size_t>(from.left) * bytes,
                static_cast<std::size_t>(width) * bytes);
  }
  destination->MarkCpuWritten();
  return D3D_OK;
}

HRESULT Device9::UpdateTexture(IDirect3DBaseTexture9* sourceInterface, IDirect3DBaseTexture9* destinationInterface) {
  Texture9* source = AsTexture(sourceInterface);
  Texture9* destination = AsTexture(destinationInterface);
  if (source == nullptr || destination == nullptr) return D3DERR_INVALIDCALL;
  const UINT levels = std::min(source->LevelCount(), destination->LevelCount());
  for (UINT level = 0; level < levels; ++level) {
    UpdateSurface(source->Level(level), nullptr, destination->Level(level), nullptr);
  }
  return D3D_OK;
}

HRESULT Device9::GetRenderTargetData(IDirect3DSurface9* renderTarget, IDirect3DSurface9* destination) {
  return UpdateSurface(renderTarget, nullptr, destination, nullptr);
}

HRESULT Device9::GetFrontBufferData(UINT, IDirect3DSurface9* destination) {
  return UpdateSurface(backBuffer_, nullptr, destination, nullptr);
}

HRESULT Device9::StretchRect(IDirect3DSurface9* sourceInterface, CONST RECT* sourceRect, IDirect3DSurface9* destinationInterface,
                             CONST RECT* destinationRect, D3DTEXTUREFILTERTYPE filter) {
  Surface9* source = AsSurface(sourceInterface);
  Surface9* destination = AsSurface(destinationInterface);
  if (source == nullptr || destination == nullptr) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  source->SyncToGpu();
  destination->SyncToGpu();
  GpuImage* from = source->Image();
  GpuImage* to = destination->Image();
  if (from == nullptr || to == nullptr) {
    return D3DERR_INVALIDCALL;
  }
  backend_->Blit(from, ToRect(sourceRect, source->Desc()), to, ToRect(destinationRect, destination->Desc()), filter != D3DTEXF_POINT && filter != D3DTEXF_NONE);
  destination->MarkGpuWritten();
  return D3D_OK;
}

HRESULT Device9::ColorFill(IDirect3DSurface9* surfaceInterface, CONST RECT* rect, D3DCOLOR color) {
  Surface9* surface = AsSurface(surfaceInterface);
  if (surface == nullptr) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  if (surface->IsRenderTarget()) {
    surface->SyncToGpu();
    backend_->Fill(surface->Image(), ToRect(rect, surface->Desc()), color);
    surface->MarkGpuWritten();
    return D3D_OK;
  }
  surface->SyncToCpu();
  const D3DSURFACE_DESC& desc = surface->Desc();
  const Rect area = ToRect(rect, desc);
  const std::uint32_t packed = PackColor(desc.Format, color);
  const UINT bytes = BytesPerPixel(desc.Format);
  for (std::int32_t y = std::max(area.top, 0); y < std::min<std::int32_t>(area.bottom, desc.Height); ++y) {
    std::uint8_t* row = surface->Memory() + static_cast<std::size_t>(y) * surface->Pitch();
    for (std::int32_t x = std::max(area.left, 0); x < std::min<std::int32_t>(area.right, desc.Width); ++x) {
      std::memcpy(row + static_cast<std::size_t>(x) * bytes, &packed, bytes);
    }
  }
  surface->MarkCpuWritten();
  return D3D_OK;
}

HRESULT Device9::SetRenderTarget(DWORD index, IDirect3DSurface9* surface) {
  if (index != 0 || surface == nullptr) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  surface->AddRef();
  if (renderTarget_ != nullptr) {
    renderTarget_->Release();
  }
  renderTarget_ = AsSurface(surface);
  const D3DSURFACE_DESC& desc = renderTarget_->Desc();
  viewport_ = D3DVIEWPORT9{0, 0, desc.Width, desc.Height, 0.0f, 1.0f};
  return D3D_OK;
}

HRESULT Device9::GetRenderTarget(DWORD index, IDirect3DSurface9** surface) {
  if (index != 0 || surface == nullptr || renderTarget_ == nullptr) return D3DERR_INVALIDCALL;
  renderTarget_->AddRef();
  *surface = renderTarget_;
  return D3D_OK;
}

HRESULT Device9::SetDepthStencilSurface(IDirect3DSurface9* surface) {
  std::lock_guard lock(mutex_);
  if (surface != nullptr) {
    surface->AddRef();
  }
  if (depthStencil_ != nullptr) {
    depthStencil_->Release();
  }
  depthStencil_ = AsSurface(surface);
  return D3D_OK;
}

HRESULT Device9::GetDepthStencilSurface(IDirect3DSurface9** surface) {
  if (surface == nullptr) return D3DERR_INVALIDCALL;
  if (depthStencil_ == nullptr) {
    *surface = nullptr;
    return D3DERR_NOTFOUND;
  }
  depthStencil_->AddRef();
  *surface = depthStencil_;
  return D3D_OK;
}

// --- drawing -----------------------------------------------------------------------------

HRESULT Device9::BeginScene() { return D3D_OK; }
HRESULT Device9::EndScene() { return D3D_OK; }

void Device9::BindTarget() {
  renderTarget_->SyncToGpu();
  backend_->SetTarget(renderTarget_->Image(), depthStencil_ != nullptr ? depthStencil_->Image() : nullptr);
}

HRESULT Device9::Clear(DWORD count, CONST D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) {
  std::lock_guard lock(mutex_);
  if (renderTarget_ == nullptr) return D3DERR_INVALIDCALL;
  BindTarget();
  std::vector<Rect> areas;
  for (DWORD index = 0; rects != nullptr && index < count; ++index) {
    areas.push_back(Rect{rects[index].x1, rects[index].y1, rects[index].x2, rects[index].y2});
  }
  if (rects != nullptr && count != 0 && areas.empty()) {
    return D3D_OK;
  }
  backend_->Clear(areas.data(), static_cast<std::uint32_t>(areas.size()), (flags & D3DCLEAR_TARGET) != 0, color,
                  (flags & D3DCLEAR_ZBUFFER) != 0, z, (flags & D3DCLEAR_STENCIL) != 0, stencil);
  if ((flags & D3DCLEAR_TARGET) != 0) {
    renderTarget_->MarkGpuWritten();
  }
  return D3D_OK;
}

HRESULT Device9::Draw(D3DPRIMITIVETYPE type, UINT primitives, CONST void* data, UINT stride, UINT vertexCount, CONST void* indices,
                      UINT indexCount) {
  if (data == nullptr || primitives == 0 || renderTarget_ == nullptr) {
    return primitives == 0 ? D3D_OK : D3DERR_INVALIDCALL;
  }
  DrawCall draw;
  PipelineState& pipeline = draw.pipeline;

  // Vertex layout from the FVF.
  VertexLayout& layout = pipeline.layout;
  layout.stride = stride;
  std::uint32_t offset = 0;
  switch (fvf_ & D3DFVF_POSITION_MASK) {
    case D3DFVF_XYZRHW: offset = 16; break;
    case D3DFVF_XYZ:
      PORT_TODO("untransformed (D3DFVF_XYZ) vertices");
      offset = 12;
      break;
    default:
      PORT_TODO("FVF position type");
      return D3DERR_INVALIDCALL;
  }
  if ((fvf_ & D3DFVF_NORMAL) != 0) offset += 12;
  if ((fvf_ & D3DFVF_PSIZE) != 0) offset += 4;
  layout.diffuseOffset = (fvf_ & D3DFVF_DIFFUSE) != 0 ? offset : kAbsent;
  if ((fvf_ & D3DFVF_DIFFUSE) != 0) offset += 4;
  layout.specularOffset = (fvf_ & D3DFVF_SPECULAR) != 0 ? offset : kAbsent;
  if ((fvf_ & D3DFVF_SPECULAR) != 0) offset += 4;
  const DWORD texCoordSets = (fvf_ & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
  layout.uv0Offset = texCoordSets >= 1 ? offset : kAbsent;
  layout.uv1Offset = texCoordSets >= 2 ? offset + 8 : kAbsent;

  switch (type) {
    case D3DPT_POINTLIST: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    case D3DPT_LINELIST: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case D3DPT_LINESTRIP: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case D3DPT_TRIANGLESTRIP: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    case D3DPT_TRIANGLEFAN: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN; break;
    default: pipeline.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
  }

  const DWORD* rs = renderStates_;
  pipeline.blend = rs[D3DRS_ALPHABLENDENABLE] != FALSE;
  if (pipeline.blend) {
    pipeline.sourceBlend = BlendFactor(rs[D3DRS_SRCBLEND]);
    pipeline.destinationBlend = BlendFactor(rs[D3DRS_DESTBLEND]);
    if (rs[D3DRS_SRCBLEND] == D3DBLEND_BOTHSRCALPHA) {
      pipeline.sourceBlend = VK_BLEND_FACTOR_SRC_ALPHA;
      pipeline.destinationBlend = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    } else if (rs[D3DRS_SRCBLEND] == D3DBLEND_BOTHINVSRCALPHA) {
      pipeline.sourceBlend = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      pipeline.destinationBlend = VK_BLEND_FACTOR_SRC_ALPHA;
    }
    pipeline.blendOp = BlendOp(rs[D3DRS_BLENDOP]);
  }
  pipeline.depthTest = rs[D3DRS_ZENABLE] != D3DZB_FALSE && depthStencil_ != nullptr;
  pipeline.depthWrite = pipeline.depthTest && rs[D3DRS_ZWRITEENABLE] != FALSE;
  pipeline.depthCompare = static_cast<VkCompareOp>(std::clamp<DWORD>(rs[D3DRS_ZFUNC], 1, 8) - 1);
  pipeline.cullMode = rs[D3DRS_CULLMODE] == D3DCULL_CW ? VK_CULL_MODE_FRONT_BIT
                      : rs[D3DRS_CULLMODE] == D3DCULL_CCW ? VK_CULL_MODE_BACK_BIT
                                                          : VK_CULL_MODE_NONE;
  pipeline.colorWriteMask = rs[D3DRS_COLORWRITEENABLE] & 0xF;

  // Fixed-function constants.
  FixedFunctionConstants& constants = draw.constants;
  const D3DSURFACE_DESC& target = renderTarget_->Desc();
  constants.targetWidth = static_cast<float>(target.Width);
  constants.targetHeight = static_cast<float>(target.Height);
  constants.alphaReference = static_cast<float>(rs[D3DRS_ALPHAREF] & 255) / 255.0f;
  for (int stage = 0; stage < 2; ++stage) {
    const DWORD* state = stageStates_[stage];
    constants.stages[stage * 2] = (state[D3DTSS_COLOROP] & 0xFF) | ((state[D3DTSS_COLORARG1] & 0xFF) << 8) |
                                  ((state[D3DTSS_COLORARG2] & 0xFF) << 16);
    constants.stages[stage * 2 + 1] = (state[D3DTSS_ALPHAOP] & 0xFF) | ((state[D3DTSS_ALPHAARG1] & 0xFF) << 8) |
                                      ((state[D3DTSS_ALPHAARG2] & 0xFF) << 16);
  }
  std::uint32_t flags = 0;
  if (rs[D3DRS_ALPHATESTENABLE] != FALSE) {
    flags |= kFlagAlphaTest | ((rs[D3DRS_ALPHAFUNC] & 0xF) << kFlagAlphaFuncShift);
  }
  if (rs[D3DRS_FOGENABLE] != FALSE && (rs[D3DRS_FOGVERTEXMODE] != D3DFOG_NONE || rs[D3DRS_FOGTABLEMODE] != D3DFOG_NONE)) {
    flags |= kFlagFog;
  }
  if ((stageStates_[0][D3DTSS_TEXCOORDINDEX] & 0xFFFF) == 1) flags |= kFlagStage0Uv1;
  if ((stageStates_[1][D3DTSS_TEXCOORDINDEX] & 0xFFFF) == 1) flags |= kFlagStage1Uv1;
  if (layout.diffuseOffset != kAbsent) flags |= kFlagHasDiffuse;
  if (layout.specularOffset != kAbsent) flags |= kFlagHasSpecular;
  if (rs[D3DRS_SPECULARENABLE] != FALSE) flags |= kFlagSpecularAdd;
  ColorToFloats(rs[D3DRS_FOGCOLOR], constants.fogColor);
  ColorToFloats(rs[D3DRS_TEXTUREFACTOR], constants.textureFactor);

  for (int stage = 0; stage < 2; ++stage) {
    if (textures_[stage] != nullptr) {
      draw.textures[stage] = AsTexture(textures_[stage])->PrepareForSampling();
      if (draw.textures[stage] != nullptr) {
        flags |= stage == 0 ? kFlagTexture0 : kFlagTexture1;
      }
    }
    const DWORD* sampler = samplerStates_[stage];
    SamplerDesc& desc = draw.samplers[stage];
    desc.minFilter = Filter(sampler[D3DSAMP_MINFILTER]);
    desc.magFilter = Filter(sampler[D3DSAMP_MAGFILTER]);
    desc.addressU = AddressMode(sampler[D3DSAMP_ADDRESSU]);
    desc.addressV = AddressMode(sampler[D3DSAMP_ADDRESSV]);
    const DWORD border = sampler[D3DSAMP_BORDERCOLOR];
    desc.border = (border >> 24) == 0         ? VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK
                  : (border & 0xFFFFFF) == 0  ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK
                                              : VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
  }
  constants.flags = flags;
  draw.vertices = data;
  draw.vertexCount = vertexCount;
  draw.indices = static_cast<const std::uint16_t*>(indices);
  draw.indexCount = indexCount;
  BindTarget();
  backend_->Draw(draw);
  renderTarget_->MarkGpuWritten();
  return D3D_OK;
}

namespace {
UINT VertexCount(D3DPRIMITIVETYPE type, UINT primitives) {
  switch (type) {
    case D3DPT_POINTLIST: return primitives;
    case D3DPT_LINELIST: return primitives * 2;
    case D3DPT_LINESTRIP: return primitives + 1;
    case D3DPT_TRIANGLELIST: return primitives * 3;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN: return primitives + 2;
    default: return 0;
  }
}
}  // namespace

HRESULT Device9::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitives, CONST void* data, UINT stride) {
  std::lock_guard lock(mutex_);
  return Draw(type, primitives, data, stride, VertexCount(type, primitives), nullptr, 0);
}

HRESULT Device9::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT primitives, CONST void* indices,
                                        D3DFORMAT indexFormat, CONST void* data, UINT stride) {
  if (indexFormat != D3DFMT_INDEX16) {
    PORT_TODO("32-bit indices");
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(mutex_);
  // Indices address the vertex data from its start.
  return Draw(type, primitives, data, stride, minIndex + vertices, indices, VertexCount(type, primitives));
}

HRESULT Device9::DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT) { PORT_D3D_UNUSED("DrawPrimitive"); }
HRESULT Device9::DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) { PORT_D3D_UNUSED("DrawIndexedPrimitive"); }

// --- state -------------------------------------------------------------------------------

HRESULT Device9::SetTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX* matrix) {
  if (matrix == nullptr || static_cast<UINT>(state) >= 512) return D3DERR_INVALIDCALL;
  transforms_[state] = *matrix;
  return D3D_OK;
}

HRESULT Device9::GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* matrix) {
  if (matrix == nullptr || static_cast<UINT>(state) >= 512) return D3DERR_INVALIDCALL;
  *matrix = transforms_[state];
  return D3D_OK;
}

HRESULT Device9::MultiplyTransform(D3DTRANSFORMSTATETYPE, CONST D3DMATRIX*) { PORT_D3D_UNUSED("MultiplyTransform"); }

HRESULT Device9::SetViewport(CONST D3DVIEWPORT9* viewport) {
  if (viewport == nullptr) return D3DERR_INVALIDCALL;
  if (viewport->X != 0 || viewport->Y != 0) {
    PORT_TODO("SetViewport with an offset");
  }
  viewport_ = *viewport;
  return D3D_OK;
}

HRESULT Device9::GetViewport(D3DVIEWPORT9* viewport) {
  if (viewport == nullptr) return D3DERR_INVALIDCALL;
  *viewport = viewport_;
  return D3D_OK;
}

HRESULT Device9::SetMaterial(CONST D3DMATERIAL9* material) {
  if (material == nullptr) return D3DERR_INVALIDCALL;
  material_ = *material;
  return D3D_OK;
}

HRESULT Device9::GetMaterial(D3DMATERIAL9* material) {
  if (material == nullptr) return D3DERR_INVALIDCALL;
  *material = material_;
  return D3D_OK;
}

// Lights have no effect on pretransformed vertices; they are only stored.
HRESULT Device9::SetLight(DWORD index, CONST D3DLIGHT9* light) {
  if (light == nullptr || index >= 8) return D3DERR_INVALIDCALL;
  lights_[index] = *light;
  return D3D_OK;
}

HRESULT Device9::GetLight(DWORD index, D3DLIGHT9* light) {
  if (light == nullptr || index >= 8) return D3DERR_INVALIDCALL;
  *light = lights_[index];
  return D3D_OK;
}

HRESULT Device9::LightEnable(DWORD index, BOOL enable) {
  if (index >= 8) return D3DERR_INVALIDCALL;
  lightEnabled_[index] = enable;
  return D3D_OK;
}

HRESULT Device9::GetLightEnable(DWORD index, BOOL* enable) {
  if (enable == nullptr || index >= 8) return D3DERR_INVALIDCALL;
  *enable = lightEnabled_[index];
  return D3D_OK;
}

HRESULT Device9::SetClipPlane(DWORD, CONST float*) { PORT_D3D_UNUSED("SetClipPlane"); }
HRESULT Device9::GetClipPlane(DWORD, float*) { PORT_D3D_UNUSED("GetClipPlane"); }

HRESULT Device9::SetRenderState(D3DRENDERSTATETYPE state, DWORD value) {
  if (static_cast<UINT>(state) >= 256) return D3DERR_INVALIDCALL;
  renderStates_[state] = value;
  return D3D_OK;
}

HRESULT Device9::GetRenderState(D3DRENDERSTATETYPE state, DWORD* value) {
  if (value == nullptr || static_cast<UINT>(state) >= 256) return D3DERR_INVALIDCALL;
  *value = renderStates_[state];
  return D3D_OK;
}

HRESULT Device9::CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9**) { PORT_D3D_UNUSED("CreateStateBlock"); }
HRESULT Device9::BeginStateBlock() { PORT_D3D_UNUSED("BeginStateBlock"); }
HRESULT Device9::EndStateBlock(IDirect3DStateBlock9**) { PORT_D3D_UNUSED("EndStateBlock"); }
HRESULT Device9::SetClipStatus(CONST D3DCLIPSTATUS9*) { PORT_D3D_UNUSED("SetClipStatus"); }
HRESULT Device9::GetClipStatus(D3DCLIPSTATUS9*) { PORT_D3D_UNUSED("GetClipStatus"); }

HRESULT Device9::GetTexture(DWORD stage, IDirect3DBaseTexture9** texture) {
  if (texture == nullptr || stage >= 8) return D3DERR_INVALIDCALL;
  *texture = textures_[stage];
  if (*texture != nullptr) {
    (*texture)->AddRef();
  }
  return D3D_OK;
}

HRESULT Device9::SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) {
  if (stage >= 8) return D3DERR_INVALIDCALL;
  std::lock_guard lock(mutex_);
  if (texture != nullptr) {
    texture->AddRef();
  }
  if (textures_[stage] != nullptr) {
    textures_[stage]->Release();
  }
  textures_[stage] = texture;
  return D3D_OK;
}

HRESULT Device9::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) {
  if (value == nullptr || stage >= 8 || static_cast<UINT>(type) >= 33) return D3DERR_INVALIDCALL;
  *value = stageStates_[stage][type];
  return D3D_OK;
}

HRESULT Device9::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) {
  if (stage >= 8 || static_cast<UINT>(type) >= 33) return D3DERR_INVALIDCALL;
  stageStates_[stage][type] = value;
  return D3D_OK;
}

HRESULT Device9::GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) {
  if (value == nullptr || sampler >= 8 || static_cast<UINT>(type) >= 14) return D3DERR_INVALIDCALL;
  *value = samplerStates_[sampler][type];
  return D3D_OK;
}

HRESULT Device9::SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) {
  if (sampler >= 8 || static_cast<UINT>(type) >= 14) return D3DERR_INVALIDCALL;
  samplerStates_[sampler][type] = value;
  return D3D_OK;
}

HRESULT Device9::ValidateDevice(DWORD* passes) {
  if (passes != nullptr) *passes = 1;
  return D3D_OK;
}

HRESULT Device9::SetPaletteEntries(UINT, CONST PALETTEENTRY*) { PORT_D3D_UNUSED("SetPaletteEntries"); }
HRESULT Device9::GetPaletteEntries(UINT, PALETTEENTRY*) { PORT_D3D_UNUSED("GetPaletteEntries"); }
HRESULT Device9::SetCurrentTexturePalette(UINT) { PORT_D3D_UNUSED("SetCurrentTexturePalette"); }
HRESULT Device9::GetCurrentTexturePalette(UINT*) { PORT_D3D_UNUSED("GetCurrentTexturePalette"); }

HRESULT Device9::SetScissorRect(CONST RECT* rect) {
  if (rect == nullptr) return D3DERR_INVALIDCALL;
  scissor_ = *rect;
  return D3D_OK;
}

HRESULT Device9::GetScissorRect(RECT* rect) {
  if (rect == nullptr) return D3DERR_INVALIDCALL;
  *rect = scissor_;
  return D3D_OK;
}

HRESULT Device9::SetSoftwareVertexProcessing(BOOL) { return D3D_OK; }
BOOL Device9::GetSoftwareVertexProcessing() { return FALSE; }
HRESULT Device9::SetNPatchMode(float) { return D3D_OK; }
float Device9::GetNPatchMode() { return 0.0f; }

HRESULT Device9::ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer9*, IDirect3DVertexDeclaration9*, DWORD) {
  PORT_D3D_UNUSED("ProcessVertices");
}
HRESULT Device9::CreateVertexDeclaration(CONST D3DVERTEXELEMENT9*, IDirect3DVertexDeclaration9**) { PORT_D3D_UNUSED("CreateVertexDeclaration"); }
HRESULT Device9::SetVertexDeclaration(IDirect3DVertexDeclaration9*) { PORT_D3D_UNUSED("SetVertexDeclaration"); }
HRESULT Device9::GetVertexDeclaration(IDirect3DVertexDeclaration9**) { PORT_D3D_UNUSED("GetVertexDeclaration"); }

HRESULT Device9::SetFVF(DWORD fvf) {
  fvf_ = fvf;
  return D3D_OK;
}

HRESULT Device9::GetFVF(DWORD* fvf) {
  if (fvf == nullptr) return D3DERR_INVALIDCALL;
  *fvf = fvf_;
  return D3D_OK;
}

HRESULT Device9::CreateVertexShader(CONST DWORD*, IDirect3DVertexShader9**) { PORT_D3D_UNUSED("CreateVertexShader"); }
HRESULT Device9::SetVertexShader(IDirect3DVertexShader9* shader) { return shader == nullptr ? D3D_OK : D3DERR_INVALIDCALL; }
HRESULT Device9::GetVertexShader(IDirect3DVertexShader9** shader) {
  if (shader == nullptr) return D3DERR_INVALIDCALL;
  *shader = nullptr;
  return D3D_OK;
}
HRESULT Device9::SetVertexShaderConstantF(UINT, CONST float*, UINT) { PORT_D3D_UNUSED("SetVertexShaderConstantF"); }
HRESULT Device9::GetVertexShaderConstantF(UINT, float*, UINT) { PORT_D3D_UNUSED("GetVertexShaderConstantF"); }
HRESULT Device9::SetVertexShaderConstantI(UINT, CONST int*, UINT) { PORT_D3D_UNUSED("SetVertexShaderConstantI"); }
HRESULT Device9::GetVertexShaderConstantI(UINT, int*, UINT) { PORT_D3D_UNUSED("GetVertexShaderConstantI"); }
HRESULT Device9::SetVertexShaderConstantB(UINT, CONST BOOL*, UINT) { PORT_D3D_UNUSED("SetVertexShaderConstantB"); }
HRESULT Device9::GetVertexShaderConstantB(UINT, BOOL*, UINT) { PORT_D3D_UNUSED("GetVertexShaderConstantB"); }
HRESULT Device9::SetStreamSource(UINT, IDirect3DVertexBuffer9*, UINT, UINT) { PORT_D3D_UNUSED("SetStreamSource"); }
HRESULT Device9::GetStreamSource(UINT, IDirect3DVertexBuffer9**, UINT*, UINT*) { PORT_D3D_UNUSED("GetStreamSource"); }
HRESULT Device9::SetStreamSourceFreq(UINT, UINT) { PORT_D3D_UNUSED("SetStreamSourceFreq"); }
HRESULT Device9::GetStreamSourceFreq(UINT, UINT*) { PORT_D3D_UNUSED("GetStreamSourceFreq"); }
HRESULT Device9::SetIndices(IDirect3DIndexBuffer9*) { PORT_D3D_UNUSED("SetIndices"); }
HRESULT Device9::GetIndices(IDirect3DIndexBuffer9**) { PORT_D3D_UNUSED("GetIndices"); }
HRESULT Device9::CreatePixelShader(CONST DWORD*, IDirect3DPixelShader9**) { PORT_D3D_UNUSED("CreatePixelShader"); }
HRESULT Device9::SetPixelShader(IDirect3DPixelShader9* shader) { return shader == nullptr ? D3D_OK : D3DERR_INVALIDCALL; }
HRESULT Device9::GetPixelShader(IDirect3DPixelShader9** shader) {
  if (shader == nullptr) return D3DERR_INVALIDCALL;
  *shader = nullptr;
  return D3D_OK;
}
HRESULT Device9::SetPixelShaderConstantF(UINT, CONST float*, UINT) { PORT_D3D_UNUSED("SetPixelShaderConstantF"); }
HRESULT Device9::GetPixelShaderConstantF(UINT, float*, UINT) { PORT_D3D_UNUSED("GetPixelShaderConstantF"); }
HRESULT Device9::SetPixelShaderConstantI(UINT, CONST int*, UINT) { PORT_D3D_UNUSED("SetPixelShaderConstantI"); }
HRESULT Device9::GetPixelShaderConstantI(UINT, int*, UINT) { PORT_D3D_UNUSED("GetPixelShaderConstantI"); }
HRESULT Device9::SetPixelShaderConstantB(UINT, CONST BOOL*, UINT) { PORT_D3D_UNUSED("SetPixelShaderConstantB"); }
HRESULT Device9::GetPixelShaderConstantB(UINT, BOOL*, UINT) { PORT_D3D_UNUSED("GetPixelShaderConstantB"); }
HRESULT Device9::DrawRectPatch(UINT, CONST float*, CONST D3DRECTPATCH_INFO*) { PORT_D3D_UNUSED("DrawRectPatch"); }
HRESULT Device9::DrawTriPatch(UINT, CONST float*, CONST D3DTRIPATCH_INFO*) { PORT_D3D_UNUSED("DrawTriPatch"); }
HRESULT Device9::DeletePatch(UINT) { PORT_D3D_UNUSED("DeletePatch"); }
HRESULT Device9::CreateQuery(D3DQUERYTYPE, IDirect3DQuery9**) { PORT_D3D_UNUSED("CreateQuery"); }

// --- IDirect3DDevice9Ex ------------------------------------------------------------------

HRESULT Device9::SetConvolutionMonoKernel(UINT, UINT, float*, float*) { PORT_D3D_UNUSED("SetConvolutionMonoKernel"); }
HRESULT Device9::ComposeRects(IDirect3DSurface9*, IDirect3DSurface9*, IDirect3DVertexBuffer9*, UINT, IDirect3DVertexBuffer9*, D3DCOMPOSERECTSOP,
                              int, int) {
  PORT_D3D_UNUSED("ComposeRects");
}
HRESULT Device9::GetGPUThreadPriority(INT* priority) {
  if (priority == nullptr) return D3DERR_INVALIDCALL;
  *priority = 0;
  return D3D_OK;
}
HRESULT Device9::SetGPUThreadPriority(INT) { return D3D_OK; }
HRESULT Device9::WaitForVBlank(UINT) { return D3D_OK; }
HRESULT Device9::CheckResourceResidency(IDirect3DResource9**, UINT32) { return D3D_OK; }
HRESULT Device9::SetMaximumFrameLatency(UINT) { return D3D_OK; }
HRESULT Device9::GetMaximumFrameLatency(UINT* latency) {
  if (latency == nullptr) return D3DERR_INVALIDCALL;
  *latency = 2;
  return D3D_OK;
}
HRESULT Device9::CheckDeviceState(HWND) { return D3D_OK; }

}  // namespace port::d3d9vk
