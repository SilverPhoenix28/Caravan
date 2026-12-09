#include "platform/MainWindowFrame.h"

namespace port {
namespace {

struct State {
  bool set = false;
  MainWindowFrame frame;
};

// Written once at startup on the main thread, before the window exists.
// Leaked: the client may create windows during static destruction's
// aftermath (AGENTS.md, static destruction order).
State& Frame() {
  static State* state = new State();
  return *state;
}

}  // namespace

void SetMainWindowFrame(const MainWindowFrame& frame) {
  Frame().frame = frame;
  Frame().set = true;
}

const MainWindowFrame* GetMainWindowFrame() {
  return Frame().set ? &Frame().frame : nullptr;
}

}  // namespace port
