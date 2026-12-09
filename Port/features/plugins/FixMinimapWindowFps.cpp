// CARAVAN_FIX_MINIMAP_WINDOW_FPS, after the FixMinimapWindowFps plugin of
// rodecomp-plugins: the minimap window stops repainting itself on every frame
// on maps with town buttons.
//
// For each town marker on each frame, CGameMode::DrawMiniMapMarker sends the
// window UM_COMMAND ID_SHOW_MINIMAP_ZOOM_BUTTON or ID_HIDE_MINIMAP_ZOOM_BUTTON,
// and UIMinimapZoomWnd::SendMsg answers both by enabling or disabling the
// button (which invalidates it), moving it and invalidating the window: the
// window and every button were painted and uploaded again each frame with
// nothing changed. A show or hide that would leave the button exactly as it
// is, or that names no button, is dropped here; anything else reaches the
// client's code. The window still repaints when the player's cell changes
// (DrawMiniMapMarker invalidates it itself then). No settings.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_FIX_MINIMAP_WINDOW_FPS)
#include "UI/Buttons/UIBitmapButton.h"
#include "UI/Navigation/UIMinimapZoomWnd.h"
#include "UI/Window/UIEnums.h"

bool CaravanSkipMinimapButtonCommand(UIMinimapZoomWnd& window, int message, std::intptr_t argument1,
                                     std::intptr_t argument2, std::intptr_t argument3, std::intptr_t argument4) {
  if (message != UM_COMMAND || (argument1 != ID_SHOW_MINIMAP_ZOOM_BUTTON && argument1 != ID_HIDE_MINIMAP_ZOOM_BUTTON)) {
    return false;
  }
  const auto found = window.m_zoom.find(static_cast<int>(argument2));
  if (found == window.m_zoom.end()) {
    return true;  // the client would only invalidate the window
  }
  // UIButton::Enable(value): disabled = value ^ 1, visible = value.
  const UIBitmapButton* button = found->second;
  if (argument1 == ID_SHOW_MINIMAP_ZOOM_BUTTON) {
    return button->Disabled() == 0 && button->geometry.visible == 1 &&
           button->geometry.x == static_cast<int>(argument3) - window.geometry.x &&
           button->geometry.y == static_cast<int>(argument4) - window.geometry.y;
  }
  return button->Disabled() == 1 && button->geometry.visible == 0;
}

#else

bool CaravanSkipMinimapButtonCommand(UIMinimapZoomWnd&, int, std::intptr_t, std::intptr_t, std::intptr_t,
                                     std::intptr_t) {
  return false;
}

#endif
