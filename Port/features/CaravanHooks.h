// Hook points for Caravan's optional capabilities (Port/features).
//
// Caravan compiles the decompiled client itself, so it cannot hook the
// executable at run time like the rodecomp-plugins do. Instead Source/ calls
// these functions at a few places, each call inside #if defined(RODECOMP_PORT)
// so the matching x86 build never sees them:
//
//   Client/Application/Launcher.cpp  instance mutex, the data.grf load, around
//                                    InitializeServiceStrings, the first login screen
//   Archive/PakRegistry.cpp          PakRegistry::Read, PakRegistry::Exists
//   ThirdParty/lua/src/lauxlib.c     luaL_loadfile (C; see CaravanCustomPath)
//   UI/Window/UIWindow.cpp           DrawTextAt, DrawRightAlignedText
//   Network/Connection/Connection.cpp CConnection::Connect
//   Client/Session/Session.cpp       CSession::LoadExternalSettings
//   Client/Mode/ModeLifetime.cpp     CSession::SetServiceFlags
//   Contents/Tables/MessageTable.cpp DecodeMessageRot
//   Contents/Jobs/JobInheritance.cpp CSession::ValidateCharacterName
//   Client/Mode/LoginMode.cpp        the account login packet (CLoginMode::OnChangeState),
//                                    the login window's next state (CLoginMode::SendMsg)
//   UI/Items/UIItemWindows.cpp       UIItemWnd::OnCreate (the inventory's tabs)
//   UI/Lists/UIScrollBar.cpp         UITabControl::DrawVerticalTab
//   Contents/Actors/RenderObject.cpp CGameActor::UpdateMaxLevelAura
//   UI/Window/WindowMgrState.cpp     UIWindowMgr::SendFlagEffect
//   Client/Mode/ModeScreenshot.cpp   CMode::TakeScreenshot (the file extension)
//
// Plugin capabilities (Port/features/plugins/<Plugin>.cpp, one per plugin):
//   DisableDoram         Client/Session/Session.cpp: end of CSession::LoadExternalSettings
//   FreeIndoorCamera     Client/Session/Session.cpp: CSession::IsIndoorMapName
//   ChatFilters          Contents/Tables/ForbiddenWords.cpp: ForbiddenWords::Load;
//   ChatFilters          Contents/Items/ClientItemLists.cpp: CSession::IsDifferentName
//   ChatRepeat           Client/Mode/GameMode.cpp: CGameMode::ShowRestrictedNotice
//   FixMinimapWindowFps  UI/Acceptance/UIChooseSellBuyWnd.cpp: UIMinimapZoomWnd::SendMsg
//   CamAngle             Client/Mode/GameMode.cpp: end of InitializeCamera, ProcessRightButtonDrag's range
//   ClientFixes          UI/Text/TextWrapping.cpp: WrapRichText's "[...]" loop;
//   ClientFixes          Contents/Effects/Core/RagEffect.cpp: end of CRagEffect::TetraVortexPillar
//   KoreanNotices        Render/Renderer.cpp: CRenderer::DrawHourlyBanner;
//   KoreanNotices        Client/Mode/GameMode.cpp: InitializeState's Korean help block;
//   KoreanNotices        Client/Mode/GameModePackets.cpp: ProcessIncomingPackets' play-time notice
//   HideFeatures         UI/Window/UIWindowMgr.cpp: EnsureWindow, ProcessShortcutKey's Cash Shop hotkey;
//   HideFeatures         Render/Textures/TextureCache.cpp: TextureCache::Load;
//   HideFeatures         Client/Mode/GameMode.cpp: end of CGameMode::InitializeState
//   SlashCommands        Client/Mode/GameMode.cpp: CGameMode::ExecuteTalkType;
//   SlashCommands        Client/Mode/LoginMode.cpp: GetUserCountText;
//   SlashCommands        Client/Session/Session.cpp: end of CSession::GetTalkType;
//   SlashCommands        Contents/Configuration/ServiceOptions.cpp: SetOption, FindServiceOption
//   ChatBoxLimits        UI/Shortcuts/UIShortCutWnd.cpp, UI/Dialogs/UIMessageBox.cpp,
//   ChatBoxLimits        UI/Acceptance/UIChooseSellBuyWnd.cpp: the four input boxes' maximum = 70;
//   ChatBoxLimits        Client/Mode/GameModePackets.cpp: ZC_SAY_DIALOG / ZC_SAY_DIALOG2
//   InputLimits          UI/Dialogs/UIMessageBox.cpp: UILoginWnd's ID_LOGIN lengths;
//   InputLimits          UI/Login/UINewMakeCharWnd.cpp, UI/Login/UIChangeNameWnd.cpp: name lengths;
//   InputLimits          Client/Mode/GameMode.cpp: MM_REQ_MAKE_GUILD's space test
//   CharacterDeletion    Client/Mode/LoginMode.cpp: OnChangeState's character deletion state;
//   CharacterDeletion    UI/Acceptance/UIChooseSellBuyWnd.cpp: UIEmailAddressWnd::Paint;
//   CharacterDeletion    UI/Buttons/UITextButton.cpp: UISlotBmpButton::Paint
//   ApBarAllJobs         UI/Status/UIBasicInfoWnd.cpp: constructor, SetHeight, RefreshLayout, Paint;
//   ApBarAllJobs         Contents/UserData/NormalItemSlots.cpp: BasicInfoWndInfo::IsValid, Reset;
//   ApBarAllJobs         Client/Mode/GameMode.cpp: SendMsg's two player gauge cases;
//   ApBarAllJobs         UI/Window/UIWindowMgr.cpp: EnsureWindow(WID_BASICINFOWND)
//   NetworkTweaks        Network/Connection/Connection.cpp: CConnection::Connect (shared);
//   NetworkTweaks        Network/Packets/ExecutableDigestPacket.cpp: SendExecutableDigest;
//   NetworkTweaks        Security/ReassemblyPacketMgr.cpp: CReassemblyPacketImpl::Notify
//   IgnoreErrors         Script/LuaScript.cpp: LuaScript::Error;
//   IgnoreErrors         UI/Window/WindowDialogs.cpp: UIWindowMgr::Confirm
//   DataTweaks           Contents/Guild/GuildMgr.cpp: end of CGuildMgr::Create;
//   DataTweaks           Client/Session/Session.cpp: InitResourceNameTables' accessory names;
//   DataTweaks           Resource/Models/ModelResource.cpp: GrannyAnimationLibrary::GetAnimation;
//   DataTweaks           Resource/Models/AnimatedModelResource.cpp: the "too many vertex" box;
//   DataTweaks           Contents/Effects/Core/EffectLists.cpp: LoadMapEffectScript;
//   DataTweaks           Contents/Actors/Resources/StatusIconImages.cpp: GetEFSTImgFileName;
//   DataTweaks           Contents/Items/ItemInfoMgr.cpp: CItemInfoMgr::Load;
//   DataTweaks           Client/Mode/LoginMode.cpp: the character server choice;
//   DataTweaks           UI/Macro/UICaptchaPreviewWnd.cpp: both AddImageData;
//   DataTweaks           Contents/Actors/MercenaryAI.cpp: AiSkillGround, AiSkillObject
//
// Each capability is chosen at build time (CMake options CARAVAN_*, see
// Port/cmake/CaravanFeatures.cmake, or the wizard Port/tools/caravan_wizard.py).
// A capability that is off leaves the client's own behaviour: the functions
// then return at once.
#pragma once

