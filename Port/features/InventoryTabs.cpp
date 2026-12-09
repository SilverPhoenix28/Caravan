// CARAVAN_INVENTORY_ICON_TABS: the inventory's tabs drawn from the
// basic_interface\tab_pri_0N.bmp strips (see InventoryTabs.h).
#include "features/InventoryTabs.h"

#include <cstdio>

#include "Resource/Bitmap/BitmapResource.h"
#include "Resource/Bitmap/TextureNames.h"
#include "Resource/ResourceMgr.h"
#include "UI/Items/UIItemWnd.h"
#include "UI/Lists/UITabControl.h"
#include "UI/Window/UIWindowMgr.h"

namespace caravan {
namespace {

// Where the strip goes in the inventory window: the left column under the
// title bar, its last column being the window's divider line (measured on
// the Latin American client, which draws the same bitmaps there). The text
// tabs sit at (3, 18) and are 18 pixels wide.
constexpr int kStripX = 0;
constexpr int kStripY = 17;

// The strip with tab `active` (0-based) open, or nullptr when the data has
// none. The name goes through Resolve like every interface image, so a skin
// can replace it. Exists first: Load reports a missing file as a failure.
CBitmapRes* StripBitmap(int active) {
  if (active < 0 || active > 98) {
    active = 0;
  }
  char name[96];
  // "유저인터페이스\basic_interface\tab_pri_NN.bmp" in CP949, the client's code page.
  std::snprintf(name, sizeof(name), "\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\basic_interface\\tab_pri_%02d.bmp",
                active + 1);
  ResourceMgr& resources = ResourceMgr::Instance();
  if (!resources.Exists(Resolve(name))) {
    return nullptr;
  }
  return static_cast<CBitmapRes*>(resources.Load(Resolve(name)));
}

}  // namespace

void SetUpInventoryTabStrip(UITabControl& tabs) {
  const CBitmapRes* strip = StripBitmap(0);
  if (strip == nullptr) {
    return;
  }
  const std::vector<int> heights = TabStripHeights(strip->image.height, tabs.TabCount());
  if (heights.empty() || strip->image.width < 2) {
    return;
  }
  // FitToTabs sizes a vertical control as (tabHeight + 1) x (sum(height - 1) + 1),
  // which is now exactly the strip.
  tabs.tabHeight = strip->image.width - 1;
  tabs.widths = heights;
  tabs.FitToTabs();
  tabs.Move(kStripX, kStripY);
}

bool DrawInventoryTabStrip(UITabControl& tabs, int index) {
  const UIItemWnd* inventory = g_windowMgr.itemWnd;
  if (inventory == nullptr || inventory->tabs != &tabs) {
    return false;
  }
  CBitmapRes* strip = StripBitmap(tabs.activeTabIndex);
  // Only a control SetUpInventoryTabStrip sized for the strip: its hit areas
  // must be the strip's tabs.
  if (strip == nullptr || strip->image.width != tabs.geometry.width || strip->image.height != tabs.geometry.height) {
    return false;
  }
  if (index == 0) {
    tabs.DrawBitmap(0, 0, strip, false);
  }
  return true;
}

}  // namespace caravan
