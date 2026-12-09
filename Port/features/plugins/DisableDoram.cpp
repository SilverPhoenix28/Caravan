// CARAVAN_DISABLE_DORAM, after the DisableDoram plugin of rodecomp-plugins:
// the character creation screen offers no Doram, as if the server's
// ExternalSettings had MakeableRace.Doram = false.
//
// CSession::LoadExternalSettings is the only writer of m_makeableDoram (from
// that Lua table); the character creation windows read it to show the Doram
// tile as "coming soon" and refuse it. Clearing it once the settings are
// loaded is the plugin's decision. No settings.
#include "features/CaravanHooks.h"

#include "Client/Session/Session.h"

void CaravanExternalSettingsLoaded(CSession& session) {
#if defined(CARAVAN_DISABLE_DORAM)
  session.m_makeableDoram = false;
#else
  (void)session;
#endif
}