#if defined(__cplusplus)
extern "C" {
#endif

// CARAVAN_CUSTOM_PATHS: the path to open in place of `path`, following the
// CustomPaths.toml built into the client (the CustomPaths plugin's format;
// CARAVAN_CUSTOM_PATHS_FILE or Port/features/defaults/CustomPaths.toml);
// `path` itself when nothing replaces it. The result stays valid for the
// life of the process. Called where the client opens files by name:
// PakRegistry::Read / Exists, luaL_loadfile, and the audio streams.
const char* CaravanCustomPath(const char* path);

#if defined(__cplusplus)
}

#include <cstdint>

class CGameActor;
class CGameMode;
class CGuildMgr;
class GrannyAnimationLibrary;
class CMode;
class CRagEffect;
class CSession;
class UIMinimapZoomWnd;
class PakRegistry;
class UITabControl;
struct lua_State;
struct sockaddr_in;

// CARAVAN_MULTIPLE_INSTANCES: true lets WinMain start although another client
// holds the "MutexInit" single-instance mutex.
bool CaravanAllowMultipleInstances();

// CARAVAN_DATA_INI: loads the archives listed in DATA.INI's [Data] section in
// place of WinMain's single data.grf; otherwise adds `dataGrf` as the client does.
void CaravanAddArchives(PakRegistry& registry, const char* dataGrf);

