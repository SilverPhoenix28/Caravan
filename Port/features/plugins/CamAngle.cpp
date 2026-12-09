// CARAVAN_CAM_ANGLE, after the CamAngle plugin of rodecomp-plugins:
// - Pitch (-65 to -35 degrees, the game's -45): the camera angle every map
//   without view parameters starts at. CGameMode::InitializeCamera is the only
//   place the starting pitch is chosen; afterwards only the pitch fields are
//   written, as the plugin does.
// - Range (10 to 65 degrees, the game's 20; WARP's Low/Medium/HighCamAngle):
//   how far Shift+right-drag may tilt the camera from -45 on maps that can
//   rotate. CGameMode::ProcessRightButtonDrag clamps the tilt to
//   [-45 - range, range - 45] (with Ctrl, inside the zoom-out cap) or
//   range - 70; the hook replaces its 20.
#include "features/CaravanHooks.h"

#include "Client/Mode/CGameMode.h"

#if defined(CARAVAN_CAM_ANGLE)
#include "CaravanCamAngle.h"
#include "Contents/Camera/Camera.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"

namespace {

struct Settings {
  float pitch = -45.0f;
  float range = 20.0f;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(CamAngle);
    Settings result;
    result.pitch = static_cast<float>(caravan::PluginSettingFloat(values, "Pitch", -45.0, -65.0, -35.0));
    result.range = static_cast<float>(caravan::PluginSettingFloat(values, "Range", 20.0, 10.0, 65.0));
    PORT_LOG_INFO("CamAngle: pitch %.0f, tilt range %.1f", result.pitch, result.range);
    return result;
  }();
  return settings;
}

}  // namespace

void CaravanCameraInitialized(CGameMode& mode) {
  if (mode.hasViewParameters) {
    return;
  }
  const float pitch = Get().pitch;
  g_cameraPitch = pitch;
  mode.camera->camera.pitch = pitch;
  mode.camera->camera.desiredPitch = pitch;
}

float CaravanCameraTiltRange(float range) {
  (void)range;
  return Get().range;
}

#else

void CaravanCameraInitialized(CGameMode&) {}

float CaravanCameraTiltRange(float range) {
  return range;
}

#endif
