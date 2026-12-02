// Pixel formats, IDirect3DSurface9 and IDirect3DTexture9. See D3D9Objects.h.
#include <algorithm>
#include <cstring>

#include "platform/Log.h"
#include "render/d3d9/D3D9Objects.h"

#ifndef BI_BITFIELDS
#define BI_BITFIELDS 3
#endif

namespace port::d3d9vk {

// --- pixel formats -------------------------------------------------------------------

UINT BytesPerPixel(D3DFORMAT format) {
  switch (format) {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
      return 4;
    case D3DFMT_R5G6B5:
    case D3DFMT_X1R5G5B5:
    case D3DFMT_A1R5G5B5:
    case D3DFMT_A4R4G4B4:
      return 2;
    default:
      return 0;
  }
}

namespace {

std::uint32_t Expand5(std::uint32_t value) {
  return (value << 3) | (value >> 2);
}

std::uint32_t Expand6(std::uint32_t value) {
  return (value << 2) | (value >> 4);
}

std::uint32_t Bgra(std::uint32_t a, std::uint32_t r, std::uint32_t g, std::uint32_t b) {
  return (a << 24) | (r << 16) | (g << 8) | b;
}

}  // namespace

void ToBgra(D3DFORMAT format, const void* source, std::uint32_t* destination, UINT count) {
  // BGRA8 in memory is A8R8G8B8 as a little-endian 32-bit value.
  const auto* words = static_cast<const std::uint16_t*>(source);
  const auto* dwords = static_cast<const std::uint32_t*>(source);
  switch (format) {
    case D3DFMT_A8R8G8B8:
      std::memcpy(destination, source, count * 4u);
      break;
    case D3DFMT_X8R8G8B8:
      for (UINT index = 0; index < count; ++index) destination[index] = dwords[index] | 0xFF000000u;
      break;
    case D3DFMT_R5G6B5:
      for (UINT index = 0; index < count; ++index) {
        const std::uint32_t p = words[index];
        destination[index] = Bgra(255, Expand5(p >> 11), Expand6((p >> 5) & 63), Expand5(p & 31));
      }
      break;
    case D3DFMT_X1R5G5B5:
    case D3DFMT_A1R5G5B5:
      for (UINT index = 0; index < count; ++index) {
        const std::uint32_t p = words[index];
        const std::uint32_t alpha = format == D3DFMT_X1R5G5B5 || (p & 0x8000) != 0 ? 255 : 0;
        destination[index] = Bgra(alpha, Expand5((p >> 10) & 31), Expand5((p >> 5) & 31), Expand5(p & 31));
      }
      break;
    case D3DFMT_A4R4G4B4:
      for (UINT index = 0; index < count; ++index) {
        const std::uint32_t p = words[index];
        destination[index] = Bgra(((p >> 12) & 15) * 17, ((p >> 8) & 15) * 17, ((p >> 4) & 15) * 17, (p & 15) * 17);
      }
      break;
    default:
      std::memset(destination, 0, count * 4u);
      break;
  }
}

std::uint32_t PackColor(D3DFORMAT format, D3DCOLOR color) {
  const std::uint32_t a = color >> 24;
  const std::uint32_t r = (color >> 16) & 255;
  const std::uint32_t g = (color >> 8) & 255;
  const std::uint32_t b = color & 255;
  switch (format) {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
      return color;
    case D3DFMT_R5G6B5:
      return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    case D3DFMT_X1R5G5B5:
    case D3DFMT_A1R5G5B5:
      return (a >= 128 ? 0x8000u : 0u) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
    case D3DFMT_A4R4G4B4:
      return ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
    default:
      return 0;
  }
}

void FromBgra(D3DFORMAT format, const std::uint32_t* source, void* destination, UINT count) {
  if (BytesPerPixel(format) == 4) {
    std::memcpy(destination, source, count * 4u);
    return;
  }
  auto* words = static_cast<std::uint16_t*>(destination);
  for (UINT index = 0; index < count; ++index) {
    words[index] = static_cast<std::uint16_t>(PackColor(format, source[index]));
  }
}

// --- Surface9 ------------------------------------------------------------------------

Surface9::Surface9(Device9* device, UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool) : device_(device) {
  desc_.Format = format;
  desc_.Type = D3DRTYPE_SURFACE;
  desc_.Usage = usage;
  desc_.Pool = pool;
  desc_.MultiSampleType = D3DMULTISAMPLE_NONE;
  desc_.Width = width;
  desc_.Height = height;
  device_->AddPrivateReference();
  Allocate();
}

Surface9::Surface9(Device9* device, Texture9* container, UINT level, UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool)
    : device_(device), container_(container), level_(level) {
  desc_.Format = format;
  desc_.Type = D3DRTYPE_SURFACE;
  desc_.Usage = usage;
  desc_.Pool = pool;
  desc_.MultiSampleType = D3DMULTISAMPLE_NONE;
  desc_.Width = width;
  desc_.Height = height;
  Allocate();
}

void Surface9::Allocate() {
  if (IsDepth()) {
    return;
  }
  // Rows are 4-byte aligned, like a GDI DIB section of the same format, so
  // GetDC can copy rows one to one.
  pitch_ = (desc_.Width * BytesPerPixel(desc_.Format) + 3u) & ~3u;
  memory_.assign(static_cast<std::size_t>(pitch_) * desc_.Height, 0);
}

Surface9::~Surface9() {
  if (dc_ != nullptr) {
    ReleaseDC(dc_);
  }
  if (image_ != nullptr) {
    device_->ResourceReleased(image_);
  }
}

HRESULT Surface9::QueryInterface(REFIID, void** object) {
  if (object == nullptr) {
    return E_POINTER;
  }
  *object = static_cast<IDirect3DSurface9*>(this);
  AddRef();
  return S_OK;
}

ULONG Surface9::AddRef() {
  if (container_ != nullptr) {
    return container_->AddRef();
  }
  return ++references_;
}

ULONG Surface9::Release() {
  if (container_ != nullptr) {
    return container_->Release();
  }
  const ULONG count = --references_;
  if (count == 0) {
    Device9* device = device_;
    {
      std::lock_guard lock(device->Mutex());
      delete this;
    }
    device->ReleasePrivateReference();
  }
  return count;
}

HRESULT Surface9::GetDevice(IDirect3DDevice9** device) {
  if (device == nullptr) return D3DERR_INVALIDCALL;
  device_->AddRef();
  *device = device_;
  return D3D_OK;
}

HRESULT Surface9::SetPrivateData(REFGUID, CONST void*, DWORD, DWORD) { return D3DERR_INVALIDCALL; }
HRESULT Surface9::GetPrivateData(REFGUID, void*, DWORD*) { return D3DERR_NOTFOUND; }
HRESULT Surface9::FreePrivateData(REFGUID) { return D3DERR_NOTFOUND; }
DWORD Surface9::SetPriority(DWORD) { return 0; }
DWORD Surface9::GetPriority() { return 0; }
void Surface9::PreLoad() {}
D3DRESOURCETYPE Surface9::GetType() { return D3DRTYPE_SURFACE; }

HRESULT Surface9::GetContainer(REFIID riid, void** container) {
  if (container == nullptr) return D3DERR_INVALIDCALL;
  if (container_ != nullptr) {
    return container_->QueryInterface(riid, container);
  }
  return device_->QueryInterface(riid, container);
}

HRESULT Surface9::GetDesc(D3DSURFACE_DESC* description) {
  if (description == nullptr) return D3DERR_INVALIDCALL;
  *description = desc_;
  return D3D_OK;
}

GpuImage* Surface9::Image() {
  if (container_ != nullptr) {
    return level_ == 0 ? container_->Image() : nullptr;
  }
  if (image_ == nullptr && desc_.Pool != D3DPOOL_SYSTEMMEM) {
    image_ = device_->Backend().CreateImage(desc_.Width, desc_.Height,
                                            IsDepth() ? ImageUsage::Depth : IsRenderTarget() ? ImageUsage::RenderTarget : ImageUsage::Texture);
  }
  return image_;
}

void Surface9::SyncToGpu() {
  if (!gpuDirty_ || IsDepth()) {
    return;
  }
  GpuImage* image = Image();
  if (image == nullptr) {
    return;
  }
  std::vector<std::uint32_t> pixels(static_cast<std::size_t>(desc_.Width) * desc_.Height);
  for (UINT row = 0; row < desc_.Height; ++row) {
    ToBgra(desc_.Format, memory_.data() + static_cast<std::size_t>(row) * pitch_, pixels.data() + static_cast<std::size_t>(row) * desc_.Width,
           desc_.Width);
  }
  device_->Backend().Upload(image, Rect{0, 0, static_cast<std::int32_t>(desc_.Width), static_cast<std::int32_t>(desc_.Height)},
                            pixels.data(), desc_.Width * 4);
  gpuDirty_ = false;
}

void Surface9::SyncToCpu() {
  if (cpuValid_ || IsDepth()) {
    return;
  }
  GpuImage* image = Image();
  if (image != nullptr) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(desc_.Width) * desc_.Height);
    device_->Backend().Read(image, pixels.data());
    for (UINT row = 0; row < desc_.Height; ++row) {
      FromBgra(desc_.Format, pixels.data() + static_cast<std::size_t>(row) * desc_.Width,
               memory_.data() + static_cast<std::size_t>(row) * pitch_, desc_.Width);
    }
  }
  cpuValid_ = true;
}