// CARAVAN_READ_DATA_FOLDER_FIRST (or clientinfo.xml's <readfolder>): true makes
// PakRegistry::Read try the loose file in the data folder before the archives.
bool CaravanReadDataFolderFirst();

// CARAVAN_CLIENTINFO: read clientinfo.xml before WinMain's
// InitializeServiceStrings and apply its first <connection> after it.
// CARAVAN_TEXT_CODE_PAGE: CaravanAfterServiceStrings sets g_textCodePage to
// CARAVAN_TEXT_CODE_PAGE_NUMBER for every langtype. It also tells the Linux /
// macOS shims the client's text code page (always; platform/TextInput.h).
void CaravanBeforeServiceStrings();
void CaravanAfterServiceStrings();

// CARAVAN_TEXT_CODE_PAGE: true makes CSession::ValidateCharacterName accept
// bytes above 0x7F. The America service (langtype 1) runs every chat line,
// chat room title and character name through it and answers "English only"
// (MSI_ENGLISHONLY) to an accented letter; with a Western text code page
// those letters are what the player meant to type.
bool CaravanAllowNonAsciiText();

// CARAVAN_SKIP_EULA: the login screen WinMain starts in, given its choice
// `mode` (g_loginStartMode): the licence agreement and the warning screen become
// the account step they lead to; other modes are kept.
int CaravanLoginStartMode(int mode);

// CARAVAN_SKIP_SSO: true makes the account login send the plain login packet
// (0x64: the account and password typed in the login window) for Korea,
// Brazil and France too, instead of the SSO packet (0x825) or the launcher's
// login, like the ClientInfo plugin's AlwaysSendLogin.
bool CaravanPlainAccountLogin();

// CARAVAN_CLIENTINFO: the state the login window's OK moves to, given the
// client's `state`. With a server from clientinfo.xml, the Korean agency step
// (kro-agency) becomes the account login on that server, as the ClientInfo
// plugin does; other states are kept.
int CaravanLoginWindowState(int state);

// CARAVAN_CLIENTINFO: true when the server comes from clientinfo.xml only;
// caravan's main() then ignores --server and RODECOMP_SERVER.
bool CaravanServerFromClientInfo();

// CARAVAN_CLIENTINFO: sends a connection the client addresses by host name
// (the login and agency servers) to clientinfo.xml's server and port.
// Character and map servers come as IP addresses from the server and are left alone.
// `socket` is the connection's socket, before connect(): CARAVAN_NETWORK_TWEAKS
// shares this hook point (features/plugins/PluginHooks.h).
void CaravanRedirectConnection(const char* overrideAddress, sockaddr_in* address, std::uintptr_t socket);

// CARAVAN_TRANSLATE_TEXT: replaces the Korean texts built into the client with
// English before the UI draws them; `text` and `bytes` are updated in place.
void CaravanTranslateText(const char*& text, int& bytes);

// CARAVAN_SERVICE_FIXES, after the ServiceFixes plugin's settings
// (a ServiceFixes.toml built into the client: CARAVAN_SERVICE_FIXES_FILE or
// Port/features/defaults/ServiceFixes.toml; a setting left out is on):
// KoreanExternalSettings: the service type whose Lua Files\service_*\ExternalSettings
// CSession::LoadExternalSettings loads; ServiceKorea for any `serviceType`,
// as the client's data may hold only service_korea.
int CaravanExternalSettingsService(int serviceType);
// NoMessageRot: true makes DecodeMessageRot leave the text as it is.
bool CaravanSkipMessageRot();
// ServiceFlags: true makes CSession::SetServiceFlags store the server's
// service flags for every service type.
bool CaravanAlwaysStoreServiceFlags();

