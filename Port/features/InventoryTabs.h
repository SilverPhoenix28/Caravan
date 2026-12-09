// CARAVAN_INVENTORY_ICON_TABS: the inventory's category tabs drawn as icons.
//
// The client draws the inventory's four tabs (usable, equipment, etc.,
// favourites) as vertical text through UITabControl. Later clients (the
// Latin American one, for example) draw them from one bitmap per active tab,
// basic_interface\tab_pri_01.bmp .. tab_pri_04.bmp: a 21x134 strip with all
// four tabs, the active one open and in colour. Those bitmaps are game data
// and come from the player's data folder; without them the text tabs stay.
//
// Only the drawing and the tab geometry change. Selecting a tab, dragging an
// item onto the favourites tab and the "new item" mark keep the client's own
// UITabControl code, which works from the tab heights set here.
#pragma once

#include <cstddef>
#include <vector>

class UITabControl;

namespace caravan {

// The tab heights (UITabControl::widths, which are heights for vertical tabs)
// that make `count` tabs cover a strip `stripHeight` pixels tall. Neighbouring
// tabs share their border row (UITabControl::TabOffset steps by height - 1),
// so the control is sum(height - 1) + 1 tall; the last tab takes what the
// division leaves. Empty when the strip is too short for `count` tabs.
inline std::vector<int> TabStripHeights(int stripHeight, int count) {
  if (count <= 0 || stripHeight <= 1) {
    return {};
  }
  const int step = (stripHeight - 1) / count;
  if (step < 2) {
    return {};
  }
  std::vector<int> heights(static_cast<std::size_t>(count), step + 1);
  heights.back() = stripHeight - 1 - step * (count - 1) + 1;
  return heights;
}

// After UIItemWnd::OnCreate added its tabs: when the strip bitmaps exist,
// give the tab control the strip's size, position and tab heights.
void SetUpInventoryTabStrip(UITabControl& tabs);

// From UITabControl::DrawVerticalTab: true when `tabs` is the inventory's tab
// control set up for the strip and the strip was drawn (for index 0; the
// other indices draw nothing more), false to draw the client's text tab.
bool DrawInventoryTabStrip(UITabControl& tabs, int index);

}  // namespace caravan
