// Linux: gdi32 objects and drawing, imm32 and GDI+ stand-ins.
//
// GDI here is what the client needs for its UI: memory DCs over DIB sections
// (Direct3D surfaces through GetDC), solid fills of polygon regions, and text
// (GdiText.cpp, on FreeType and fontconfig).
//
// IME: there is no input method bridge yet. The context reports "no
// composition", so the client takes typed text from WM_CHAR (SDL text input).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "Gdi32Internal.h"
#include "imm.h"
#include "platform/Log.h"

namespace port::win32 {

namespace {

// Stock objects, one per DC slot, so selecting the "original" object back
// (TextContext, Surface9::ReleaseDC) clears the right slot.
GdiObject* StockObject() {
  static GdiObject stock(GdiType::Stock);
  return &stock;
}
GdiObject* StockFont() {
  static GdiObject stock(GdiType::Stock);
  return &stock;
}
GdiObject* StockBitmap() {
  static GdiObject stock(GdiType::Stock);
  return &stock;
}

struct RegionObject : GdiObject {
  RegionObject() : GdiObject(GdiType::Region) {}
  std::vector<POINT> points;
  int fillMode = WINDING;
};

}  // namespace

void PutPixel(BitmapObject& bitmap, int x, int y, COLORREF color) {
  if (x < 0 || y < 0 || x >= bitmap.width || y >= bitmap.height) {
    return;
  }
  const std::uint32_t r = GetRValue(color);
  const std::uint32_t g = GetGValue(color);
  const std::uint32_t b = GetBValue(color);
  BYTE* row = bitmap.Row(y);
  if (bitmap.bitsPerPixel == 32) {
    const std::uint32_t value = (r << 16) | (g << 8) | b;
    std::memcpy(row + x * 4, &value, 4);
    return;
  }
  std::uint16_t value;
  if (bitmap.greenMask == 0x07E0) {
    value = static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
  } else if (bitmap.greenMask == 0x00F0) {
    value = static_cast<std::uint16_t>(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
  } else {
    value = static_cast<std::uint16_t>(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
  }
  std::memcpy(row + x * 2, &value, 2);
}

void BlendPixel(BitmapObject& bitmap, int x, int y, COLORREF color, int coverage) {
  if (coverage <= 0 || x < 0 || y < 0 || x >= bitmap.width || y >= bitmap.height) {
    return;
  }
  if (coverage >= 255) {
    PutPixel(bitmap, x, y, color);
    return;
  }
  // Read the current pixel back as COLORREF.
  BYTE* row = bitmap.Row(y);
  std::uint32_t r, g, b;
  if (bitmap.bitsPerPixel == 32) {
    std::uint32_t value;
    std::memcpy(&value, row + x * 4, 4);
    r = (value >> 16) & 255;
    g = (value >> 8) & 255;
    b = value & 255;
  } else {
    std::uint16_t value;
    std::memcpy(&value, row + x * 2, 2);
    if (bitmap.greenMask == 0x07E0) {
      r = ((value >> 11) & 31) * 255 / 31;
      g = ((value >> 5) & 63) * 255 / 63;
      b = (value & 31) * 255 / 31;
    } else if (bitmap.greenMask == 0x00F0) {
      r = ((value >> 8) & 15) * 17;
      g = ((value >> 4) & 15) * 17;
      b = (value & 15) * 17;
    } else {
      r = ((value >> 10) & 31) * 255 / 31;
      g = ((value >> 5) & 31) * 255 / 31;
      b = (value & 31) * 255 / 31;
    }
  }
  const auto mix = [coverage](std::uint32_t from, std::uint32_t to) { return (from * (255 - coverage) + to * coverage) / 255; };
  PutPixel(bitmap, x, y, RGB(mix(r, GetRValue(color)), mix(g, GetGValue(color)), mix(b, GetBValue(color))));
}

}  // namespace port::win32

using namespace port::win32;

extern "C" {

// --- device contexts and objects --------------------------------------------------------

HDC GetDC(HWND) {
  return reinterpret_cast<HDC>(static_cast<GdiObject*>(new DcObject));
}

int ReleaseDC(HWND, HDC dc) {
  delete Dc(dc);
  return 1;
}

HDC CreateCompatibleDC(HDC) {
  return reinterpret_cast<HDC>(static_cast<GdiObject*>(new DcObject));
}

BOOL DeleteDC(HDC dc) {
  delete Dc(dc);
  return TRUE;
}

HGDIOBJ SelectObject(HDC dc, HGDIOBJ object) {
  DcObject* context = Dc(dc);
  GdiObject* selected = Gdi(object);
  if (context == nullptr || selected == nullptr) {
    return nullptr;
  }
  // A DC always has some object selected; it hands back a stock one at first.
  if (selected->type == GdiType::Font || selected == StockFont()) {
    GdiObject* previous = context->font != nullptr ? static_cast<GdiObject*>(context->font) : StockFont();
    context->font = selected == StockFont() ? nullptr : static_cast<FontObject*>(selected);
    return previous;
  }
  if (selected->type == GdiType::Bitmap || selected == StockBitmap()) {
    GdiObject* previous = context->bitmap != nullptr ? static_cast<GdiObject*>(context->bitmap) : StockBitmap();
    context->bitmap = selected == StockBitmap() ? nullptr : static_cast<BitmapObject*>(selected);
    return previous;
  }
  return StockObject();  // brushes, regions: nothing to remember
}

BOOL DeleteObject(HGDIOBJ object) {
  GdiObject* gdi = Gdi(object);
  if (gdi == nullptr) {
    return FALSE;
  }
  if (gdi->type != GdiType::Stock) {
    delete gdi;
  }
  return TRUE;
}

HGDIOBJ GetStockObject(int) {
  return StockObject();
}

HGDIOBJ GetCurrentObject(HDC dc, UINT type) {
  const DcObject* context = Dc(dc);
  if (context == nullptr) {
    return nullptr;
  }
  if (type == OBJ_FONT) {
    return context->font != nullptr ? static_cast<GdiObject*>(context->font) : StockFont();
  }
  if (type == 7) {  // OBJ_BITMAP
    return context->bitmap != nullptr ? static_cast<GdiObject*>(context->bitmap) : StockBitmap();
  }
  return nullptr;
}

// --- fonts ------------------------------------------------------------------------------

HFONT CreateFontIndirectA(const LOGFONTA* font) {
  if (font == nullptr) {
    return nullptr;
  }
  auto* object = new FontObject;
  object->font = *font;
  return reinterpret_cast<HFONT>(static_cast<GdiObject*>(object));
}

HFONT CreateFontA(int height, int width, int escapement, int orientation, int weight, DWORD italic, DWORD underline, DWORD strikeOut,
                  DWORD charSet, DWORD outPrecision, DWORD clipPrecision, DWORD quality, DWORD pitchAndFamily, LPCSTR faceName) {
  LOGFONTA font{};
  font.lfHeight = height;
  font.lfWidth = width;
  font.lfEscapement = escapement;
  font.lfOrientation = orientation;
  font.lfWeight = weight;
  font.lfItalic = static_cast<BYTE>(italic);
  font.lfUnderline = static_cast<BYTE>(underline);
  font.lfStrikeOut = static_cast<BYTE>(strikeOut);
  font.lfCharSet = static_cast<BYTE>(charSet);
  font.lfOutPrecision = static_cast<BYTE>(outPrecision);
  font.lfClipPrecision = static_cast<BYTE>(clipPrecision);
  font.lfQuality = static_cast<BYTE>(quality);
  font.lfPitchAndFamily = static_cast<BYTE>(pitchAndFamily);
  if (faceName != nullptr) {
    std::strncpy(font.lfFaceName, faceName, LF_FACESIZE - 1);
  }
  return CreateFontIndirectA(&font);
}

// --- bitmaps, brushes, regions -----------------------------------------------------------

HBITMAP CreateDIBSection(HDC, const BITMAPINFO* info, UINT, void** bits, HANDLE, DWORD) {
  if (info == nullptr || info->bmiHeader.biWidth <= 0 || info->bmiHeader.biHeight == 0) {
    return nullptr;
  }
  const BITMAPINFOHEADER& header = info->bmiHeader;
  if (header.biBitCount != 16 && header.biBitCount != 32) {
    PORT_TODO("CreateDIBSection with a bit depth other than 16 / 32");
    return nullptr;
  }
  auto* bitmap = new BitmapObject;
  bitmap->width = header.biWidth;
  bitmap->height = header.biHeight < 0 ? -header.biHeight : header.biHeight;
  bitmap->topDown = header.biHeight < 0;
  bitmap->bitsPerPixel = header.biBitCount;
  if (header.biBitCount == 16) {
    if (header.biCompression == 3) {  // BI_BITFIELDS: the masks follow the header
      const auto* masks = reinterpret_cast<const DWORD*>(&header + 1);
      bitmap->redMask = masks[0];
      bitmap->greenMask = masks[1];
      bitmap->blueMask = masks[2];
    } else {
      bitmap->redMask = 0x7C00;  // BI_RGB 16-bit is 5-5-5
      bitmap->greenMask = 0x03E0;
      bitmap->blueMask = 0x001F;
    }
  }
  const std::size_t size = static_cast<std::size_t>(bitmap->Pitch()) * bitmap->height;
  bitmap->bits = std::make_unique<BYTE[]>(size);
  std::memset(bitmap->bits.get(), 0, size);
  if (bits != nullptr) {
    *bits = bitmap->bits.get();
  }
  return reinterpret_cast<HBITMAP>(static_cast<GdiObject*>(bitmap));
}

HBRUSH CreateSolidBrush(COLORREF color) {
  auto* object = new BrushObject;
  object->color = color;
  return reinterpret_cast<HBRUSH>(static_cast<GdiObject*>(object));
}

HRGN CreatePolygonRgn(const POINT* points, int count, int fillMode) {
  auto* region = new RegionObject;
  if (points != nullptr && count > 0) {
    region->points.assign(points, points + count);
  }
  region->fillMode = fillMode;
  return reinterpret_cast<HRGN>(static_cast<GdiObject*>(region));
}

BOOL FillRgn(HDC dc, HRGN regionHandle, HBRUSH brushHandle) {
  DcObject* context = Dc(dc);
  auto* region = static_cast<RegionObject*>(Gdi(regionHandle));
  auto* brush = static_cast<BrushObject*>(Gdi(brushHandle));
  if (context == nullptr || context->bitmap == nullptr || region == nullptr || brush == nullptr || region->points.size() < 3) {
    return FALSE;
  }
  // Scanline fill at pixel centres; a pixel is inside per the region's fill
  // mode (WINDING: non-zero winding number, ALTERNATE: odd crossings).
  const std::vector<POINT>& points = region->points;
  LONG top = points[0].y, bottom = points[0].y;
  for (const POINT& point : points) {
    top = std::min(top, point.y);
    bottom = std::max(bottom, point.y);
  }
  BitmapObject& bitmap = *context->bitmap;
  for (LONG y = std::max<LONG>(top, 0); y < std::min<LONG>(bottom, bitmap.height); ++y) {
    const float sampleY = static_cast<float>(y) + 0.5f;
    std::vector<std::pair<float, int>> crossings;
    for (std::size_t index = 0; index < points.size(); ++index) {
      const POINT& a = points[index];
      const POINT& b = points[(index + 1) % points.size()];
      if ((a.y <= sampleY) == (b.y <= sampleY)) continue;
      const float x = a.x + (sampleY - a.y) * static_cast<float>(b.x - a.x) / static_cast<float>(b.y - a.y);
      crossings.emplace_back(x, b.y > a.y ? 1 : -1);
    }
    std::sort(crossings.begin(), crossings.end());
    int winding = 0;
    for (std::size_t index = 0; index + 1 < crossings.size(); ++index) {
      winding += region->fillMode == WINDING ? crossings[index].second : 1;
      const bool inside = region->fillMode == WINDING ? winding != 0 : (winding & 1) != 0;
      if (!inside) continue;
      const int from = static_cast<int>(std::ceil(crossings[index].first - 0.5f));
      const int to = static_cast<int>(std::ceil(crossings[index + 1].first - 0.5f));
      for (int x = from; x < to; ++x) {
        PutPixel(bitmap, x, static_cast<int>(y), brush->color);
      }
    }
  }
  return TRUE;
}

// --- text state ---------------------------------------------------------------------------

COLORREF SetBkColor(HDC dc, COLORREF color) {
  DcObject* context = Dc(dc);
  if (context == nullptr) return 0xFFFFFFFF;  // CLR_INVALID
  const COLORREF previous = context->background;
  context->background = color;
  return previous;
}

int SetBkMode(HDC dc, int mode) {
  DcObject* context = Dc(dc);
  if (context == nullptr) return 0;
  const int previous = context->backgroundMode;
  context->backgroundMode = mode;
  return previous;
}

COLORREF SetTextColor(HDC dc, COLORREF color) {
  DcObject* context = Dc(dc);
  if (context == nullptr) return 0xFFFFFFFF;
  const COLORREF previous = context->text;
  context->text = color;
  return previous;
}

UINT SetTextAlign(HDC dc, UINT align) {
  DcObject* context = Dc(dc);
  if (context == nullptr) return 0xFFFFFFFF;  // GDI_ERROR
  const UINT previous = context->align;
  context->align = align;
  return previous;
}

// --- imm32 --------------------------------------------------------------------------------

HIMC ImmGetContext(HWND) {
  static int context;
  return reinterpret_cast<HIMC>(&context);
}

BOOL ImmReleaseContext(HWND, HIMC) {
  return TRUE;
}

LONG ImmGetCompositionStringA(HIMC, DWORD, LPVOID, DWORD) {
  return 0;
}

LONG ImmGetCompositionStringW(HIMC, DWORD, LPVOID, DWORD) {
  return 0;
}

DWORD ImmGetCandidateListW(HIMC, DWORD, LPCANDIDATELIST, DWORD) {
  return 0;
}

BOOL ImmGetConversionStatus(HIMC, LPDWORD conversion, LPDWORD sentence) {
  if (conversion != nullptr) *conversion = IME_CMODE_ALPHANUMERIC;
  if (sentence != nullptr) *sentence = 0;
  return TRUE;
}

BOOL ImmSetConversionStatus(HIMC, DWORD, DWORD) {
  return TRUE;
}

UINT ImmGetVirtualKey(HWND) {
  return 0;
}

BOOL ImmNotifyIME(HIMC, DWORD, DWORD, DWORD) {
  return TRUE;
}

}  // extern "C"
