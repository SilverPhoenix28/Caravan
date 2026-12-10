#include "render/vulkan/FpsOverlay.h"

#include <array>
#include <atomic>
#include <cmath>

namespace port::vk {

namespace {

std::atomic<bool> g_visible{false};

constexpr std::uint32_t kGlyphWidth = 5;
constexpr std::uint32_t kGlyphHeight = 7;
constexpr std::uint32_t kGlyphAdvance = kGlyphWidth + 1;  // one column between glyphs
constexpr std::uint32_t kMargin = 1;                      // font pixels around the text
constexpr std::uint32_t kText = 0xFFFFEE58;               // light yellow
constexpr std::uint32_t kBox = 0xFF141414;                // near black

// One row per byte, the glyph's leftmost column in bit 4.
using Glyph = std::array<std::uint8_t, kGlyphHeight>;

const Glyph* GlyphFor(char c) {
  static constexpr Glyph kDigits[10] = {
      {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},  // 0
      {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},  // 1
      {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},  // 2
      {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},  // 3
      {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},  // 4
      {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},  // 5
      {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},  // 6
      {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},  // 7
      {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},  // 8
      {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},  // 9
  };
  static constexpr Glyph kF = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
  static constexpr Glyph kP = {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
  static constexpr Glyph kS = {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
  static constexpr Glyph kDot = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
  if (c >= '0' && c <= '9') {
    return &kDigits[c - '0'];
  }
  switch (c) {
  case 'F':
    return &kF;
  case 'P':
    return &kP;
  case 'S':
    return &kS;
  case '.':
    return &kDot;
  default:
    return nullptr;
  }
}

}  // namespace

void SetFpsOverlayVisible(bool visible) {
  g_visible.store(visible, std::memory_order_relaxed);
}

bool FpsOverlayVisible() {
  return g_visible.load(std::memory_order_relaxed);
}

bool FpsCounter::Frame(Clock::time_point now) {
  if (frames_ == 0 && periodStart_ == Clock::time_point{}) {
    periodStart_ = now;
  }
  ++frames_;
  const auto elapsed = now - periodStart_;
  if (elapsed < std::chrono::milliseconds(500)) {
    return false;
  }
  const double seconds = std::chrono::duration<double>(elapsed).count();
  const int fps = static_cast<int>(std::lround(frames_ / seconds));
  frames_ = 0;
  periodStart_ = now;
  const bool changed = fps != fps_;
  fps_ = fps;
  return changed;
}

OverlayImage DrawOverlayText(std::string_view text, std::uint32_t scale) {
  scale = scale == 0 ? 1 : scale;
  const std::uint32_t columns = text.empty() ? 0 : static_cast<std::uint32_t>(text.size()) * kGlyphAdvance - 1;
  OverlayImage image;
  image.width = (columns + 2 * kMargin) * scale;
  image.height = (kGlyphHeight + 2 * kMargin) * scale;
  image.pixels.assign(static_cast<std::size_t>(image.width) * image.height, kBox);
  for (std::size_t index = 0; index < text.size(); ++index) {
    const Glyph* glyph = GlyphFor(text[index]);
    if (glyph == nullptr) {
      continue;
    }
    const std::uint32_t left = kMargin + static_cast<std::uint32_t>(index) * kGlyphAdvance;
    for (std::uint32_t row = 0; row < kGlyphHeight; ++row) {
      for (std::uint32_t column = 0; column < kGlyphWidth; ++column) {
        if (((*glyph)[row] >> (kGlyphWidth - 1 - column) & 1) == 0) {
          continue;
        }
        for (std::uint32_t y = 0; y < scale; ++y) {
          std::uint32_t* line = &image.pixels[static_cast<std::size_t>((kMargin + row) * scale + y) * image.width];
          for (std::uint32_t x = 0; x < scale; ++x) {
            line[(left + column) * scale + x] = kText;
          }
        }
      }
    }
  }
  return image;
}

std::string FpsText(int fps) {
  return std::to_string(fps < 0 ? 0 : fps) + " FPS";
}

}  // namespace port::vk