// CARAVAN_INVENTORY_ICON_TABS (features/InventoryTabs.h): the inventory's
// tabs drawn from basic_interface\tab_pri_0N.bmp when the data has them.
// CaravanInventoryTabsCreated gives the inventory's tab control the strip's
// geometry once UIItemWnd::OnCreate added the tabs; CaravanDrawVerticalTab
// returns true when it drew tab `index` of `tabs` itself, so
// UITabControl::DrawVerticalTab draws no text tab.
void CaravanInventoryTabsCreated(UITabControl& tabs);
bool CaravanDrawVerticalTab(UITabControl& tabs, int index);

// CARAVAN_AURA_LIMITS (features/AuraLimits.h): true when the AuraLimits list
// built into the client (the Auras plugin's setting) chose `actor`'s max-level
// aura and sent its message, or cleared hasLevelAura when no entry matches;
// CGameActor::UpdateMaxLevelAura then skips the game's rules. False with the
// capability off or an empty list. Called after the "hide aura" check.
bool CaravanUpdateMaxLevelAura(CGameActor& actor);

// CARAVAN_FLAG_EMOTES (features/FlagEmotes.h): true when the Flags list built
// into the client (the FlagEmotes plugin's setting) names the emoticon of flag
// hotkey `hotkey` (HK_FLAG_n + 200) and it was sent to `mode` as
// MM_CASH_EMOTION; UIWindowMgr::SendFlagEffect then skips its per-service
// choice. False with the capability off or no name for that hotkey.
bool CaravanSendFlagEmote(CMode& mode, int hotkey);

// CARAVAN_PNG_SCREENSHOTS: the extension CMode::TakeScreenshot names its file
// with, given the client's `extension` (".jpg"): ".png" with the capability
// on, which the port's D3DXSaveSurfaceToFileA then writes as PNG.
const char* CaravanScreenshotExtension(const char* extension);

// --- Plugin capabilities ----------------------------------------------------
// Each follows the rodecomp-plugin of the same name, with that plugin's
// settings from a built-in <Plugin>.toml (features/BuiltInSettings.h). Off,
// each returns its "no change" answer.

// After CSession::LoadExternalSettings read the ExternalSettings tables.
// CARAVAN_DISABLE_DORAM: clears m_makeableDoram.
void CaravanExternalSettingsLoaded(CSession& session);

// CARAVAN_FREE_INDOOR_CAMERA: true makes CSession::IsIndoorMapName answer
// false, so every map gets the outdoor camera.
bool CaravanAllMapsOutdoor();

// CARAVAN_CHAT_FILTERS: true makes ForbiddenWords::Load refuse `name`
// (NoSwearFilter: manner.txt); true makes CSession::IsDifferentName answer
// "clearly different" (NoLookalikeWarning).
bool CaravanSkipForbiddenWords(const char* name);
bool CaravanNamesAlwaysDifferent();

// CARAVAN_CHAT_REPEAT: the repeat count CGameMode::ShowRestrictedNotice
// judges (it refuses the line at 2 or more), given the client's `grade`.
int CaravanChatRepeatGrade(int grade);

// CARAVAN_FIX_MINIMAP_WINDOW_FPS: true makes UIMinimapZoomWnd::SendMsg drop
// a town-button show / hide that would change nothing (returning 0).
bool CaravanSkipMinimapButtonCommand(UIMinimapZoomWnd& window, int message, std::intptr_t argument1,
                                     std::intptr_t argument2, std::intptr_t argument3, std::intptr_t argument4);

