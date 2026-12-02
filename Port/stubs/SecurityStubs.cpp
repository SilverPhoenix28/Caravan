// Inert stand-ins for the anti-cheat / protector integration.
//
// The port contains no GameGuard (nProtect), Themida or GameGuard file-hash
// code: Source/Security/NProtectGameGuardMgr.cpp, ThemidaMgr.cpp,
// ProcessSecurity.cpp, FileSignatureVerifier.cpp and Source/Utility/Hash/
// GGHash*.cpp are excluded from the build (Port/sources.cmake). The client
// still calls into these classes, so each member below exists only to link and
// does nothing: managers "start" successfully, never report an error, and every
// check passes without looking at anything.
#include <string>

#include "Security/NProtectGameGuardMgr.h"
#include "Security/ProcessSecurity.h"
#include "Security/ThemidaMgr.h"
#include "Utility/Hash/GGHashMgr.h"

// --- GameGuard -------------------------------------------------------------------

CNProtectGameGuardMgr* g_nProtectGameGuardMgr = nullptr;

bool CNProtectGameGuardMgr::Create() {
  if (g_nProtectGameGuardMgr == nullptr) {
    g_nProtectGameGuardMgr = new CNProtectGameGuardMgr();
  }
  return true;
}

void CNProtectGameGuardMgr::Destroy() {
  delete g_nProtectGameGuardMgr;
  g_nProtectGameGuardMgr = nullptr;
}

CNProtectGameGuardMgr::~CNProtectGameGuardMgr() { DeleteCriticalSection(&m_lock); }

bool CNProtectGameGuardMgr::Initialize() { return true; }

void CNProtectGameGuardMgr::ProcessAuth(int, int) {}

void CNProtectGameGuardMgr::Stop() {}

void CNProtectGameGuardMgr::Tick() {}

bool CNProtectGameGuardMgr::HasError() { return false; }

std::string CNProtectGameGuardMgr::ErrorMessage() { return std::string(); }

void CNProtectGameGuardMgr::SetHwnd(HWND) {}

void CNProtectGameGuardMgr::IncrementCounter() {}

void CNProtectGameGuardMgr::SetError(const char*, int, std::string) {}

void CNProtectGameGuardMgr::Send(const char*) {}

// --- Themida -----------------------------------------------------------------------
// CThemidaMgr::IsProtected() is compiled out in the port (ThemidaMgr.h).

bool CThemidaMgr::Create() { return true; }

void CThemidaMgr::Destroy() {}

void CThemidaMgr::Check() {}

void CThemidaMgr::StopThread() {}

// --- GameGuard file hashes (CGGHashMgr) ------------------------------------------------

CGGHashMgr* g_ggHashMgr = nullptr;

CGGHashMgr::CGGHashMgr() : m_initialized(true), m_hash(nullptr) {}

CGGHashMgr::~CGGHashMgr() = default;

bool CGGHashMgr::Create() {
  if (g_ggHashMgr == nullptr) {
    g_ggHashMgr = new CGGHashMgr();
  }
  return true;
}

void CGGHashMgr::Destroy() {
  delete g_ggHashMgr;
  g_ggHashMgr = nullptr;
}

bool CGGHashMgr::IsValid() { return true; }

bool CGGHashMgr::VerifyFile(const char*) { return true; }

bool CGGHashMgr::VerifyBuffer(const char*, const unsigned char*, unsigned int) { return true; }

void CGGHashMgr::VerifyPendingFiles() {}

// --- Process checks (Source/Security/ProcessSecurity.cpp) ------------------------------

int RemoveProtectionTools() { return 0; }

BOOL IsLegacyWindows() { return FALSE; }
