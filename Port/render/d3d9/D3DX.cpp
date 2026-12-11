// The five D3DX 9 functions the client calls (declared in
// Source/Render/DX9/D3DX9Runtime.h), implemented on the port's surfaces so no
// D3DX DLL is needed.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "Render/DX9/D3DX9Runtime.h"
#include "platform/Log.h"
#include "render/d3d9/D3D9Objects.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

namespace port::d3d9vk {

namespace {

// D3DX_FILTER_* (the low byte of the filter argument).
constexpr DWORD kFilterNone = 1;
constexpr DWORD kFilterPoint = 2;

struct Image {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint32_t> pixels;  // BGRA8
};

// Copies a region of a surface out as BGRA8.
bool ReadSurface(IDirect3DSurface9* surface, const RECT* rect, Image& image) {
  D3DSURFACE_DESC desc;
  if (surface == nullptr || FAILED(surface->GetDesc(&desc))) {
    return false;
  }
  const RECT area = rect != nullptr ? *rect : RECT{0, 0, static_cast<LONG>(desc.Width), static_cast<LONG>(desc.Height)};
  if (area.right <= area.left || area.bottom <= area.top) {
    return false;
  }
  D3DLOCKED_RECT locked;
  if (FAILED(surface->LockRect(&locked, &area, D3DLOCK_READONLY))) {
    return false;
  }
  image.width = static_cast<std::uint32_t>(area.right - area.left);
  image.height = static_cast<std::uint32_t>(area.bottom - area.top);
  image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
  for (std::uint32_t row = 0; row < image.height; ++row) {
    ToBgra(desc.Format, static_cast<const std::uint8_t*>(locked.pBits) + static_cast<std::size_t>(row) * locked.Pitch,
           image.pixels.data() + static_cast<std::size_t>(row) * image.width, image.width);
  }
  surface->UnlockRect();
  return true;
}

// Writes `image`, scaled to the destination region, into a surface.
HRESULT WriteSurface(IDirect3DSurface9* surface, const RECT* rect, const Image& image, DWORD filter) {
  D3DSURFACE_DESC desc;
  if (surface == nullptr || FAILED(surface->GetDesc(&desc))) {
    return D3DERR_INVALIDCALL;
  }
  const RECT area = rect != nullptr ? *rect : RECT{0, 0, static_cast<LONG>(desc.Width), static_cast<LONG>(desc.Height)};
  const LONG width = area.right - area.left;
  const LONG height = area.bottom - area.top;
  if (width <= 0 || height <= 0 || image.width == 0 || image.height == 0) {
    return D3D_OK;
  }
  D3DLOCKED_RECT locked;
  if (FAILED(surface->LockRect(&locked, &area, 0))) {
    return D3DERR_INVALIDCALL;
  }
  const bool point = (filter & 0xFF) == kFilterPoint || (filter & 0xFF) == kFilterNone || (image.width == static_cast<std::uint32_t>(width) &&
                                                                                           image.height == static_cast<std::uint32_t>(height));
  std::vector<std::uint32_t> row(static_cast<std::size_t>(width));
  for (LONG y = 0; y < height; ++y) {
    for (LONG x = 0; x < width; ++x) {
      if (point) {
        const std::uint32_t sx = static_cast<std::uint32_t>(static_cast<std::uint64_t>(x) * image.width / width);
        const std::uint32_t sy = static_cast<std::uint32_t>(static_cast<std::uint64_t>(y) * image.height / height);
        row[x] = image.pixels[static_cast<std::size_t>(sy) * image.width + sx];
        continue;
      }
      // Bilinear, sampling at pixel centres.
      const float fx = std::max(0.0f, (x + 0.5f) * image.width / width - 0.5f);
      const float fy = std::max(0.0f, (y + 0.5f) * image.height / height - 0.5f);
      const std::uint32_t x0 = std::min(static_cast<std::uint32_t>(fx), image.width - 1);
      const std::uint32_t y0 = std::min(static_cast<std::uint32_t>(fy), image.height - 1);
      const std::uint32_t x1 = std::min(x0 + 1, image.width - 1);
      const std::uint32_t y1 = std::min(y0 + 1, image.height - 1);
      const float tx = fx - static_cast<float>(x0);
      const float ty = fy - static_cast<float>(y0);
      std::uint32_t result = 0;
      for (int shift = 0; shift < 32; shift += 8) {
        const auto channel = [&](std::uint32_t px, std::uint32_t py) {
          return static_cast<float>((image.pixels[static_cast<std::size_t>(py) * image.width + px] >> shift) & 255);
        };
        const float top = channel(x0, y0) + (channel(x1, y0) - channel(x0, y0)) * tx;
        const float bottom = channel(x0, y1) + (channel(x1, y1) - channel(x0, y1)) * tx;
        result |= static_cast<std::uint32_t>(top + (bottom - top) * ty + 0.5f) << shift;
      }
      row[x] = result;
    }
    FromBgra(desc.Format, row.data(), static_cast<std::uint8_t*>(locked.pBits) + static_cast<std::size_t>(y) * locked.Pitch,
             static_cast<UINT>(width));
  }
  surface->UnlockRect();
  return D3D_OK;
}

// True when `filename` ends in ".png", in any case (Windows names are
// case-insensitive, and the client's names may come from the player).
bool HasPngExtension(const char* filename) {
  const std::size_t length = std::strlen(filename);
  if (length < 4) {
    return false;
  }
  const char* extension = filename + length - 4;
  return extension[0] == '.' && (extension[1] | 0x20) == 'p' && (extension[2] | 0x20) == 'n' &&
         (extension[3] | 0x20) == 'g';
}

}  // namespace

bool WritePng(const char* path, std::uint32_t width, std::uint32_t height, const std::uint32_t* bgra) {
  std::vector<std::uint8_t> rgba(static_cast<std::size_t>(width) * height * 4);
  for (std::size_t index = 0; index < static_cast<std::size_t>(width) * height; ++index) {
    rgba[index * 4 + 0] = static_cast<std::uint8_t>(bgra[index] >> 16);
    rgba[index * 4 + 1] = static_cast<std::uint8_t>(bgra[index] >> 8);
    rgba[index * 4 + 2] = static_cast<std::uint8_t>(bgra[index]);
    rgba[index * 4 + 3] = 255;
  }
  return stbi_write_png(path, static_cast<int>(width), static_cast<int>(height), 4, rgba.data(), static_cast<int>(width) * 4) != 0;
}

}  // namespace port::d3d9vk

