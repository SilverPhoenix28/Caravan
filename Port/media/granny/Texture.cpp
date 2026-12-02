// Decoding of granny_texture objects; see Texture.h.
//
// granny_texture: FromFileName, TextureType, Width, Height, Encoding,
// SubFormat, Layout (BytesPerPixel, ShiftForComponent[4],
// BitsForComponent[4]), Images[] -> MIPLevels[] -> (Stride, PixelBytes[]).
// Encodings: 1 raw pixels in the layout (BGRA8 in the Ragnarok files),
// 2 S3TC (not used by them), 3 wavelet (WaveletTexture.h).
#include "media/granny/Texture.h"

#include "media/granny/WaveletTexture.h"

namespace port::granny {

bool DecodeTexture(const Object& texture, DecodedTexture& result, std::string& error) {
  result = DecodedTexture{};
  if (texture.IsNull()) {
    error = "no texture";
    return false;
  }
  result.fromFileName = texture.String("FromFileName");
  result.width = static_cast<std::uint32_t>(texture.Int("Width"));
  result.height = static_cast<std::uint32_t>(texture.Int("Height"));
  const std::int32_t encoding = texture.Int("Encoding");
  const Object layout = texture.Inline("Layout");
  const std::int32_t bytesPerPixel = layout.IsNull() ? 4 : layout.Int("BytesPerPixel", 4);
  result.hasAlpha = bytesPerPixel != 3;

  const Object image = texture.ArrayElement("Images", 0);
  const Object level = image.ArrayElement("MIPLevels", 0);
  const char* pixelsName = level.Has("PixelBytes") ? "PixelBytes" : "Pixels";
  const std::int32_t size = level.ArrayCount(pixelsName);
  const Object first = level.ArrayElement(pixelsName, 0);
  std::size_t available = 0;
  const std::uint8_t* bytes = first.IsNull() ? nullptr : texture.File()->Bytes(first.At(), &available);
  if (bytes == nullptr || size <= 0 || static_cast<std::size_t>(size) > available) {
    error = "texture without pixels";
    return false;
  }
  const std::span<const std::uint8_t> pixels(bytes, static_cast<std::size_t>(size));
  const std::uint64_t count = static_cast<std::uint64_t>(result.width) * result.height;

  if (encoding == 1) {
    if (bytesPerPixel != 4 || pixels.size() < count * 4) {
      error = "unsupported raw texture layout";
      return false;
    }
    result.rgba.resize(static_cast<std::size_t>(count) * 4);
    for (std::size_t index = 0; index < count; ++index) {
      result.rgba[index * 4 + 0] = pixels[index * 4 + 2];
      result.rgba[index * 4 + 1] = pixels[index * 4 + 1];
      result.rgba[index * 4 + 2] = pixels[index * 4 + 0];
      result.rgba[index * 4 + 3] = pixels[index * 4 + 3];
    }
    return true;
  }
  if (encoding == 3) {
    return DecodeWaveletTexture(pixels, result.width, result.height, result.hasAlpha, result.rgba, error);
  }
  error = "unsupported texture encoding " + std::to_string(encoding);
  return false;
}

}  // namespace port::granny
