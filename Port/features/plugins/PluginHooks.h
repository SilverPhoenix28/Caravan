// Calls from Features.cpp's hook functions into plugin capabilities that
// share an existing hook point (Port/features/plugins/<Plugin>.cpp), so a
// hook point in Source/ stays one call.
#pragma once

#include <cstdint>

struct sockaddr_in;

namespace caravan {

// CARAVAN_INPUT_LIMITS' NonAsciiNames: CaravanAllowNonAsciiText also answers
// true when it is on.
bool InputLimitsAllowNonAsciiNames();

// CARAVAN_NETWORK_TWEAKS' NoNagle and Proxy: CaravanRedirectConnection
// passes every connection's address (Proxy may rewrite it) and socket
// (NoNagle), before connect().
void NetworkTweaksConnecting(sockaddr_in* address, std::uintptr_t socket);

// CARAVAN_VSYNC: chooses the swapchain present mode, from
// CaravanAfterServiceStrings.
void VSyncStarting();

// CARAVAN_WINDOW_FRAME: hands the main window settings to the
// CreateWindowExA shims, from CaravanAfterServiceStrings.
void WindowFrameStarting();

// CARAVAN_IGNORE_ERRORS: installs the message box filter, from
// CaravanAfterServiceStrings.
void IgnoreErrorsStarting();

}  // namespace caravan
