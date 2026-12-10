// Calls from Features.cpp's hook functions into plugin capabilities that
// share an existing hook point (Port/features/plugins/<Plugin>.cpp), so a
// hook point in Source/ stays one call. Also Caravan's own chat commands
// (/vsync, /fps), which share the SlashCommands hook points.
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
// CaravanAfterServiceStrings. The /vsync chat command goes through the
// SlashCommands hook points (which are compiled whatever capabilities are
// on): CaravanTalkTypeOffset rewrites the client's TT_UNKNOWN to the
// VSyncTalkType of the text (0: not /vsync), and CaravanExecuteTalkType
// passes every talk type to VSyncExecute first (true: handled). The talk
// types are Caravan's own, far above the client's (TalkType.h ends below
// 300); the argument is in the value, since ExecuteTalkType gets no text.
inline constexpr int kTalkTypeVSyncToggle = 0x43560000;
inline constexpr int kTalkTypeVSyncOn = kTalkTypeVSyncToggle + 1;
inline constexpr int kTalkTypeVSyncOff = kTalkTypeVSyncToggle + 2;
void VSyncStarting();
int VSyncTalkType(const char* text);
bool VSyncExecute(int talkType);

// CARAVAN_FPS_COUNTER (features/FpsCounter.cpp): /fps, the same way.
inline constexpr int kTalkTypeFpsToggle = kTalkTypeVSyncToggle + 0x10;
inline constexpr int kTalkTypeFpsOn = kTalkTypeFpsToggle + 1;
inline constexpr int kTalkTypeFpsOff = kTalkTypeFpsToggle + 2;
int FpsCounterTalkType(const char* text);
bool FpsCounterExecute(int talkType);

// CARAVAN_WINDOW_FRAME: hands the main window settings to the
// CreateWindowExA shims, from CaravanAfterServiceStrings.
void WindowFrameStarting();

// CARAVAN_IGNORE_ERRORS: installs the message box filter, from
// CaravanAfterServiceStrings.
void IgnoreErrorsStarting();

}  // namespace caravan
