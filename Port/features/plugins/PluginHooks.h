// Calls from Features.cpp's hook functions into plugin capabilities that
// share an existing hook point (Port/features/plugins/<Plugin>.cpp), so a
// hook point in Source/ stays one call.
#pragma once

namespace caravan {

// CARAVAN_INPUT_LIMITS' NonAsciiNames: CaravanAllowNonAsciiText also answers
// true when it is on.
bool InputLimitsAllowNonAsciiNames();

}  // namespace caravan