// CARAVAN_CAM_ANGLE: CaravanCameraInitialized runs at the end of
// CGameMode::InitializeCamera (the starting pitch); CaravanCameraTiltRange is
// the Shift+right-drag tilt range ProcessRightButtonDrag uses, given the
// client's `range` (20).
void CaravanCameraInitialized(CGameMode& mode);
float CaravanCameraTiltRange(float range);

// CARAVAN_CLIENT_FIXES: true makes WrapRichText skip its "[...]"
// keep-together loop (ItemDescBrackets); CaravanTetraVortexPillar runs at the
// end of CRagEffect::TetraVortexPillar (TetraVortexBlack).
bool CaravanIgnoreTextBrackets();
void CaravanTetraVortexPillar(CRagEffect& effect, char kind);

// CARAVAN_KOREAN_NOTICES: true makes CRenderer::DrawHourlyBanner draw
// nothing; true skips InitializeState's Korean help lines and play-time
// request (HelpMessage off); true marks the hourly play-time notice as shown
// (PlayTimeNotice off).
bool CaravanHideHourlyBanner();
bool CaravanSkipLoginHelp();
bool CaravanSkipPlayTimeNotice();

// CARAVAN_HIDE_FEATURES: true makes UIWindowMgr::EnsureWindow create no
// window `id` (Cash Shop, Roulette); true makes ProcessShortcutKey swallow
// the Cash Shop hotkey; CaravanTextureName is the name TextureCache::Load
// loads in place of `name` (GravityImages); CaravanMapLoaded runs at the end
// of CGameMode::InitializeState (ShowRoulette).
bool CaravanSuppressWindow(int id);
bool CaravanSwallowCashShopHotkey();
const char* CaravanTextureName(const char* name);
void CaravanMapLoaded(CGameMode& mode);

// CARAVAN_SLASH_COMMANDS: true when CGameMode::ExecuteTalkType's `talkType`
// was handled here (Who, HideBuildInfo); GetUserCountText's text, or null
// for the client's; the offset CSession::GetTalkType returns, given its own,
// with *talkType possibly rewritten (UnknownCommands). SetOption and
// FindServiceOption hold a CaravanOptionLookupScope while they run.
bool CaravanExecuteTalkType(CGameMode& mode, int talkType);
const char* CaravanUserCountText(unsigned short userCount);
int CaravanTalkTypeOffset(const char* text, int* talkType, int offset);
void CaravanBeginOptionLookup();
void CaravanEndOptionLookup();
struct CaravanOptionLookupScope {
  CaravanOptionLookupScope() { CaravanBeginOptionLookup(); }
  ~CaravanOptionLookupScope() { CaravanEndOptionLookup(); }
  CaravanOptionLookupScope(const CaravanOptionLookupScope&) = delete;
  CaravanOptionLookupScope& operator=(const CaravanOptionLookupScope&) = delete;
};

// CARAVAN_CHAT_BOX_LIMITS: the maximum of input box `box` (CaravanInputBox),
// given the client's `maximum` (70); true when a ZC_SAY_DIALOG (or, with
// `overlay`, ZC_SAY_DIALOG2) `packet` too long for the client's buffer was
// shown here.
enum CaravanInputBox { CaravanChatBox, CaravanChatRoomBox, CaravanWhisperBox, CaravanNpcInputBox };
int CaravanInputBoxLimit(int box, int maximum);
bool CaravanShowSayDialog(CGameMode& mode, const unsigned char* packet, bool overlay);

// CARAVAN_INPUT_LIMITS: whether UILoginWnd's ID_LOGIN accepts these lengths
// (the client's test: password >= 6 and ID >= 4); whether a character name
// of `length` is too short (the client's: < 4); true lets a guild name
// contain spaces. NonAsciiNames goes through CaravanAllowNonAsciiText.
bool CaravanLoginLengthsOk(int idLength, int passwordLength);
bool CaravanNameTooShort(int length);
bool CaravanAllowGuildNameSpaces();