HRESULT Surface9::LockRect(D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) {
  if (locked == nullptr || IsDepth()) {
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(device_->Mutex());
  SyncToCpu();
  const UINT left = rect != nullptr ? static_cast<UINT>(std::max<LONG>(rect->left, 0)) : 0;
  const UINT top = rect != nullptr ? static_cast<UINT>(std::max<LONG>(rect->top, 0)) : 0;
  locked->Pitch = static_cast<INT>(pitch_);
  locked->pBits = memory_.data() + static_cast<std::size_t>(top) * pitch_ + static_cast<std::size_t>(left) * BytesPerPixel(desc_.Format);
  lockFlags_ = flags;
  return D3D_OK;
}

HRESULT Surface9::UnlockRect() {
  if ((lockFlags_ & D3DLOCK_READONLY) == 0) {
    MarkCpuWritten();
  }
  lockFlags_ = 0;
  return D3D_OK;
}

HRESULT Surface9::GetDC(HDC* dc) {
  if (dc == nullptr || IsDepth() || dc_ != nullptr) {
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(device_->Mutex());
  SyncToCpu();
  // A DIB section in the surface's own pixel layout, like Direct3D's GetDC:
  // GDI draws into it, ReleaseDC copies the pixels back.
  struct {
    BITMAPINFOHEADER header;
    DWORD masks[3];
  } info{};
  const UINT bytes = BytesPerPixel(desc_.Format);
  info.header.biSize = sizeof(BITMAPINFOHEADER);
  info.header.biWidth = static_cast<LONG>(desc_.Width);
  info.header.biHeight = -static_cast<LONG>(desc_.Height);
  info.header.biPlanes = 1;
  info.header.biBitCount = static_cast<WORD>(bytes * 8);
  if (bytes == 2) {
    info.header.biCompression = BI_BITFIELDS;
    if (desc_.Format == D3DFMT_R5G6B5) {
      info.masks[0] = 0xF800;
      info.masks[1] = 0x07E0;
      info.masks[2] = 0x001F;
    } else if (desc_.Format == D3DFMT_A4R4G4B4) {
      info.masks[0] = 0x0F00;
      info.masks[1] = 0x00F0;
      info.masks[2] = 0x000F;
    } else {
      info.masks[0] = 0x7C00;
      info.masks[1] = 0x03E0;
      info.masks[2] = 0x001F;
    }
  } else {
    info.header.biCompression = BI_RGB;
  }
  HDC memoryDc = CreateCompatibleDC(nullptr);
  if (memoryDc == nullptr) {
    return D3DERR_INVALIDCALL;
  }
  void* bits = nullptr;
  HBITMAP dib = CreateDIBSection(memoryDc, reinterpret_cast<const BITMAPINFO*>(&info), DIB_RGB_COLORS, &bits, nullptr, 0);
  if (dib == nullptr || bits == nullptr) {
    DeleteDC(memoryDc);
    return D3DERR_INVALIDCALL;
  }
  std::memcpy(bits, memory_.data(), memory_.size());
  previousBitmap_ = SelectObject(memoryDc, dib);
  dc_ = memoryDc;
  dib_ = dib;
  dibBits_ = bits;
  *dc = memoryDc;
  return D3D_OK;
}

HRESULT Surface9::ReleaseDC(HDC dc) {
  if (dc == nullptr || dc != dc_) {
    return D3DERR_INVALIDCALL;
  }
  std::lock_guard lock(device_->Mutex());
#if defined(_WIN32)
  GdiFlush();
#endif
  std::memcpy(memory_.data(), dibBits_, memory_.size());
  SelectObject(dc_, previousBitmap_);
  DeleteObject(dib_);
  DeleteDC(dc_);
  dc_ = nullptr;
  dib_ = nullptr;
  dibBits_ = nullptr;
  previousBitmap_ = nullptr;
  MarkCpuWritten();
  return D3D_OK;
}

// --- Texture9 ------------------------------------------------------------------------

Texture9::Texture9(Device9* device, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
    : device_(device), pool_(pool), usage_(usage) {
  device_->AddPrivateReference();
  UINT count = levels;
  if ((usage & D3DUSAGE_AUTOGENMIPMAP) != 0) {
    count = 1;
  } else if (count == 0) {
    count = 1;
    for (UINT size = std::max(width, height); size > 1; size >>= 1) {
      ++count;
    }
  }
  for (UINT level = 0; level < count; ++level) {
    levels_.push_back(std::make_unique<Surface9>(device, this, level, std::max(width >> level, 1u), std::max(height >> level, 1u), format,
                                                 usage, pool));
  }
}

Texture9::~Texture9() {
  levels_.clear();
  if (image_ != nullptr) {
    device_->ResourceReleased(image_);
  }
}

HRESULT Texture9::QueryInterface(REFIID, void** object) {
  if (object == nullptr) {
    return E_POINTER;
  }
  *object = static_cast<IDirect3DTexture9*>(this);
  AddRef();
  return S_OK;
}

ULONG Texture9::AddRef() {
  return ++references_;
}

ULONG Texture9::Release() {
  const ULONG count = --references_;
  if (count == 0) {
    Device9* device = device_;
    {
      std::lock_guard lock(device->Mutex());
      delete this;
    }
    device->ReleasePrivateReference();
  }
  return count;
}

HRESULT Texture9::GetDevice(IDirect3DDevice9** device) {
  if (device == nullptr) return D3DERR_INVALIDCALL;
  device_->AddRef();
  *device = device_;
  return D3D_OK;
}

HRESULT Texture9::SetPrivateData(REFGUID, CONST void*, DWORD, DWORD) { return D3DERR_INVALIDCALL; }
HRESULT Texture9::GetPrivateData(REFGUID, void*, DWORD*) { return D3DERR_NOTFOUND; }
HRESULT Texture9::FreePrivateData(REFGUID) { return D3DERR_NOTFOUND; }
DWORD Texture9::SetPriority(DWORD) { return 0; }
DWORD Texture9::GetPriority() { return 0; }
void Texture9::PreLoad() {}
D3DRESOURCETYPE Texture9::GetType() { return D3DRTYPE_TEXTURE; }
DWORD Texture9::SetLOD(DWORD) { return 0; }
DWORD Texture9::GetLOD() { return 0; }
DWORD Texture9::GetLevelCount() { return static_cast<DWORD>(levels_.size()); }
HRESULT Texture9::SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) { return D3D_OK; }
D3DTEXTUREFILTERTYPE Texture9::GetAutoGenFilterType() { return D3DTEXF_LINEAR; }
void Texture9::GenerateMipSubLevels() {}

HRESULT Texture9::GetLevelDesc(UINT level, D3DSURFACE_DESC* description) {
  Surface9* surface = Level(level);
  return surface != nullptr ? surface->GetDesc(description) : D3DERR_INVALIDCALL;
}

HRESULT Texture9::GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) {
  Surface9* found = Level(level);
  if (found == nullptr || surface == nullptr) {
    return D3DERR_INVALIDCALL;
  }
  AddRef();
  *surface = found;
  return D3D_OK;
}

HRESULT Texture9::LockRect(UINT level, D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) {
  Surface9* surface = Level(level);
  return surface != nullptr ? surface->LockRect(locked, rect, flags) : D3DERR_INVALIDCALL;
}

HRESULT Texture9::UnlockRect(UINT level) {
  Surface9* surface = Level(level);
  return surface != nullptr ? surface->UnlockRect() : D3DERR_INVALIDCALL;
}

HRESULT Texture9::AddDirtyRect(CONST RECT*) {
  return D3D_OK;
}

GpuImage* Texture9::Image() {
  if (pool_ == D3DPOOL_SYSTEMMEM || levels_.empty()) {
    return nullptr;
  }
  if (image_ == nullptr) {
    const D3DSURFACE_DESC& desc = levels_[0]->Desc();
    image_ = device_->Backend().CreateImage(desc.Width, desc.Height,
                                            (usage_ & D3DUSAGE_RENDERTARGET) != 0 ? ImageUsage::RenderTarget : ImageUsage::Texture);
  }
  return image_;
}

GpuImage* Texture9::PrepareForSampling() {
  if (levels_.empty()) {
    return nullptr;
  }
  levels_[0]->SyncToGpu();
  return Image();
}

}  // namespace port::d3d9vk
