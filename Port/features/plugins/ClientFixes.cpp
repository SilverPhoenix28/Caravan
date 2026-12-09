// CARAVAN_CLIENT_FIXES, after the ClientFixes plugin of rodecomp-plugins
// (NEMO FixItemDescBug, FixTetraVortex):
// - ItemDescBrackets (default off): WrapRichText (item descriptions,
//   tooltips, balloons with colour codes) keeps a "[...]" run on one line by
//   measuring from a '[' to the next ']'. A '[' with no ']' measures against
//   _mbsstr's null result and wraps the line at a nonsense position. On, the
//   keep-together loop is skipped, so brackets wrap like any other text.
// - TetraVortexBlack (default off): CRagEffect::TetraVortexPillar (kind 4)
//   gives its frame-fade primitive the eight effect\tv-1..8.bmp images, which
//   darken the whole screen. NEMO empties the names; the plugin sets the
//   primitive's texture count to 0, which here would make PrimFrameFade step
//   to frame -1 and RenderTeiRect read textures[-1]. Caravan instead makes the
//   primitive fully transparent (alphaB 0): RenderTeiFacingSlots skips a slot
//   with alpha <= 0 and PrimFrameFade only ever lowers it, so nothing of it is
//   drawn and the effect keeps its timing.
// The plugin's other notes (AddChecksToZcUseSkill, FixAchievementCounters,
// FixActDelay) need nothing in this client.
#include "features/CaravanHooks.h"

#include "Contents/Effects/Core/RagEffect.h"

#if defined(CARAVAN_CLIENT_FIXES)
#include "CaravanClientFixes.h"
#include "Contents/Effects/Primitives/EffectPrim.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool itemDescBrackets = false;
  bool tetraVortexBlack = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(ClientFixes);
    Settings result;
    result.itemDescBrackets = caravan::PluginSettingBool(values, "ItemDescBrackets", false);
    result.tetraVortexBlack = caravan::PluginSettingBool(values, "TetraVortexBlack", false);
    return result;
  }();
  return settings;
}

}  // namespace

bool CaravanIgnoreTextBrackets() {
  return Get().itemDescBrackets;
}

void CaravanTetraVortexPillar(CRagEffect& effect, char kind) {
  if (!Get().tetraVortexBlack || kind != 4) {
    return;
  }
  CEffectPrim* prim = effect.scene.lastPrim;
  if (prim != nullptr && prim->state.totalTexture == 8) {
    for (auto& slot : prim->state.slots) {
      slot.alphaB = 0;
    }
  }
}

#else

bool CaravanIgnoreTextBrackets() {
  return false;
}

void CaravanTetraVortexPillar(CRagEffect&, char) {}

#endif