// CARAVAN_CHARACTER_DELETION: while a CaravanDeletionServiceScope lives,
// g_serviceType is ServiceAmerica unless it is America, Germany or Brazil
// (UseEmail); CaravanDeletionCountdown, true with Countdown on, stores the
// time left until `deleteDate` in the slot's hour / minute / second, and the
// date line is then not drawn.
struct CaravanDeletionServiceScope {
  CaravanDeletionServiceScope();
  ~CaravanDeletionServiceScope();
  CaravanDeletionServiceScope(const CaravanDeletionServiceScope&) = delete;
  CaravanDeletionServiceScope& operator=(const CaravanDeletionServiceScope&) = delete;
  int saved;
};
bool CaravanDeletionCountdown(std::int32_t deleteDate, unsigned short* hour, unsigned short* minute,
                              unsigned short* second);

// CARAVAN_AP_BAR_ALL_JOBS: whether the AP bar is laid out, given the
// client's answer (`fourthJob`: IsTreeGroupThree of the displayed job).
bool CaravanApBar(bool fourthJob);

// CARAVAN_NETWORK_TWEAKS: true when SendExecutableDigest's packet was sent
// here (SendMD5Hash); CaravanPacketKeys runs after the packet-id keys are
// reset and may load the configured ones (PacketKeys). NoNagle and Proxy go
// through CaravanRedirectConnection.
bool CaravanSendExecutableDigest();
void CaravanPacketKeys(unsigned int* seed, unsigned int* multiplier, unsigned int* increment);

// CARAVAN_IGNORE_ERRORS: a CaravanLuaErrorScope lives while LuaScript::Error
// shows its box, which marks the box as a Lua error for the message box
// filter; true makes UIWindowMgr::Confirm drop the box `text` and answer 0
// (the quest windows' "not found" boxes, with Quest on).
struct CaravanLuaErrorScope {
  CaravanLuaErrorScope();
  ~CaravanLuaErrorScope();
  CaravanLuaErrorScope(const CaravanLuaErrorScope&) = delete;
  CaravanLuaErrorScope& operator=(const CaravanLuaErrorScope&) = delete;
};
bool CaravanSuppressConfirm(const char* text);

// CARAVAN_DATA_TWEAKS (features/plugins/DataTweaks.cpp), one hook per setting:
// EmblemMaxSize: CaravanGuildMgrCreated runs once CGuildMgr::Create made
// g_guildMgr, and sets its emblem size limit (m_maxEmblemSize).
void CaravanGuildMgrCreated(CGuildMgr& guildMgr);
// ViewIdLimit: runs after InitResourceNameTables read the 3000 headgear view
// names, and reads the ids above them from ReqAccName.
void CaravanAccessoryNamesLoaded(CSession& session);
// No3DBoneLimit: true when GrannyAnimationLibrary::GetAnimation's `job`
// (10 to 99) and `action` were handled here (the animation loaded when the
// file exists); GetAnimation then returns its slot. True from
// CaravanHideTooManyVertices drops the "too many vertex" error box.
bool CaravanLoadBoneAnimation(GrannyAnimationLibrary& library, unsigned job, unsigned action);
bool CaravanHideTooManyVertices();
// EffectToolAllMaps: true makes EffectLists::LoadMapEffectScript load the
// map's EffectTool script on maps without emitter effects too.
bool CaravanEffectToolAllMaps();
// StateIconsFromLub: true when only stateiconimginfo's answer counts;
// *fileName (the Lua result) is then what GetEFSTImgFileName returns, null
// for none.
bool CaravanStateIconFromLubOnly(const char** fileName);
// ItemInfoPerServer: true makes CItemInfoMgr::Load do nothing at launch;
// CaravanCharacterServerChosen runs once g_session.m_serverName is set and
// loads the item info, its main() given the server name.
bool CaravanDeferItemInfo();
void CaravanCharacterServerChosen();
// CaptchaBufferSize: the captcha images' decompression buffer, given the
// client's `size` (39600).
unsigned long CaravanCaptchaBufferSize(unsigned long size);
// HomunAiSkills: true when the AI's SkillGround / SkillObject call was
// handled here (any skill accepted), with its Lua result count in *results.
bool CaravanAiSkillGround(lua_State* state, int* results);
bool CaravanAiSkillObject(lua_State* state, int* results);

#endif  // __cplusplus
