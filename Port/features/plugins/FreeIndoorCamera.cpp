// CARAVAN_FREE_INDOOR_CAMERA, after the FreeIndoorCamera plugin of
// rodecomp-plugins: maps listed in indoorRswTable.txt get the outdoor camera
// (free rotation, outdoor pitch and zoom) instead of the fixed indoor one.
//
// CSession::IsIndoorMapName is that table's only reader, called once from
// CGameMode::InitializeCamera; answering "not indoor" there is what the
// plugin (and WARP's blanked file name) does. No settings.
#include "features/CaravanHooks.h"

bool CaravanAllMapsOutdoor() {
#if defined(CARAVAN_FREE_INDOOR_CAMERA)
  return true;
#else
  return false;
#endif
}
