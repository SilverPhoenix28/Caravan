// Linux stand-in for <gdiplus.h>: the GDI+ entry points that
// Render/Text/FontCache.cpp uses to read the family name of a private font
// file. Implemented with FreeType in Port/text (phase 4).
#pragma once

#include "windows.h"

namespace Gdiplus {

enum Status { Ok = 0, GenericError = 1, InvalidParameter = 2, NotImplemented = 6 };

struct GdiplusStartupInput {
  UINT32 GdiplusVersion = 1;
  void* DebugEventCallback = nullptr;
  BOOL SuppressBackgroundThread = FALSE;
  BOOL SuppressExternalCodecs = FALSE;
};

Status GdiplusStartup(ULONG_PTR* token, const GdiplusStartupInput* input, void* output);
void GdiplusShutdown(ULONG_PTR token);

class FontFamily {
 public:
  FontFamily() = default;
  Status GetFamilyName(WCHAR name[LF_FACESIZE], LANGID language = 0) const;

 private:
  friend class PrivateFontCollection;
  WCHAR name_[LF_FACESIZE] = {};
};

class PrivateFontCollection {
 public:
  PrivateFontCollection() = default;
  Status AddFontFile(const WCHAR* path);
  INT GetFamilyCount() const;
  Status GetFamilies(INT wanted, FontFamily* families, INT* found) const;

 private:
  WCHAR family_[LF_FACESIZE] = {};
  bool loaded_ = false;
};

}  // namespace Gdiplus