using namespace port::d3d9vk;

extern "C" {

HRESULT WINAPI D3DXFilterTexture(IDirect3DBaseTexture9*, const PALETTEENTRY*, UINT, DWORD) {
  // Mip levels other than 0 are not used on the GPU (VkBackend), so there is
  // nothing to filter.
  return D3D_OK;
}

HRESULT WINAPI D3DXLoadSurfaceFromMemory(IDirect3DSurface9* destination, const PALETTEENTRY*, const RECT* destinationRect, const void* source,
                                         D3DFORMAT format, UINT pitch, const PALETTEENTRY*, const RECT* sourceRect, DWORD filter,
                                         D3DCOLOR colorKey) {
  if (destination == nullptr || source == nullptr || sourceRect == nullptr || BytesPerPixel(format) == 0) {
    return D3DERR_INVALIDCALL;
  }
  if (colorKey != 0) {
    PORT_TODO("D3DXLoadSurfaceFromMemory with a color key");
  }
  Image image;
  image.width = static_cast<std::uint32_t>(sourceRect->right - sourceRect->left);
  image.height = static_cast<std::uint32_t>(sourceRect->bottom - sourceRect->top);
  image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
  const UINT bytes = BytesPerPixel(format);
  for (std::uint32_t row = 0; row < image.height; ++row) {
    ToBgra(format,
           static_cast<const std::uint8_t*>(source) + static_cast<std::size_t>(sourceRect->top + row) * pitch +
               static_cast<std::size_t>(sourceRect->left) * bytes,
           image.pixels.data() + static_cast<std::size_t>(row) * image.width, image.width);
  }
  return WriteSurface(destination, destinationRect, image, filter);
}

HRESULT WINAPI D3DXLoadSurfaceFromSurface(IDirect3DSurface9* destination, const PALETTEENTRY*, const RECT* destinationRect,
                                          IDirect3DSurface9* source, const PALETTEENTRY*, const RECT* sourceRect, DWORD filter,
                                          D3DCOLOR colorKey) {
  if (colorKey != 0) {
    PORT_TODO("D3DXLoadSurfaceFromSurface with a color key");
  }
  Image image;
  if (!ReadSurface(source, sourceRect, image)) {
    return D3DERR_INVALIDCALL;
  }
  return WriteSurface(destination, destinationRect, image, filter);
}

D3DMATRIX* WINAPI D3DXMatrixPerspectiveFovLH(D3DMATRIX* output, float fovy, float aspect, float nearPlane, float farPlane) {
  // Left-handed perspective projection, as documented for D3DX.
  const float yScale = 1.0f / std::tan(fovy / 2.0f);
  const float xScale = yScale / aspect;
  std::memset(output, 0, sizeof(*output));
  output->_11 = xScale;
  output->_22 = yScale;
  output->_33 = farPlane / (farPlane - nearPlane);
  output->_34 = 1.0f;
  output->_43 = -nearPlane * farPlane / (farPlane - nearPlane);
  return output;
}

HRESULT WINAPI D3DXSaveSurfaceToFileA(const char* filename, int format, IDirect3DSurface9* surface, const PALETTEENTRY*, const RECT* rectangle) {
  Image image;
  if (filename == nullptr || !ReadSurface(surface, rectangle, image)) {
    return D3DERR_INVALIDCALL;
  }
  std::vector<std::uint8_t> rgb(static_cast<std::size_t>(image.width) * image.height * 3);
  for (std::size_t index = 0; index < image.pixels.size(); ++index) {
    rgb[index * 3 + 0] = static_cast<std::uint8_t>(image.pixels[index] >> 16);
    rgb[index * 3 + 1] = static_cast<std::uint8_t>(image.pixels[index] >> 8);
    rgb[index * 3 + 2] = static_cast<std::uint8_t>(image.pixels[index]);
  }
  const int width = static_cast<int>(image.width);
  const int height = static_cast<int>(image.height);
  // D3DXIMAGE_FILEFORMAT: BMP 0, JPG 1, TGA 2, PNG 3.
  // A ".png" name is written as PNG whatever the format: the client saves
  // every screenshot as JPG (CRendererDX9::SaveLogo), and CARAVAN_PNG_SCREENSHOTS
  // changes only the file name it builds (CaravanScreenshotExtension). Real
  // D3DX would put JPEG bytes in that file; nothing in the client asks for
  // that, and the renderer then needs no link to the capabilities.
  if (HasPngExtension(filename)) {
    format = 3;
  }
  int written = 0;
  switch (format) {
    case 1: written = stbi_write_jpg(filename, width, height, 3, rgb.data(), 90); break;
    case 2: written = stbi_write_tga(filename, width, height, 3, rgb.data()); break;
    case 3: written = stbi_write_png(filename, width, height, 3, rgb.data(), width * 3); break;
    default: written = stbi_write_bmp(filename, width, height, 3, rgb.data()); break;
  }
  return written != 0 ? D3D_OK : D3DERR_INVALIDCALL;
}

}  // extern "C"
