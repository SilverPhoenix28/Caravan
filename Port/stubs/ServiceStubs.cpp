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
  PORT_LOG_INFO("Opening %s in the system browser", address.c_str());
  ShellExecuteA(nullptr, "open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  return true;
}

void CWebBrowser::Poll() {}

void CWebBrowser::ShowAuxiliary(unsigned char) {}

bool CWebBrowser::MatchesWindow(HWND) const { return false; }

// There is no in-game browser window; returning null makes callers skip it.
// Links the client opens through EnsureSpecialBrowser are lost until phase 8
// routes them to ShellExecute as well.
CWebBrowser* UIWindowMgr::EnsureSpecialBrowser(int, int) {
  PORT_TODO("UIWindowMgr::EnsureSpecialBrowser (in-game browser)");
  return nullptr;
}

CWebBrowser* UIWindowMgr::FindBrowser(HWND) { return nullptr; }

// Defined in Client/Browser/BrowserPopupDispatch.cpp upstream, because the
// original executable keeps it among the browser's data, but used by game code
// (CHitLineEffect::RenderParticle, client/linkage/HitLineEffect.cpp). The
// browser units are not compiled, so the definition lives here.
float g_effectScaleSeventyPercent = 0.7f;

// --- Crash handler --------------------------------------------------------------------------

bool InitUnhandledExceptionHandler(int (*)()) { return true; }

void CleanupUnhandledExceptionHandler() {}
