// Frame rate counter drawn over the picture (CARAVAN_FPS_COUNTER's /fps).
//
// The client's own counter (CRenderer::DrawBackBufferText, "%.01f fps") only
// exists for its DirectX 7 renderer and writes into the back buffer through
// GDI. This one is the port's: the D3D9-on-Vulkan backend counts presents
// itself and copies a small text image into the swapchain image's top-right
// corner after the back buffer is blitted there (VkBackend::Present). Being
// a plain buffer-to-image copy it needs no pipeline, shader or font file, it
// shows on every screen (login, loading, map), and the client never sees it,
// so it is not in screenshots.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace port::vk {

// Shown or hidden; set from the game thread (the /fps command), read by the
// renderer at every present. Hidden at start.
void SetFpsOverlayVisible(bool visible);
bool FpsOverlayVisible();

// Presents per second over the last half second or more.
class FpsCounter {
 public:
  using Clock = std::chrono::steady_clock;

  // Call once per present. Returns true when Fps() changed.
  bool Frame(Clock::time_point now);
  // Rounded to a whole number; 0 until the first period has passed.
  int Fps() const { return fps_; }

 private:
  Clock::time_point periodStart_{};
  std::uint32_t frames_ = 0;
  int fps_ = 0;
};

// A text image: `width` x `height` pixels, 0xAARRGGBB, rows top to bottom.
struct OverlayImage {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint32_t> pixels;
};

// Draws `text` with a built-in 5x7 font, each font pixel `scale` x `scale`
// screen pixels, light text on an opaque dark box with one font pixel of
// margin. Knows digits, space, '.', and the letters of "FPS"; other
// characters are drawn as spaces.
OverlayImage DrawOverlayText(std::string_view text, std::uint32_t scale);

// The counter's text, e.g. "60 FPS".
std::string FpsText(int fps);

}  // namespace port::vk
