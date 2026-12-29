// Stand-ins for publisher services the port does not ship:
// - Stove (Smilegate launcher login and cash shop SDK, Source/Client/Stove):
//   only used when the client is started with /stove_live or /stove_sandbox.
//   The port never is, so the manager reports that it could not start.
// - The embedded Internet Explorer browser (Source/Client/Browser): web pages
//   the client would show in-game open in the system browser instead.
// - The minidump crash handler (Client/Application/UnhandledExceptionHandler.cpp,
//   dbghelp): the port logs crashes through the platform layer (phase 8).
#include <string>
#include <vector>

#include <windows.h>
#include <shellapi.h>

#include "Client/Application/UnhandledExceptionHandler.h"
#include "Client/Browser/WebBrowser.h"
#include "Client/Stove/StoveMgr.h"
#include "UI/Window/UIWindowMgr.h"
#include "platform/Log.h"

// --- Stove ----------------------------------------------------------------------------

CStoveMgr* g_stoveMgr = nullptr;

CStoveMgr::CStoveMgr()
    : m_initialized(false), m_pendingOperation(0), m_environment(0), m_purchaseId(0), m_accessToken{}, m_memberNumber{}, m_gameUserId{} {
  PORT_LOG_WARN("Stove launcher login is not available in the port");
}

CStoveMgr::~CStoveMgr() = default;

const char* CStoveMgr::GetAccessToken() { return m_accessToken; }

void CStoveMgr::FetchAllProducts() {}

void CStoveMgr::FetchStoveTermsAgreement() {}

void CStoveMgr::RunCallback() {}

void CStoveMgr::StartPurchase(const std::vector<ITEM_INFO>&) {}

// --- Embedded browser -------------------------------------------------------------------

CWebBrowser::~CWebBrowser() = default;

bool CWebBrowser::Navigate(std::string address) {
  // ShellExecute also opens files and programs; only web addresses may pass.
  if (_strnicmp(address.c_str(), "http://", 7) != 0 && _strnicmp(address.c_str(), "https://", 8) != 0) {
    if (address.find(':') != std::string::npos || address.empty()) {
      PORT_LOG_WARN("Not opening %s: not a web address", address.c_str());
      return false;
    }
    address.insert(0, "http://");  // Internet Explorer accepted bare host names
  }
  PORT_LOG_INFO("Opening %s in the system browser", address.c_str());
  ShellExecuteA(nullptr, "open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  return true;
}

void CWebBrowser::Poll() {}

void CWebBrowser::ShowAuxiliary(unsigned char) {}

bool CWebBrowser::MatchesWindow(HWND) const { return false; }

// UIWindowMgr::EnsureSpecialBrowser (UIWindowMgr.cpp) creates this object once
// and keeps it even though there is no window, so the address the client then
// passes to Navigate() opens in the system browser.
CWebBrowser::CWebBrowser()
    : browser(nullptr),
      externalEvents(nullptr),
      site(nullptr),
      host(nullptr),
      browserWindow(nullptr),
      cursorState(0),
      auxiliaryVisible(0),
      padding_0019{},
      screenWidth(0),
      screenHeight(0),
      cookie(0),
      rebar(nullptr),
      combo(nullptr),
      barHeight(0),
      width(0),
      height(0),
      restoreOption(0),
      padding_003D{} {}

bool CWebBrowser::Create(HWND, HINSTANCE, int, int) { return false; }

// Defined in Client/Browser/BrowserPopupDispatch.cpp upstream, because the
// original executable keeps it among the browser's data, but used by game code
// (CHitLineEffect::RenderParticle, client/linkage/HitLineEffect.cpp). The
// browser units are not compiled, so the definition lives here.
float g_effectScaleSeventyPercent = 0.7f;

// --- Crash handler --------------------------------------------------------------------------

bool InitUnhandledExceptionHandler(int (*)()) { return true; }

void CleanupUnhandledExceptionHandler() {}
