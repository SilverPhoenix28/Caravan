// GDI objects of the Linux shims (Gdi32.cpp, GdiText.cpp).
//
// An HDC, HFONT, HBITMAP, HBRUSH or HRGN points at a GdiObject. Device
// contexts are memory DCs: drawing goes into the DIB section selected into
// them (the client draws text into Direct3D surfaces through GetDC, which the
// port's Direct3D 9 implements with CreateCompatibleDC + CreateDIBSection).
#pragma once

#include <cstdint>
#include <memory>

#include "Win32Internal.h"

namespace port::win32 {

enum class GdiType { Font, Bitmap, Brush, Region, Stock, Dc };

struct FontFace;  // GdiText.cpp

struct GdiObject {
  explicit GdiObject(GdiType kind) : type(kind) {}
  virtual ~GdiObject() = default;
  GdiType type;
};

struct FontObject : GdiObject {
  FontObject() : GdiObject(GdiType::Font) {}
  ~FontObject() override;
  LOGFONTA font{};
  // Resolved on first use (GdiText.cpp).
  std::shared_ptr<FontFace> face;
};

// A DIB section: top-down or bottom-up rows of 16 or 32 bits per pixel.
struct BitmapObject : GdiObject {
  BitmapObject() : GdiObject(GdiType::Bitmap) {}
  std::unique_ptr<BYTE[]> bits;
  int width = 0;
  int height = 0;  // rows, always positive
  bool topDown = true;
  int bitsPerPixel = 32;
  // 16-bit layouts: 5-5-5, 5-6-5 or 4-4-4 (from the BI_BITFIELDS masks).
  DWORD redMask = 0x00FF0000;
  DWORD greenMask = 0x0000FF00;
  DWORD blueMask = 0x000000FF;
  int Pitch() const { return ((width * bitsPerPixel + 31) / 32) * 4; }
  BYTE* Row(int y) { return bits.get() + static_cast<std::size_t>(topDown ? y : height - 1 - y) * Pitch(); }
};

struct BrushObject : GdiObject {
  BrushObject() : GdiObject(GdiType::Brush) {}
  COLORREF color = 0;
};

struct DcObject : GdiObject {
  DcObject() : GdiObject(GdiType::Dc) {}
  FontObject* font = nullptr;
  BitmapObject* bitmap = nullptr;
  COLORREF background = RGB(255, 255, 255);
  COLORREF text = 0;
  int backgroundMode = OPAQUE;
  UINT align = 0;
};

inline GdiObject* Gdi(const void* handle) {
  return static_cast<GdiObject*>(const_cast<void*>(handle));
}

inline DcObject* Dc(HDC dc) {
  GdiObject* object = Gdi(dc);
  return object != nullptr && object->type == GdiType::Dc ? static_cast<DcObject*>(object) : nullptr;
}

// Writes one pixel of `color` (COLORREF) into a DIB the way GDI does: the
// unused / alpha bits are zero.
void PutPixel(BitmapObject& bitmap, int x, int y, COLORREF color);
// Blends `color` over a pixel with `coverage` 0..255 (anti-aliased text).
void BlendPixel(BitmapObject& bitmap, int x, int y, COLORREF color, int coverage);

}  // namespace port::win32
