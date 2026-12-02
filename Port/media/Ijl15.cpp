// Intel JPEG Library 1.5 (ijl15.dll) replacement on stb_image.
//
// The client decodes JPEG through the ijl API (Resource/Bitmap/
// BitmapImageJpeg.cpp): ijlInit, ijlRead(IJL_JBUFF_READPARAMS) for the size,
// ijlRead(IJL_JBUFF_READWHOLEIMAGE) into a caller buffer, ijlFree. Only those
// buffer-to-buffer calls and the 24-bit RGB / BGR outputs are implemented.
// The error path must work: when ijlRead fails, DecodeJpeg still runs its
// conversion, so failures are reported only through return codes it checks.
#include <cstring>
#include <memory>

#include "Resource/Bitmap/IJL15Runtime.h"
#include "platform/Log.h"

#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace {

// ijl constants (ijl.h).
constexpr int kIjlOk = 0;
constexpr int kIjlInvalidParam = -1;
constexpr int kIjlBadImage = -3;
constexpr int kJbuffReadParams = 1;
constexpr int kJbuffReadWholeImage = 3;
constexpr int kColorRgb = 1;
constexpr int kColorBgr = 2;

struct StbFree {
  void operator()(unsigned char* pixels) const { stbi_image_free(pixels); }
};

}  // namespace

extern "C" {

int __stdcall ijlInit(IJL15Properties* properties) {
  if (properties == nullptr) {
    return kIjlInvalidParam;
  }
  std::memset(properties, 0, sizeof(*properties));
  return kIjlOk;
}

int __stdcall ijlFree(IJL15Properties*) { return kIjlOk; }

int __stdcall ijlRead(IJL15Properties* properties, int operation) {
  if (properties == nullptr || properties->jpegBytes == nullptr || properties->jpegSize <= 0) {
    return kIjlInvalidParam;
  }
  const auto* data = properties->jpegBytes;
  const int size = properties->jpegSize;

  if (operation == kJbuffReadParams) {
    int width = 0;
    int height = 0;
    int channels = 0;
    if (!stbi_info_from_memory(data, size, &width, &height, &channels)) {
      return kIjlBadImage;
    }
    properties->jpegWidth = width;
    properties->jpegHeight = height;
    properties->jpegChannels = channels;
    return kIjlOk;
  }

  if (operation != kJbuffReadWholeImage) {
    PORT_TODO("ijlRead: operations other than JBUFF_READPARAMS / JBUFF_READWHOLEIMAGE");
    return kIjlInvalidParam;
  }
  if (properties->dibBytes == nullptr || properties->dibChannels != 3 ||
      (properties->dibColor != kColorRgb && properties->dibColor != kColorBgr)) {
    PORT_TODO("ijlRead: DIB formats other than 24-bit RGB / BGR");
    return kIjlInvalidParam;
  }

  int width = 0;
  int height = 0;
  int channels = 0;
  std::unique_ptr<unsigned char, StbFree> pixels(stbi_load_from_memory(data, size, &width, &height, &channels, 3));
  if (!pixels || width != properties->dibWidth || height != properties->dibHeight) {
    return kIjlBadImage;
  }

  const bool bgr = properties->dibColor == kColorBgr;
  const int rowBytes = width * 3 + properties->dibPadding;
  for (int y = 0; y < height; ++y) {
    const unsigned char* source = pixels.get() + static_cast<std::size_t>(y) * width * 3;
    unsigned char* destination = properties->dibBytes + static_cast<std::size_t>(y) * rowBytes;
    for (int x = 0; x < width; ++x) {
      destination[0] = bgr ? source[2] : source[0];
      destination[1] = source[1];
      destination[2] = bgr ? source[0] : source[2];
      source += 3;
      destination += 3;
    }
  }
  return kIjlOk;
}

}  // extern "C"
