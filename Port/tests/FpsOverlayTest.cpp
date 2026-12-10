// The /fps counter's client-independent parts: the frame counter, the text
// image (render/vulkan/FpsOverlay.h), and the chat command parsing shared
// with /vsync (features/ChatCommands.h). No GPU needed.
#include <chrono>
#include <cstdint>

#include "features/ChatCommands.h"
#include "render/vulkan/FpsOverlay.h"
#include "tests/TestMain.h"

using caravan::OnOffCommand;
using caravan::ParseOnOffCommand;

static void Commands() {
  PORT_CHECK(ParseOnOffCommand("/fps", "/fps") == OnOffCommand::Toggle);
  PORT_CHECK(ParseOnOffCommand("  /FPS  ", "/fps") == OnOffCommand::Toggle);
  PORT_CHECK(ParseOnOffCommand("/fps on", "/fps") == OnOffCommand::On);
  PORT_CHECK(ParseOnOffCommand("/fps  OFF", "/fps") == OnOffCommand::Off);
  PORT_CHECK(ParseOnOffCommand("/fps maybe", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("/fps on now", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("/fpsx", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("/vsync", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("hello /fps", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("", "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand(nullptr, "/fps") == OnOffCommand::None);
  PORT_CHECK(ParseOnOffCommand("/vsync off", "/vsync") == OnOffCommand::Off);
}

static void Counter() {
  using namespace std::chrono;
  port::vk::FpsCounter counter;
  const steady_clock::time_point start{seconds(100)};
  PORT_CHECK(counter.Fps() == 0);
  // 60 presents 1/60 s apart: the first period ends at the 31st (500 ms).
  bool changed = false;
  for (int frame = 0; frame <= 30; ++frame) {
    changed = counter.Frame(start + microseconds(16667 * frame));
  }
  PORT_CHECK(changed);
  PORT_CHECK(counter.Fps() == 62);  // 31 presents over 0.5 s, the first included
  for (int frame = 31; frame <= 60; ++frame) {
    counter.Frame(start + microseconds(16667 * frame));
  }
  PORT_CHECK(counter.Fps() == 60);
}

static void Text() {
  PORT_CHECK(port::vk::FpsText(60) == "60 FPS");
  PORT_CHECK(port::vk::FpsText(-3) == "0 FPS");

  // "1": 5x7 glyph plus one font pixel of margin on each side, at scale 2.
  const port::vk::OverlayImage one = port::vk::DrawOverlayText("1", 2);
  PORT_CHECK(one.width == 14 && one.height == 18);
  PORT_CHECK(one.pixels.size() == 14u * 18u);
  const std::uint32_t box = one.pixels[0];
  // The "1"'s top row is its middle column: font (2, 0) -> pixels (6..7, 2..3).
  PORT_CHECK(one.pixels[2 * 14 + 6] != box && one.pixels[3 * 14 + 7] != box);
  PORT_CHECK(one.pixels[2 * 14 + 4] == box);
  PORT_CHECK((box >> 24) == 0xFF);

  // Glyphs advance by 6 font pixels; unknown characters stay empty box.
  const port::vk::OverlayImage text = port::vk::DrawOverlayText("60 FPS", 1);
  PORT_CHECK(text.width == 6 * 6 - 1 + 2 && text.height == 9);
  const port::vk::OverlayImage blank = port::vk::DrawOverlayText("??", 1);
  bool empty = true;
  for (const std::uint32_t pixel : blank.pixels) {
    empty = empty && pixel == blank.pixels[0];
  }
  PORT_CHECK(empty);
}

int main() {
  Commands();
  Counter();
  Text();
  port::vk::SetFpsOverlayVisible(true);
  PORT_CHECK(port::vk::FpsOverlayVisible());
  return port::test::Finish();
}
