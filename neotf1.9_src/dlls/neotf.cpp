#include "extdll.h"
#include "enginecallback.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "entity_state.h"
#include "dll.h"
#include "engine.h"

#include "neotf.h"
#include <direct.h>
#include "ntf_admin.h"		// NeoTF_AdminCommands / ...CvarCommand / ...CamCommand,
							// NeoTFAdminCamThink, NTF_MP3Playlist

// --- 1.9 init/registration layer, defined at the bottom of this file --------
void  NeoTFStartupMessages(void);
void  NeoTFRegisterCvars(void);
void  NeoTFRegisterCommands(void);
void  NeoTFRegisterUserMessages(void);
void  NeoTFSetFeatures(void);
void  NeoTFSetFeaturesAtMapChange(int iOldFeatures, int iOldFeatures2);
void  NeoTFMsgConsole(void);
void  NeoTFDumpMsgConsole(void);
void  NeoTFGetMsgConsole(void);
void  NeoTFDeleteMsgConsole(void);
void  NTF_SVReloadConfig(void);
void  NTF_SVExecConfigFile(void);
edict_t *NTF_GetBodyQueueHead(void);
int   NTF_BodyQueueFix(void);
void  NTF_HudHelpMsgAll(const char *pszText, int iChannel);
void  NeoTFLoadHelp(void);
void  NeoTFDisplayHelp(edict_t *pEntity, int iFile);
void  NeoTFSetTeamName(char *pszName, unsigned int iTeam);
void  NTF_InitPlayerWaypoints(void);
void  NTF_InitPlayerWaypoints(edict_t *pEntity);
void  NTF_InitPlayerVars(void);
void  NTF_InitPlayerVars(edict_t *pEntity);
void  NTF_InitPlayerList(void);
void  NTF_InitPlayerList(edict_t *pEntity);
int   NeoTFClientDisConnect(edict_t *pEntity);
void  NTF_InitAnimVars(edict_t *pEntity);
void  NeoTFKillSkullTrail(edict_t *pEntity);
int   UTIL_GetArmorClass(edict_t *pEntity);
int   NeoTFPyroHudTarget(edict_t *pEntity);
bool  NeoTFDemoHudTarget(edict_t *pEntity);   // ntf_specials.cpp @ 000c06f4
void  NTF_MedicHealScanner(edict_t *pEntity); // ntf_specials.cpp @ 00118180
bool  NeoTFIsFeignedSpy(edict_t *pEntity);    // this file, @ 00113070
void  NeoTFSendStatusBarText(edict_t *pEntity, char *pszText, int a3, int a4);
void  NeoTFMedicHeal(edict_t *pEntity);
void  NeoTFUpdateStatusBar(edict_t *pEntity);
bool  NeoTFIsAlly(int iTeamA, int iTeamB);
char *NeoTFLlamaPortUsage(void);
void  NeoTFMakeCivilian(edict_t *pEntity);
void  NeoTFLlamaRestore(edict_t *pEntity, bool bKill);
void  NeoTFDisplayRemoteAmmo(edict_t *pEntity, int iAircraft);
void  UTIL_HostSay(edict_t *pEntity, int iTeamOnly, char *pszMessage);
void  NeoTFExecClientCommand(edict_t *pEntity, char *pszCmd);
void  NeoTFKillThisPlayer(edict_t *pEntity, int iType);
extern int gmsgSayText;   // util.cpp
int   NeoTFPrintMGHealth(edict_t *pEntity, bool bConsole);
bool  NeoTFIsMultigun(edict_t *pEntity);
float NeoTFGetEntityHealthPercent(float flHealth, int iMax);
void  NeoTFPrecacheModels(void);
void  NeoTFPrecacheSounds(void);
extern char g_szMapWad[1024];
extern int  g_iAmmoMedikit, g_iAmmoDetpack, g_iMaxAmmoMedikit, g_iMaxAmmoDetpack;
extern int  g_iMaxAmmoShells, g_iMaxAmmoNails, g_iMaxAmmoRockets, g_iMaxAmmoCells;
extern bool g_bMapIsTFCWad;
float NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax);
void  NeoTFAddDHelixTrailToEntity(edict_t *pEntity, Vector vecA, Vector vecB,
                                  Vector vecC, int iWidth, bool bFlag, float flLife);
void  NeoTFBuildTimeConsole(void);
void  NTF_SVConTeamList(void);   void NTF_SVConExecPlayer(void);
void  NTF_SVConExecAll(void);    void NTF_SVConExecTeam(void);
void  NTF_SVConCreate(void);     void NTF_SVConRemoveEnt(void);
void  NTF_SVConCsay(void);       void NTF_SVConCommand(void);

extern int   ntfDidRegister;
extern float NextEntityCheck, NextMsgCheck;
extern float g_flNextGravityCheck, g_flConfigReloadTime, g_flBodyQueueDetectTime;
extern float g_flNextBodyQueueFix, g_flNextSpeedballCheck, g_flNextHudHelp;
extern int   g_iHudHelpIndex, g_iMaxMultiguns;
extern edict_t *g_pBodyQueueHead;   // ntf_svcmd.cpp

int precached_models[256];
int precached_sounds[256];

airstrike_t AirStrike[4];

enttimes_t EntTimes[NTF_MAX_ENTS];

entinfo_t EntInfo[NTF_MAX_ENTS];
entinfo2_t EntInfo2[NTF_MAX_ENTS];
entbool_t EntBool[NTF_MAX_ENTS];
spyinfo_t SpyInfo[NTF_MAX_ENTS];
char EntChar[NTF_MAX_ENTS][546];
int CurrAmmo[NTF_MAX_ENTS][40];

glyph_t Glyph[MAX_GLYPHS];

beacon_t Beacon[NTF_MAX_BEACONS];

modcmd_t ModCmd;

int GlyphCount;

int BeaconCount;

int Features;
int Features2;

char NTFVersion[32];

float NextCvarCheck;

int TeamAlly[4];

playervar_t PlayerVar[32];   // 0x6BFD40 per-player radar/landmine/medic state

// All 21 message-id globals, in the binary's own declaration order (they occupy
// one contiguous run of 4-byte slots, 0014d10c..0014d15c). See neotf.h.
int ntfMsgIdConcuss;
int ntfMsgIdDeathMsg;
int ntfMsgIdStatusIcon;
int ntfMsgIdItemPickup;
int ntfMsgIdDamage;
int ntfMsgIdMOTD;
int ntfMsgIdStatusText;
int ntfMsgIdStatusVal;
int ntfMsgIdSecAmmoVal;
int ntfMsgIdAmmoX;
int ntfMsgIdTextMsg;
int ntfMsgIdAmmoPickup;
int ntfMsgIdShowMenu;
int ntfMsgIdCurWeapon;
int ntfMsgIdWeaponList;
int ntfMsgIdHideWeapon;
int ntfMsgIdTeamNames;
int ntfMsgIdHudText;
int ntfMsgIdServerName;
int ntfMsgIdHudTextPro;
int ntfMsgIdSecAmmoIcon;

// ---------------------------------------------------------------------------
// NeoTF 1.9.0 server CVARs.
// Names, declaration order and default value strings were read directly out of
// the cvar_t globals in .data of the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004).
// ---------------------------------------------------------------------------
cvar_t ntf_logengmsg = {"ntf_logengmsg", "0"};
cvar_t ntf_feature_spychat = {"ntf_feature_spychat", "1"};
cvar_t ntf_feature_radar = {"ntf_feature_radar", "1"};
cvar_t ntf_feature_glyphs = {"ntf_feature_glyphs", "0"};  // 1.1 default was "1"
cvar_t ntf_feature_flashgren = {"ntf_feature_flashgren", "0"};  // 1.1 default was "1"
cvar_t ntf_feature_noplayerscores = {"ntf_feature_noplayerscores", "0"};
cvar_t ntf_feature_sgcamera = {"ntf_feature_sgcamera", "1"};
cvar_t ntf_feature_laserrocket = {"ntf_feature_laserrocket", "1"};
cvar_t ntf_feature_aquaspy = {"ntf_feature_aquaspy", "1"};
cvar_t ntf_feature_antimissile = {"ntf_feature_antimissile", "1"};
cvar_t ntf_feature_devmode = {"ntf_feature_devmode", "1"};  // 1.1 default was "0"
cvar_t ntf_feature_multigun = {"ntf_feature_multigun", "1"};
cvar_t ntf_feature_flamegun = {"ntf_feature_flamegun", "1"};
cvar_t ntf_feature_teslacoil = {"ntf_feature_teslacoil", "1"};
cvar_t ntf_feature_location = {"ntf_feature_location", "1"};
cvar_t ntf_feature_meddisp = {"ntf_feature_meddisp", "1"};
cvar_t ntf_feature_airstrike = {"ntf_feature_airstrike", "1"};
cvar_t ntf_feature_grenlaunch = {"ntf_feature_grenlaunch", "1"};
cvar_t ntf_feature_rocklaunch = {"ntf_feature_rocklaunch", "1"};
cvar_t ntf_feature_lrlaunch = {"ntf_feature_lrlaunch", "1"};  // NEW in 1.9
cvar_t ntf_feature_share_spy = {"ntf_feature_share_spy", "0"};  // NEW in 1.9
cvar_t ntf_feature_share_hwguy = {"ntf_feature_share_hwguy", "0"};  // NEW in 1.9
cvar_t ntf_feature_funkytrails = {"ntf_feature_funkytrails", "0"};  // NEW in 1.9
cvar_t ntf_feature_exclusive = {"ntf_feature_exclusive", "1"};  // NEW in 1.9
cvar_t ntf_feature_custommodels = {"ntf_feature_custommodels", "1"};  // 1.1 default was "0"
cvar_t ntf_flashgren_hurt_team = {"ntf_flashgren_hurt_team", "0"};
cvar_t ntf_feature_landmine = {"ntf_feature_landmine", "1"};  // NEW in 1.9
cvar_t ntf_feature_antigren = {"ntf_feature_antigren", "1"};  // NEW in 1.9
cvar_t ntf_feature_crowbarmg = {"ntf_feature_crowbarmg", "1"};  // NEW in 1.9
cvar_t ntf_feature_undisguise = {"ntf_feature_undisguise", "1"};  // NEW in 1.9
cvar_t ntf_feature_sensormines = {"ntf_feature_sensormines", "1"};  // NEW in 1.9
cvar_t ntf_feature_jetpack = {"ntf_feature_jetpack", "1"};  // NEW in 1.9
cvar_t ntf_auth_default = {"ntf_auth_default", "0"};  // NEW in 1.9
cvar_t ntf_max_remotes = {"ntf_max_remotes", "1"};  // NEW in 1.9
cvar_t ntf_max_multiguns = {"ntf_max_multiguns", "1"};  // NEW in 1.9
cvar_t ntf_max_antimissile = {"ntf_max_antimissile", "1"};  // NEW in 1.9
cvar_t ntf_max_landmines = {"ntf_max_landmines", "2"};  // NEW in 1.9
cvar_t ntf_max_sensormines = {"ntf_max_sensormines", "2"};  // NEW in 1.9
cvar_t ntf_airstrike_interval = {"ntf_airstrike_interval", "60"};  // NEW in 1.9
cvar_t ntf_mg_armor = {"ntf_mg_armor", "100"};  // NEW in 1.9
cvar_t ntf_landmine_armor = {"ntf_landmine_armor", "25"};  // NEW in 1.9
cvar_t ntf_cage_armor = {"ntf_cage_armor", "10"};  // NEW in 1.9
cvar_t ntf_antigren_armor = {"ntf_antigren_armor", "100"};  // NEW in 1.9
cvar_t ntf_antimissile_armor = {"ntf_antimissile_armor", "25"};  // NEW in 1.9
cvar_t ntf_sensormine_armor = {"ntf_sensormine_armor", "25"};  // NEW in 1.9
cvar_t ntf_jetpack_armor = {"ntf_jetpack_armor", "15"};  // NEW in 1.9
cvar_t ntf_flashgren_ammo = {"ntf_flashgren_ammo", "2"};  // NEW in 1.9
cvar_t ntf_ag_destroys_ng = {"ntf_ag_destroys_ng", "0"};  // NEW in 1.9
cvar_t ntf_ag_destroys_missile = {"ntf_ag_destroys_missile", "1"};  // NEW in 1.9
cvar_t ntf_ag_destroys_misc = {"ntf_ag_destroys_misc", "1"};  // NEW in 1.9
cvar_t ntf_old_remotes = {"ntf_old_remotes", "0"};  // NEW in 1.9
cvar_t ntf_apache_ammo = {"ntf_apache_ammo", "9"};  // NEW in 1.9
cvar_t ntf_disable_nobuild = {"ntf_disable_nobuild", "0"};  // NEW in 1.9
cvar_t ntf_feature_tripmine = {"ntf_feature_tripmine", "1"};  // NEW in 1.9
cvar_t ntf_max_tripmines = {"ntf_max_tripmines", "3"};  // NEW in 1.9
cvar_t ntf_tripmine_armor = {"ntf_tripmine_armor", "50"};  // NEW in 1.9
cvar_t ntf_capture_mg = {"ntf_capture_mg", "1"};  // NEW in 1.9
cvar_t ntf_feature_admin = {"ntf_feature_admin", "0"};  // NEW in 1.9
cvar_t ntf_version = {"ntf_version", "1.9.0"};  // NEW in 1.9
cvar_t ntf_max_cages = {"ntf_max_cages", "2"};  // NEW in 1.9
cvar_t ntf_cage_recage = {"ntf_cage_recage", "1"};  // NEW in 1.9
cvar_t ntf_cage_torture1 = {"ntf_cage_torture1", "0"};  // NEW in 1.9
cvar_t ntf_cage_torture2 = {"ntf_cage_torture2", "0"};  // NEW in 1.9
cvar_t ntf_cage_torture3 = {"ntf_cage_torture3", "0"};  // NEW in 1.9
cvar_t ntf_cage_cmdkill = {"ntf_cage_cmdkill", "0"};  // NEW in 1.9
cvar_t ntf_feature_teledisk = {"ntf_feature_teledisk", "1"};  // NEW in 1.9
cvar_t ntf_disk_malfunction = {"ntf_disk_malfunction", "1"};  // NEW in 1.9
cvar_t ntf_disk_telefrag = {"ntf_disk_telefrag", "1"};  // NEW in 1.9
cvar_t ntf_disk_charges = {"ntf_disk_charges", "5"};  // NEW in 1.9
cvar_t ntf_feature_statusbar = {"ntf_feature_statusbar", "1"};  // NEW in 1.9
cvar_t ntf_feature_freezethrower = {"ntf_feature_freezethrower", "1"};  // NEW in 1.9
cvar_t ntf_max_cryogen = {"ntf_max_cryogen", "5"};  // NEW in 1.9
cvar_t ntf_feature_shadowring = {"ntf_feature_shadowring", "1"};  // NEW in 1.9
cvar_t ntf_shadowring_time = {"ntf_shadowring_time", "20"};  // NEW in 1.9
cvar_t ntf_shadowring_noflag = {"ntf_shadowring_noflag", "0"};  // NEW in 1.9
cvar_t ntf_feature_bouncepad = {"ntf_feature_bouncepad", "1"};  // NEW in 1.9
cvar_t ntf_bouncepad_armor = {"ntf_bouncepad_armor", "50"};  // NEW in 1.9
cvar_t ntf_usebounce_armor = {"ntf_usebounce_armor", "10"};  // NEW in 1.9
cvar_t ntf_feature_displacer = {"ntf_feature_displacer", "1"};  // NEW in 1.9
cvar_t ntf_feature_biocannon = {"ntf_feature_biocannon", "1"};  // NEW in 1.9
cvar_t ntf_feature_samlauncher = {"ntf_feature_samlauncher", "1"};  // NEW in 1.9
cvar_t ntf_samlauncher_armor = {"ntf_samlauncher_armor", "75"};  // NEW in 1.9
cvar_t ntf_feature_hoverboard = {"ntf_feature_hoverboard", "1"};  // NEW in 1.9
cvar_t ntf_hoverboard_speed = {"ntf_hoverboard_speed", "300"};  // NEW in 1.9
cvar_t ntf_hoverboard_armordrain = {"ntf_hoverboard_armordrain", "3"};  // NEW in 1.9
cvar_t ntf_hoverboard_armor = {"ntf_hoverboard_armor", "10"};  // NEW in 1.9
cvar_t ntf_feature_mortar = {"ntf_feature_mortar", "1"};  // NEW in 1.9
cvar_t ntf_mortar_interval = {"ntf_mortar_interval", "3"};  // NEW in 1.9
cvar_t ntf_mortar_armor = {"ntf_mortar_armor", "50"};  // NEW in 1.9
cvar_t ntf_helptype = {"ntf_helptype", "2"};  // NEW in 1.9
cvar_t ntf_llamasounds = {"ntf_llamasounds", "1"};  // NEW in 1.9
cvar_t ntf_feature_togglemenu = {"ntf_feature_togglemenu", "1"};  // NEW in 1.9
cvar_t ntf_feature_hudtarget = {"ntf_feature_hudtarget", "1"};  // NEW in 1.9
cvar_t ntf_feature_admintools = {"ntf_feature_admintools", "1"};  // NEW in 1.9
cvar_t ntf_feature_snarks = {"ntf_feature_snarks", "1"};  // NEW in 1.9
cvar_t ntf_snark_armor = {"ntf_snark_armor", "10"};  // NEW in 1.9
cvar_t ntf_max_snarks = {"ntf_max_snarks", "5"};  // NEW in 1.9
cvar_t ntf_feature_saberdisc = {"ntf_feature_saberdisc", "1"};  // NEW in 1.9
cvar_t ntf_saberdisc_charge = {"ntf_saberdisc_charge", "20"};  // NEW in 1.9
cvar_t ntf_saberdisc_range = {"ntf_saberdisc_range", "768"};  // NEW in 1.9
cvar_t ntf_feature_beamladder = {"ntf_feature_beamladder", "1"};  // NEW in 1.9
cvar_t ntf_beamladder_autodisable = {"ntf_beamladder_autodisable", "0"};  // NEW in 1.9
cvar_t ntf_beamladder_armor = {"ntf_beamladder_armor", "50"};  // NEW in 1.9
cvar_t ntf_feature_voxtime = {"ntf_feature_voxtime", "1"};  // NEW in 1.9
cvar_t ntf_vox_interval = {"ntf_vox_interval", "60"};  // NEW in 1.9
cvar_t ntf_feature_airpod = {"ntf_feature_airpod", "1"};  // NEW in 1.9
cvar_t ntf_airpod_armor = {"ntf_airpod_armor", "50"};  // NEW in 1.9
cvar_t ntf_feature_powerup = {"ntf_feature_powerup", "1"};  // NEW in 1.9
cvar_t ntf_nailgren_fix = {"ntf_nailgren_fix", "0"};  // NEW in 1.9
cvar_t ntf_hudtextpro_fix = {"ntf_hudtextpro_fix", "0"};  // NEW in 1.9
cvar_t ntf_feature_flare = {"ntf_feature_flare", "1"};  // NEW in 1.9
cvar_t ntf_feature_hlmp3 = {"ntf_feature_hlmp3", "1"};  // NEW in 1.9
cvar_t ntf_feature_tentacle = {"ntf_feature_tentacle", "0"};  // NEW in 1.9
cvar_t ntf_feature_barnacle = {"ntf_feature_barnacle", "0"};  // NEW in 1.9
cvar_t ntf_feature_mappowerup = {"ntf_feature_mappowerup", "0"};  // NEW in 1.9
cvar_t ntf_feature_mapweapon = {"ntf_feature_mapweapon", "0"};  // NEW in 1.9
cvar_t ntf_feature_xentree = {"ntf_feature_xentree", "0"};  // NEW in 1.9
cvar_t ntf_feature_loadconfig = {"ntf_feature_loadconfig", "0"};  // NEW in 1.9
cvar_t ntf_hudhelp_interval = {"ntf_hudhelp_interval", "0"};  // NEW in 1.9
cvar_t ntf_test_value1 = {"ntf_test_value1", "1"};  // NEW in 1.9
cvar_t ntf_test_value2 = {"ntf_test_value2", "1"};  // NEW in 1.9
cvar_t ntf_test_value3 = {"ntf_test_value3", "1"};  // NEW in 1.9
cvar_t ntf_feature_devtest = {"ntf_feature_devtest", "0"};  // NEW in 1.9
cvar_t ntf_disabled = {"ntf_disabled", "0"};  // NEW in 1.9
cvar_t neotf = {"neotf", "0"};  // NEW in 1.9

void NeoTFGameDLLInit()
{
	sprintf(NTFVersion, "1.9.0");   // port-side: 1.1 set it here; 1.9 sets it via ntf_version

	NeoTFStartupMessages();
	NeoTFRegisterCvars();
	NeoTFRegisterCommands();

	g_flNextBodyQueueFix   = 0;
	g_flNextHudHelp        = 1000000000.0;
	g_flNextSpeedballCheck = 1000000000.0;
	GlyphCount             = 0;
	g_pBodyQueueHead       = NULL;
	g_iMaxMultiguns        = 0;
	g_iHudHelpIndex        = 0;

	NeoTFLoadHelp();
	NeoTFReadMsg();
}

// ---------------------------------------------------------------------------
// NeoTFPlayerPreThink @ 000eeae4, 0x1BA6 bytes -- 1.9.0.
//
// Recovered from NeoTF_i486.so.  Field names are the neotf.h names; where the
// binary touches a slot that neotf.h still calls unk_NN the unk_NN name is kept
// verbatim rather than invented over.
// ---------------------------------------------------------------------------
int NeoTFPlayerPreThink(edict_t *pEntity)
{
	// 000eeae4 guard chain: non-empty netname, live edict, classname "player".
	// 1.9 added the ->free test; 1.1 had only the two strcmps.
	if(FStrEq(STRING(pEntity->v.netname), "")) return 0;
	if(pEntity->free) return 0;
	if(!FStrEq(STRING(pEntity->v.classname), "player")) return 0;

	int idx = ENTINDEX(pEntity);

	// ---- 000eeb52 -- keep the spy's disguise record in step ----------------
	// A feigning spy counts as alive here, which is why IsAlive() is ORed with
	// the deadflag/NeoTFIsFeignedSpy pair.
	if((IsAlive(pEntity) || (pEntity->v.deadflag && NeoTFIsFeignedSpy(pEntity)))
	   && pEntity->v.team
	   && pEntity->v.playerclass == CLASS_SPY
	   && !NeoTFIsPlayerBot(pEntity))
	{
		if(pEntity->v.team && !SpyInfo[idx].DisguiseIndex)
			SpyInfo[idx].DisguiseIndex = pEntity->v.team;

		int iDisguiseClass = SpyInfo[idx].DisguiseClass;

		if(SpyInfo[idx].DisguiseIndex == pEntity->v.team && iDisguiseClass == CLASS_SPY)
			SpyInfo[idx].DisguiseTeam = 0;
		else
			SpyInfo[idx].DisguiseTeam = 1;
	}

	// ---- 000eec64 -- deferred HudText, the "ntf_hudtextpro_fix" workaround --
	// EntChar[idx][416] is the pending HudTextPro string; EntTimes.unk_128 is
	// its due time.  Neither slot has a better name in neotf.h yet.
	if((int)CVAR_GET_FLOAT("ntf_hudtextpro_fix"))
	{
		if(EntTimes[idx].unk_128 > 0 && EntTimes[idx].unk_128 < gpGlobals->time)
		{
			if(EntChar[idx][416])
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdHudText, NULL, pEntity);
					WRITE_STRING(&EntChar[idx][416]);
				MESSAGE_END();
				EntTimes[idx].unk_128 = 0;
				EntChar[idx][416]     = 0;
			}
		}
	}

	// ---- 000eeda0 -- one-shot welcome, gated by EntTimes.unk_84 ------------
	if(EntTimes[idx].unk_84 <= gpGlobals->time
	   && !NeoTFIsPlayerBot(pEntity)
	   && pEntity->v.playerclass
	   && pEntity->v.team)
	{
		char dest[1024];
		char s[1240];
		hudtextparms_t tp;

		EntBool[idx].unk_10  = 1;
		EntTimes[idx].unk_84 = gpGlobals->time + 1000000000.0f;

		strncpy(dest,
		        "vox/weapon(e10) elevator(e15) complex(e40) to _comma nearest(e25) overload(e20) team(e15) f",
		        1023);
		dest[1023] = 0;
		sprintf(s, "speak \"%s\"\n", dest);
		NeoTFExecClientCommand(pEntity, s);

		tp.x = -1.0f;  tp.y = -1.0f;
		tp.effect = 0;
		tp.r1 = 255; tp.g1 = 255; tp.b1 = 255; tp.a1 = 50;
		tp.r2 = 255; tp.g2 = 255; tp.b2 = 0;   tp.a2 = 50;
		tp.fadeinTime  = 2.0f;
		tp.fadeoutTime = 2.0f;
		tp.holdTime    = 5.0f;
		tp.fxTime      = 0.0f;
		tp.channel     = 1;

		// 1.9's UTIL_HudMessage takes (edict_t *, parms, text, int); the tree
		// keeps the SDK's (CBaseEntity *, parms, text).  The trailing 1 the
		// binary passes has no counterpart here.
		CBaseEntity *pCEnt = (CBaseEntity *)GET_PRIVATE(pEntity);
		if(pCEnt)
			UTIL_HudMessage(pCEnt, tp, "Welcome to NeoTF");
	}

	// ---- 000eef1e -- frozen players are pinned ----------------------------
	if(EntBool[idx].Frozen)
		pEntity->v.velocity = g_vecZero;

	// ---- 000eef5d -- 1 Hz self-heal tick ----------------------------------
	if(EntTimes[idx].unk_60 <= gpGlobals->time)
	{
		if(UTIL_FindEntityByOwner(pEntity, 2, (char *)"ntf_freezethrower")
		   || UTIL_FindEntityByOwner(pEntity, 2, (char *)"ntf_biocannon_infection")
		   || UTIL_FindEntityByOwner(pEntity, 5, (char *)"ntf_invis_powerup"))
		{
			NeoTFMedicHeal(pEntity);
		}
		EntTimes[idx].unk_60 = gpGlobals->time + 1.0f;
	}

	NTF_MedicHealScanner(pEntity);

	// ---- 000ef00f -- expire the heal cooldown ------------------------------
	if(EntTimes[idx].NextHeal > 0 && EntTimes[idx].NextHeal < gpGlobals->time)
		EntTimes[idx].NextHeal = 0;

	// ---- 000ef07f -- beam-ladder release ----------------------------------
	if(EntTimes[idx].LadderTouch3 > 0 && (Features2 & FEAT2_BEAMLADDER))
	{
		if(EntTimes[idx].LadderTouch3 <= gpGlobals->time)
		{
			if(pEntity->v.movetype == MOVETYPE_FLY)
				pEntity->v.movetype = MOVETYPE_WALK;
			if(pEntity->v.gravity < 1.0)
				pEntity->v.gravity = 1.0;
			EntTimes[idx].LadderTouch3 = 0;
		}
	}

	// ---- 000ef124 ---------------------------------------------------------
	if(EntInfo2[idx].ClassLock > 0)
		NTF_ClassLock(pEntity);

	// ---- 000ef150 -- the death reset --------------------------------------
	// A feigning spy is "dead" to the engine but must not be reset.
	if(pEntity->v.deadflag && !NeoTFIsFeignedSpy(pEntity))
	{
		// The binary works on the low bytes of these ints, not the whole int.
		unsigned char *pSGCam  = (unsigned char *)&EntInfo[idx].SGCamFlags;
		unsigned char *pMGFlag = (unsigned char *)&EntInfo[idx].MGFlags;

		if(pSGCam[0])
			NeoTFDeactivateRemoteCamera(pEntity);

		if(EntBool[idx].MenuA || EntBool[idx].MenuB)
			NeoTFClearMenu(pEntity);

		if(pEntity->v.playerclass == CLASS_SPY)
		{
			SpyInfo[idx].DisguiseClass = CLASS_SPY;
			SpyInfo[idx].DisguiseIndex = pEntity->v.team;
			SpyInfo[idx].DisguiseTeam  = 0;
		}

		EntTimes[idx].LastGlyph         = gpGlobals->time;
		EntTimes[idx].LastRadar         = gpGlobals->time;
		EntTimes[idx].SpawnTime         = gpGlobals->time;
		EntTimes[idx].LastSayEnemy      = gpGlobals->time;
		EntTimes[idx].LastAquaJet       = gpGlobals->time;
		EntTimes[idx].LastLaserRocket   = 0;
		EntTimes[idx].LastMultigun      = 0;
		EntTimes[idx].DieTime           = 0;
		EntTimes[idx].FlashDetonateTime = 0;
		EntTimes[idx].LastMedDisp       = gpGlobals->time;
		EntTimes[idx].EventTime         = gpGlobals->time;
		EntTimes[idx].unk_48            = 0;
		EntTimes[idx].unk_52            = gpGlobals->time;
		EntTimes[idx].LastStatusBar     = gpGlobals->time;
		EntTimes[idx].unk_60            = gpGlobals->time;
		EntTimes[idx].InfectionEnd      = 0;
		EntTimes[idx].unk_124           = 0;
		EntTimes[idx].InfectImmune      = 0;
		EntTimes[idx].LadderTouch1      = gpGlobals->time;
		EntTimes[idx].LadderTouch2      = gpGlobals->time;
		EntTimes[idx].LadderTouch3      = gpGlobals->time;
		EntTimes[idx].NextTalk          = gpGlobals->time;
		EntTimes[idx].NextMGBox         = gpGlobals->time;
		EntTimes[idx].LastPainSound     = gpGlobals->time;
		EntTimes[idx].unk_92            = gpGlobals->time;
		EntTimes[idx].unk_96            = gpGlobals->time;
		EntTimes[idx].unk_100           = 0;
		EntTimes[idx].NextHeal          = 0;

		((unsigned char *)&EntInfo[idx].DoneRespawnReset)[0] = 0;
		pSGCam[0]  = 0;
		pSGCam[1]  = 0;
		pMGFlag[0] = 0;
		pMGFlag[1] = 0;

		EntBool[idx].HoverBoardOn = 0;
		EntBool[idx].MenuA        = 0;
		EntBool[idx].MenuB        = 0;
		EntBool[idx].unk_6        = 0;
		EntBool[idx].SaberDiscOut = 0;
		EntBool[idx].unk_8        = 0;
		EntBool[idx].Frozen       = 0;
		EntBool[idx].AirPodOut    = 0;
		EntBool[idx].SnarkCamOn   = 0;
		EntBool[idx].Barnacled    = 0;
	}

	// ---- 000ef77c ---------------------------------------------------------
	if(Features & FEAT_NOPLAYERSCORES)
		pEntity->v.frags = 0;

	if(Features & FEAT_DISABLED)
		return 0;

	// ---- 000ef79c -- undo the spy-share fade once its stamp expires -------
	if(EntTimes[idx].unk_48 > 0 && EntTimes[idx].unk_48 <= gpGlobals->time)
	{
		pEntity->v.renderamt  = 255.0;
		pEntity->v.rendermode = kRenderNormal;
		EntTimes[idx].unk_48  = 0;
	}

	// ---- 000ef833/000efc42 -- the nearby-player scan (256 units) ----------
	CBaseEntity *pPlayer = NULL;

	while((pPlayer = UTIL_FindEntityByClassname(pPlayer, "player")) != NULL)
	{
		Vector vecDelta = pPlayer->pev->origin - pEntity->v.origin;

		bool bValid = false;

		if(((vecDelta.x * vecDelta.x) + (vecDelta.y * vecDelta.y) + (vecDelta.z * vecDelta.z)) < 65536.0
		   && pPlayer->pev->pContainingEntity != pEntity
		   && (!pPlayer->pev->deadflag || NeoTFIsFeignedSpy(pPlayer->pev->pContainingEntity))
		   && (!pEntity->v.deadflag || NeoTFIsFeignedSpy(pEntity)))
		{
			bValid = true;
		}

		if(!bValid)
			continue;

		// 000ef8db -- a friendly spy bleeds his invisibility onto whoever he
		// is standing next to, and both ends get a 0.25s stamp.
		if(pPlayer->pev->playerclass == CLASS_SPY
		   && (Features & FEAT_SHARE_SPY)
		   && pPlayer->pev->team == pEntity->v.team
		   && pEntity->v.playerclass != CLASS_SPY)
		{
			int iAmt = RANDOM_LONG(0, 48);

			pEntity->v.renderamt  = 0;
			pEntity->v.rendermode = kRenderTransColor;
			EntTimes[idx].unk_48  = gpGlobals->time + 0.25;

			pPlayer->pev->rendermode = kRenderTransColor;
			if(pPlayer->pev->button & IN_ATTACK)
				iAmt = 255;
			pPlayer->pev->renderamt = (float)iAmt;

			EntTimes[ENTINDEX(pPlayer->pev->pContainingEntity)].unk_48 =
				gpGlobals->time + 0.25;

			if(EntTimes[idx].EventTime <= gpGlobals->time)
			{
				int iOfs = -32;
				if(pEntity->v.flags & FL_DUCKING)
					iOfs += 14;

				Vector vecOrg = pEntity->v.origin + Vector(0, 0, (float)iOfs);

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, NULL, (edict_t *)NULL);
					WRITE_BYTE(TE_BEAMTORUS);
					WRITE_COORD(vecOrg.x);
					WRITE_COORD(vecOrg.y);
					WRITE_COORD(vecOrg.z);
					WRITE_COORD(vecOrg.x);
					WRITE_COORD(vecOrg.y);
					WRITE_COORD(vecOrg.z + 128.0);
					WRITE_SHORT(precached_models[0]);
					WRITE_BYTE(0);      // start frame
					WRITE_BYTE(0);      // frame rate
					WRITE_BYTE(4);      // life
					WRITE_BYTE(2);      // width
					WRITE_BYTE(0);      // noise
					WRITE_BYTE(128);    // r
					WRITE_BYTE(0);      // g
					WRITE_BYTE(128);    // b
					WRITE_BYTE(128);    // brightness
					WRITE_BYTE(0);      // scroll speed
				MESSAGE_END();

				EntTimes[idx].EventTime = gpGlobals->time + 0.25;
			}
		}

		// 000efbce -- a friendly HW guy shares his armour class' cap.
		if(pPlayer->pev->playerclass == CLASS_HWGUY
		   && (Features & FEAT_SHARE_HWGUY)
		   && pPlayer->pev->team == pEntity->v.team)
		{
			int   iArmorClass = UTIL_GetArmorClass(pEntity);
			float flArmor     = 0;

			if(iArmorClass == 1)      flArmor = 50.0;
			else if(iArmorClass == 2) flArmor = 100.0;
			else if(iArmorClass == 3) flArmor = 150.0;

			if(flArmor != 0 && flArmor > pEntity->v.armorvalue)
				pEntity->v.armorvalue = flArmor;
		}
	}

	// ---- 000efc5d -- stop spies drowning ----------------------------------
	if((Features & FEAT_AQUASPY)
	   && pEntity->v.playerclass == CLASS_SPY
	   && pEntity->v.waterlevel > 1)
	{
		pEntity->v.air_finished = gpGlobals->time + 1.0;
	}

	// ---- 000efc87 -- the pyro / demoman hud target icon -------------------
	if(!NeoTFIsPlayerBot(pEntity))
	{
		int iClass = pEntity->v.playerclass;

		if(iClass == CLASS_PYRO || iClass == CLASS_DEMOMAN)
		{
			Vector vecColour(0, 0, 0);
			bool   bOn;

			if(iClass == CLASS_PYRO)
			{
				bOn       = (NeoTFPyroHudTarget(pEntity) != 0);
				vecColour = Vector(0, 128, 255);
			}
			else
			{
				bOn       = (NeoTFDemoHudTarget(pEntity) != 0);
				vecColour = Vector(255, 255, 255);
			}

			if(bOn)
			{
				if(!EntBool[idx].unk_6)
				{
					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
						WRITE_BYTE(1);
						WRITE_STRING("suit_empty");
						WRITE_BYTE((int)vecColour.x);
						WRITE_BYTE((int)vecColour.y);
						WRITE_BYTE((int)vecColour.z);
					MESSAGE_END();

					EntBool[idx].unk_6 = 1;

					if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 2)
						NeoTFTalkEntity(pEntity, (char *)"DEBUG: HUD Target Icon ON\n");
				}
			}
			else if(EntBool[idx].unk_6 == 1)
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
					WRITE_BYTE(0);
					WRITE_STRING("suit_empty");
					WRITE_BYTE((int)vecColour.x);
					WRITE_BYTE((int)vecColour.y);
					WRITE_BYTE((int)vecColour.z);
				MESSAGE_END();

				EntBool[idx].unk_6 = 0;

				if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 2)
					NeoTFTalkEntity(pEntity, (char *)"DEBUG: HUD Target Icon OFF\n");
			}
		}
	}

	// ---- 000effee -- a primed flashgren goes off in hand, or is dropped ----
	if(EntInfo[idx].FlashGrenPrimed != 0
	   && (pEntity->v.deadflag
	       || (EntInfo[idx].FlashGrenPrimed + 4.0) <= gpGlobals->time))
	{
		UTIL_MakeVectors(pEntity->v.v_angle);

		edict_t *pFlash = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));

		// 000f0099 dereferences the new edict without checking it; guard it.
		if(pFlash)
		{
			m_DispatchSpawn(pFlash);

			pFlash->v.origin = pEntity->v.origin;
			pFlash->v.owner  = pEntity;
			pFlash->v.angles = Vector(0, pEntity->v.v_angle.y, 0);

			if(pEntity->v.deadflag)
			{
				pFlash->v.velocity = Vector(0, 0, 32);
				NeoTFLogCommand(pEntity, (char *)"ntf_dropped_flashgren");
			}
			else
			{
				// 000f0175: the binary builds this vector into stack slots and
				// then never stores it -- unlike the deadflag path above there
				// is no write to pFlash->v.velocity anywhere between 000f0175
				// and 000f0230, so a live thrower's gren is dropped at rest.
				// Reproduced as written; the store really is absent in 1.9.
				Vector vecThrow = pEntity->v.velocity
				                + gpGlobals->v_forward * 400
				                + Vector(0, 0, 32);
				(void)vecThrow;
			}

			pFlash->v.takedamage = DAMAGE_NO;
			pFlash->v.health     = 1;
			pFlash->v.movetype   = MOVETYPE_BOUNCE;
			pFlash->v.nextthink  = gpGlobals->time;
			pFlash->v.gravity    = 0.5;
			pFlash->v.friction   = 0.80000001f;
			pFlash->v.solid      = SOLID_BBOX;

			SET_MODEL(pFlash, "models/conc_grenade.mdl");
			UTIL_SetSize(VARS(pFlash), Vector(0, 0, 0), Vector(0, 0, 0));
			pFlash->v.classname = MAKE_STRING("ntf_flashgren");

			EntTimes[ENTINDEX(pFlash)].FlashDetonateTime =
				EntInfo[idx].FlashGrenPrimed + 4.0;
			EntInfo[idx].FlashGrenPrimed = 0;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
				WRITE_BYTE(0);
				WRITE_CHAR(100);
				WRITE_CHAR(95);
				WRITE_STRING("concussiongrenade");
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
			MESSAGE_END();
		}
	}

	// ---- 000f03e9 -- one-shot flashgren ammo publish for the sniper -------
	if((Features & FEAT_FLASHGREN)
	   && pEntity->v.playerclass == CLASS_SNIPER
	   && !EntBool[idx].unk_13)
	{
		int iAmmo = (int)NTF_SetCvarLimits("ntf_flashgren_ammo", 0.0, 4.0);

		iAmmo -= EntInfo[idx].UsedFlashGren;
		if(iAmmo < 0)
			iAmmo = 0;

		// CurrAmmo[idx][33] is the live secondary count, [37] its backup.
		int iPrev = CurrAmmo[idx][33];
		CurrAmmo[idx][37] = iPrev;
		CurrAmmo[idx][33] = iAmmo;

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoVal, NULL, pEntity);
			WRITE_BYTE(1);
			WRITE_BYTE(iAmmo);
		MESSAGE_END();

		EntBool[idx].unk_13 = 1;
	}

	// ---- 000f0548 -- the status bar --------------------------------------
	if(Features & FEAT_STATUSBAR)
	{
		if(gpGlobals->time > EntTimes[idx].unk_52)
		{
			NeoTFUpdateStatusBar(pEntity);
			EntTimes[idx].unk_52 = gpGlobals->time + 0.5;
		}

		unsigned char *pMGFlag = (unsigned char *)&EntInfo[idx].MGFlags;

		if(pMGFlag[1] && gpGlobals->time > EntTimes[idx].LastStatusBar)
		{
			if(EntInfo[idx].UsedMultigun)
			{
				pMGFlag[0] = 1;
			}
			else
			{
				NeoTFSendStatusBarText(pEntity, (char *)"", 0, -1);
				NeoTFSendStatusBarText(pEntity, (char *)"", 0, 2);
				pMGFlag[1] = 0;
			}
		}
	}

	return 0;
}

// NeoTFPlayerPostThink @ 000f068c -- the once-per-life respawn reset. Runs on
// the first post-think after a player is alive again and latches
// EntInfo.DoneRespawnReset so it cannot run twice per life.
int NeoTFPlayerPostThink(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);

	if(FStrEq(STRING(pEntity->v.netname), "")) return 0;
	if(pEntity->free) return 0;
	if(!FStrEq(STRING(pEntity->v.classname), "player")) return 0;
	if(Features & FEAT_DISABLED) return 0;
	if(pEntity->v.deadflag) return 0;
	if(EntInfo[idx].DoneRespawnReset) return 0;

	// Per-life counters (EntInfo).
	EntInfo[idx].SelectedSG        = 0;
	EntInfo[idx].UsedFlashGren     = 0;
	EntInfo[idx].UsedLaserRocket   = 0;
	EntInfo[idx].SGCamFlags        = 0;
	EntInfo[idx].UsedRemotes       = 0;
	EntInfo[idx].RemoteAmmo        = 0;
	EntInfo[idx].UsedTeleDisks     = 0;
	EntInfo[idx].UsedTeleCharges   = 0;
	EntInfo[idx].UsedFreezeThrower = 0;
	EntInfo[idx].SavedMaxspeed     = 0;
	EntInfo[idx].MortarMarker      = 0;

	// Per-life counters (EntInfo2).
	EntInfo2[idx].CurWeapon      = 0;
	EntInfo2[idx].unk_12         = 0;
	EntInfo2[idx].UsedShadowRing = 0;
	EntInfo2[idx].SamLevel       = 0;
	EntInfo2[idx].UsedSnarks     = 0;
	EntInfo2[idx].UsedSaberDisc  = 0;

	if(Features & FEAT_EXCLUSIVE)
		SET_VIEW(pEntity, pEntity);

	if(Features & FEAT_FREEZETHROWER)
	{
		// The binary passes edict+124 == pvPrivateData, i.e. the CBaseEntity.
		CBaseEntity *pCEnt = (CBaseEntity *)GET_PRIVATE(pEntity);
		if(pCEnt)
			UTIL_ScreenFade(pCEnt, Vector(0, 0, 255), 1.0, 2.0, 0, 0);
	}

	if((int)CVAR_GET_FLOAT("ntf_feature_biocannon"))
		NeoTFKillSkullTrail(pEntity);

	if(Features & FEAT_FLASHGREN)
		EntBool[idx].HoverBoardOn = 0;

	EntInfo[idx].DoneRespawnReset = 1;
	return 0;
}

int NeoTFDispatchKeyValue(edict_t *pEntity, KeyValueData *pkvd)
{
	// 1.9 @000f0a74: worldspawn contributes the map's "wad" list (used to decide
	// whether the HL item sounds need precaching); info_tfdetect contributes the
	// per-map ammo caps and the team alliance masks.
	if(FStrEq(STRING(pEntity->v.classname), "worldspawn"))
	{
		if(FStrEq(pkvd->szKeyName, "wad"))
		{
			g_szMapWad[0] = 0;
			strncpy(g_szMapWad, pkvd->szValue, sizeof(g_szMapWad) - 1);
			g_szMapWad[sizeof(g_szMapWad) - 1] = 0;
		}
	}
	else if(FStrEq(STRING(pEntity->v.classname), "info_tfdetect"))
	{
		if(FStrEq(pkvd->szKeyName, "ammo_medikit"))
			g_iAmmoMedikit = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "ammo_detpack"))
			g_iAmmoDetpack = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_medikit"))
			g_iMaxAmmoMedikit = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_detpack"))
			g_iMaxAmmoDetpack = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_shells"))
			g_iMaxAmmoShells = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_nails"))
			g_iMaxAmmoNails = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_rockets"))
			g_iMaxAmmoRockets = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "maxammo_cells"))
			g_iMaxAmmoCells = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "team1_allies"))
			TeamAlly[0] = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "team2_allies"))
			TeamAlly[1] = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "team3_allies"))
			TeamAlly[2] = atoi(pkvd->szValue);
		else if(FStrEq(pkvd->szKeyName, "team4_allies"))
			TeamAlly[3] = atoi(pkvd->szValue);
	}
    return 0;
}


// NeoTF 1.9: NeoTFFlashThink now lives in ntf_specials.cpp -- the 1.9 body is a
// rewrite rather than a patched 1.1 body. Prototype in ntf_specials.h.

int NeoTFDispatchUse(edict_t *pEntity, edict_t *pOther)
{
	/*
	 ALERT(at_console, "> %s used %s.\n", STRING(pOther->v.classname), STRING(pEntity->v.classname));
    return 0;
    */

    // 1.9.0 grew a devmode-gated log here and returns 0. Adding the explicit
    // return -- 1.1 fell off the end of a non-void function.
    // TODO(1.9 port): restore the "%s Received USE Cmd from %s, Index: %d"
    // log under FEAT_DEVMODE.
    return 0;
}

int NeoTFDispatchTouch(edict_t *pEntity, edict_t *pOther)
{
	// Med upgrading dispenser
    if((Features & FEAT_MEDDISP) && FStrEq(STRING(pEntity->v.classname), "building_dispenser") &&  FStrEq(STRING(pOther->v.classname), "player") && (pOther->v.playerclass == CLASS_MEDIC)) // NOTE: Change to CLASS_MEDIC
    {
    	NeoTFMedDispBuild(pOther, pEntity);
    }

	// Pyro upgrading multigun to flamegun ***REMOVED***
    /*
    if(CVAR_GET_FLOAT("ntf_feature_flamegun") && FStrEq(STRING(pEntity->v.classname), "ntf_multigun") && FStrEq(STRING(pOther->v.classname), "player") && (pOther->v.playerclass == CLASS_ENGINEER) && (pEntity->v.team == pOther->v.team)) // NOTE: Change to CLASS_PYRO
    {
    	NeoTFFlamegunBuild(pOther, pEntity);
    }
    */

    // Spy upgrading multigun to tesla coil
    if(CVAR_GET_FLOAT("ntf_feature_teslacoil") && FStrEq(STRING(pEntity->v.classname), "ntf_multigun") && FStrEq(STRING(pOther->v.classname), "player") && ((pOther->v.playerclass == CLASS_SCOUT) || (pOther->v.playerclass == CLASS_SPY)) && (pEntity->v.team == pOther->v.team)) // NOTE: Change to CLASS_SCOUT
    {
    	NeoTFTeslaCoilBuild(pOther, pEntity);
    }

    if(CVAR_GET_FLOAT("ntf_feature_grenlaunch") && FStrEq(STRING(pEntity->v.classname), "ntf_multigun") && FStrEq(STRING(pOther->v.classname), "player") && ((pOther->v.playerclass == CLASS_DEMOMAN) || (pOther->v.playerclass == CLASS_HWGUY)) && (pEntity->v.team == pOther->v.team)) // NOTE: Change to CLASS_DEMOMAN
    {
    	NeoTFGrenLaunchBuild(pOther, pEntity);
    }

    if(CVAR_GET_FLOAT("ntf_feature_rocklaunch") && FStrEq(STRING(pEntity->v.classname), "ntf_multigun") && FStrEq(STRING(pOther->v.classname), "player") && ((pOther->v.playerclass == CLASS_SOLDIER) || (pOther->v.playerclass == CLASS_PYRO)) && (pEntity->v.team == pOther->v.team)) // NOTE: Change to CLASS_SOLDIER
    {
    	NeoTFRockLaunchBuild(pOther, pEntity);
    }

    if(CVAR_GET_FLOAT("ntf_feature_lrlaunch") && FStrEq(STRING(pEntity->v.classname), "ntf_multigun") && FStrEq(STRING(pOther->v.classname), "player") && (pOther->v.playerclass == CLASS_ENGINEER) && (pEntity->v.team == pOther->v.team)) // NOTE: Change to CLASS_SNIPER
    {
    	NeoTFLRLaunchBuild(pOther, pEntity);
    }

	if(FStrEq(STRING(pEntity->v.classname), "ntf_flashgren"))
    {
    	// NOTE(1.9 port): was bare abs() on a float. Under Borland's <math.h>
    	// (which 1.1 was built with) that resolves to abs(double); under a
    	// stricter C++ library it silently truncates to int. Made explicit as
    	// fabs() -- the two only differ for |v.z| in [32,33). The 1.9 binary
    	// does not carry this code path in NeoTFFlashThink, so it could not be
    	// settled from the binary.
    	if(fabs(pEntity->v.velocity.z) > 32)
        {
        	switch ( RANDOM_LONG( 0, 2 ) )
          		{
        			case 0:	EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit1.wav", 0.5, ATTN_NORM);	break;
                	case 1:	EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit2.wav", 0.5, ATTN_NORM);	break;
                	case 2:	EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit3.wav", 0.5, ATTN_NORM);	break;
            	}
		}
    	return 1;
    }

    if((FStrEq(STRING(pEntity->v.classname), "ntf_airstrike_missile") || (FStrEq(STRING(pEntity->v.classname), "ntf_gl_grenade"))) && !FStrEq(STRING(pOther->v.classname), "ntf_grenlauncher") && (pEntity->v.movetype != MOVETYPE_NOCLIP))
    {
    	pEntity->v.velocity = Vector(0,0,0);
    	pEntity->v.nextthink = gpGlobals->time;
        if(FStrEq(STRING(pEntity->v.classname), "ntf_gl_grenade"))
	        pEntity->v.owner = pEntity->v.owner->v.euser1; // Reset teh real owner
    }

    if(FStrEq(STRING(pEntity->v.classname), "ntf_rocket") && !FStrEq(STRING(pOther->v.classname), "ntf_rocklauncher"))
    {
    	pEntity->v.velocity = Vector(0,0,0);
        pEntity->v.owner = pEntity->v.owner->v.euser1; // Reset teh real owner
    	pEntity->v.nextthink = gpGlobals->time;
    }
	return 0;
}

int NeoTFDispatchBlocked(edict_t *pEntity, edict_t *pOther)
{
	return 0;
}



// NeoTFClientPutInServer @ 001000d0 -- per-slot state reset for a joining
// client, then the player-only waypoint/playervar init.
int NeoTFClientPutInServer(edict_t *pEntity)
{
    if(Features & FEAT_DEVMODE)
        UTIL_LogPrintf("[NEOTF] NeoTFClientPutInServer: %p (%s<%d><%s><>)\n",
                       pEntity, STRING(pEntity->v.netname),
                       GETPLAYERUSERID(pEntity),
                       (*g_engfuncs.pfnGetPlayerAuthId)(pEntity));

    EntTimes[ENTINDEX(pEntity)].LastGlyph = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastRadar = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].SpawnTime = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastSayEnemy = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastAquaJet = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastLaserRocket = 0;
    EntTimes[ENTINDEX(pEntity)].DieTime = 0;
    EntTimes[ENTINDEX(pEntity)].EventTime = 0;

    EntInfo[ENTINDEX(pEntity)].UsedFlashGren = 0;
    EntInfo[ENTINDEX(pEntity)].UsedLaserRocket = 0;
    EntInfo[ENTINDEX(pEntity)].UsedAntiMissile = 0;
    EntInfo[ENTINDEX(pEntity)].UsedMultigun = 0;
    EntInfo[ENTINDEX(pEntity)].FlashGrenPrimed = 0;
    EntBool[ENTINDEX(pEntity)].DoneRespawnReset = 0;
    EntInfo[ENTINDEX(pEntity)].SelectedSG = NULL;
    EntInfo[ENTINDEX(pEntity)].SGCamFlags = 0;
    EntInfo[ENTINDEX(pEntity)].AquaJetOn = 0;
    EntInfo[ENTINDEX(pEntity)].DoneRespawnReset = 0;

    // Per-slot text records: [0..63] player IP (set in NeoTFClientConnect),
    // [64]/[96] the two name scratch fields, [128] the status-bar text.
    if(ENTINDEX(pEntity) >= 0 && ENTINDEX(pEntity) < NTF_MAX_ENTS)
    {
        EntChar[ENTINDEX(pEntity)][64]  = 0;
        EntChar[ENTINDEX(pEntity)][96]  = 0;
        EntChar[ENTINDEX(pEntity)][128] = 0;
    }

    if(FStrEq(STRING(pEntity->v.classname), "player"))
    {
        NTF_InitPlayerWaypoints(pEntity);
        NTF_InitPlayerVars(pEntity);
    }
	return 0;
}


int NeoTFDispatchSpawn(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	// Reset timers
    EntTimes[ENTINDEX(pEntity)].LastGlyph = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastRadar = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].SpawnTime = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastSayEnemy = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastAquaJet = gpGlobals->time;
    EntTimes[ENTINDEX(pEntity)].LastLaserRocket = 0;
    EntTimes[ENTINDEX(pEntity)].DieTime = 0;
    EntTimes[ENTINDEX(pEntity)].EventTime = 0;

    EntInfo[ENTINDEX(pEntity)].UsedFlashGren = 0;
    EntInfo[ENTINDEX(pEntity)].UsedLaserRocket = 0;
    EntInfo[ENTINDEX(pEntity)].UsedAntiMissile = 0;
    EntInfo[ENTINDEX(pEntity)].UsedMultigun = 0;
    EntInfo[ENTINDEX(pEntity)].FlashGrenPrimed = 0;
    EntBool[ENTINDEX(pEntity)].DoneRespawnReset = 0;
    EntInfo[ENTINDEX(pEntity)].SelectedSG = NULL;
    EntInfo[ENTINDEX(pEntity)].SGCamFlags = 0;
    EntInfo[ENTINDEX(pEntity)].AquaJetOn = 0;
    EntInfo[ENTINDEX(pEntity)].DoneRespawnReset = 0;

	// Check for worldspawn and precache stuff
	if (FStrEq(STRING(pEntity->v.classname), "worldspawn"))
    {
        // --- 1.9 worldspawn / map-init branch (00100f50) --------------------
        // Replaces the 1.1 body, which sampled Features inline and precached a
        // different (1.1-order) model/sound set. 1.9 delegates both to
        // NeoTFSetFeatures() and NeoTFPrecacheModels()/Sounds().
        NeoTFSetTeamName(NULL, 0);
        for(int t = 0; t < 4; ++t)
        {
            TeamAlly[t] = 0;
            AirStrike[t].NextCallTime = gpGlobals->time;
        }

        // The worldspawn "wad" key was captured by NeoTFDispatchKeyValue; a map
        // built on tfc.wad already ships the HL item sounds, so they are skipped.
        g_bMapIsTFCWad = false;
        if(g_szMapWad[0])
            g_bMapIsTFCWad = UTIL_IsSubstring(g_szMapWad, "tfc.wad", 1) ? true : false;

        NextCvarCheck   = gpGlobals->time;
        NextEntityCheck = gpGlobals->time;
        NextMsgCheck    = gpGlobals->time + 300.0;
        MapStart        = (int)CVAR_GET_FLOAT("mp_teamplay");

        g_flNextGravityCheck    = gpGlobals->time + 10.0;
        g_flNextSpeedballCheck  = gpGlobals->time + 12.0;
        g_flConfigReloadTime    = gpGlobals->time + 10.0;
        g_iMaxMultiguns         = (int)CVAR_GET_FLOAT("ntf_max_multiguns");
        g_iHudHelpIndex         = 0;
        g_flNextHudHelp         = gpGlobals->time + 60.0;
        g_flBodyQueueDetectTime = gpGlobals->time + 3.0;
        g_pBodyQueueHead        = NULL;
        g_flNextBodyQueueFix    = gpGlobals->time + 60.0;

        NTF_InitPlayerWaypoints();
        NTF_InitPlayerVars();
        NTF_InitPlayerList();

        NeoTFSetFeatures();
        NeoTFSetFeaturesAtMapChange(0, 0);

        // Warpath ships its own models/sounds that clash with ours.
        if(FStrEq(STRING(gpGlobals->mapname), "warpath"))
        {
            if(Features2 & FEAT2_DEVTEST)
            {
                CVAR_SET_FLOAT("ntf_feature_devtest", 0);
                Features2 &= ~FEAT2_DEVTEST;
            }
            if(Features2 & FEAT2_TENTACLE)
            {
                UTIL_LogPrintf("[NEOTF] Disabling Tentacle models/sounds for Warpath Map.\n");
                CVAR_SET_FLOAT("ntf_feature_tentacle", 0);
                Features2 &= ~FEAT2_TENTACLE;
            }
            if(Features2 & FEAT2_XENTREE)
            {
                UTIL_LogPrintf("[NEOTF] Disabling Xen Tree models for Warpath Map.\n");
                CVAR_SET_FLOAT("ntf_feature_xentree", 0);
                Features2 &= ~FEAT2_XENTREE;
            }
        }

        if(Features & FEAT_DISABLED)
        {
            UTIL_LogPrintf("[NEOTF] ALL NeoTF features disabled for this map!\n");
        }
        else
        {
            NeoTFPrecacheModels();
            NeoTFPrecacheSounds();
            if(Features & FEAT_GLYPHS)
                NeoTFLoadGlyphs();
            if(Features & FEAT_LOCATION)
            {
                AreaDefInit();
                AreaDefLoad(0);
            }
            NeoTFReadAuthList();
            NeoTFReadWelcomeMsg();
        }
    }
    else if(FStrEq(STRING(pEntity->v.classname), "player"))
    {
        // 1.9 initialises a spawning player's animation state here.
        NTF_InitAnimVars(pEntity);
    }
    return 0;
}

// NeoTFClientConnect @ 00101e6c -- stash the connecting client's address with
// the ":port" suffix stripped, then hand off to the welcome message.
void NeoTFClientConnect( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ]  )
{
	char s[64];
	memset(s, 0, sizeof(s));
	if(pszAddress)
	{
		strncpy(s, pszAddress, sizeof(s));
		s[sizeof(s) - 1] = 0;
		char *pColon = strchr(s, ':');
		if(pColon)
			*pColon = 0;
	}

	// The binary writes this into the 546-byte-stride EntChar record ("s1" in
	// the listing is the same array): EntChar[idx][0..63] is the player IP.
	int idx = ENTINDEX(pEntity);
	if(idx >= 0 && idx < NTF_MAX_ENTS)
	{
		strncpy(EntChar[idx], s, 64);
		EntChar[idx][63] = 0;
	}

	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] NeoTFClientConnect: 0x%x (%s)\n", pEntity, s);

	NeoTFWelcomeMsg(pEntity);
}

void NeoTFSpyChat(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
    char tString[8192];
    char mString[8192];
    int counter;
	if(Cmd_Argc()>1 && FStrEq(Cmd_Argv(0),"say_team") && !FStrEq(Cmd_Argv(1),""))
    {
    	pCEntity=NULL;
    	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
    	{
         	if(pCEntity->pev->playerclass==CLASS_SPY && pCEntity->pev->team!=pEntity->v.team && !(TeamAlly[pEntity->v.team-1] & (1<<pCEntity->pev->team)) && ((pEntity->v.origin - pCEntity->pev->origin).Length() < SPYCHAT_MAX_RANGE))
            {
                if(Cmd_Args()[0] == '\"')
	            	sprintf(mString, "%s", &Cmd_Args()[1]);
                else
	            	sprintf(mString, "%s", Cmd_Args());
                if(mString[strlen(mString)-1] == '\"')
	                mString[strlen(mString)-1] = '\0';
                for(counter=0;counter<strlen(mString);counter++)
                	{
                    if(RANDOM_LONG(0,(pEntity->v.origin - pCEntity->pev->origin).Length())>RANDOM_LONG(SPYCHAT_MAX_RANGE/4,SPYCHAT_MAX_RANGE))
                    	mString[counter]+=RANDOM_LONG(-10,10);
                    }
            	sprintf(tString, "(ENEMY) %s: %s\n", STRING(pEntity->v.netname), mString);
                pCEntity->PrintTalk(tString);
                // Let's try it with the new FakeSay functions -- hell, it might even give it some COLOUR! ;)
                // CBaseEntity *pCEntity = CBaseEntity::Instance(pEntity);
                // pCEntity->FakeSayToPlayer(pCEntity->edict(), mString);
            }
    	}
    }

    // Send fake teamchat messages
    // On second thoughts, this might be too evil so I'm removing it
    /*

    if((Cmd_Argc()>1) && FStrEq(Cmd_Argv(0), "say_enemy") && !FStrEq(Cmd_Argv(1),"") && (pEntity->v.playerclass==CLASS_SPY) && ((gpGlobals->time - EntTimes[ENTINDEX(pEntity)].LastSayEnemy) > 5))
    {
        char SayString[8192];
	    CBaseEntity *pTarget;
	    CBaseEntity *pClosest;
        CBaseEntity *pPlayer;
        pPlayer = CBaseEntity::Instance(pEntity);
	    pTarget = NULL;
        pClosest = NULL;
	    while(pTarget = UTIL_FindEntityByClassname(pTarget, "player"))
	    {
            if((pTarget->pev->team >= 1 && pTarget->pev->team <= 4) && (pTarget->pev->team != pEntity->v.team) && !(TeamAlly[pTarget->pev->team-1] & (1<<pEntity->v.team)))
            {
		        if(pClosest == NULL) pClosest = pTarget;
		        if((pTarget->pev->origin - pEntity->v.origin).Length() < (pClosest->pev->origin - pEntity->v.origin).Length()) pClosest = pTarget;
            }
	    }
        if(pClosest == NULL)
        {
        	pPlayer->PrintTalk("> Couldn't find a suitable player to use say_enemy with!\n");
            return;
        }
        pTarget = pClosest;

        sprintf(SayString, "say_team %s;", Cmd_Args());
        CLIENT_COMMAND(ENT(pTarget->pev), SayString);
        EntTimes[ENTINDEX(pEntity)].LastSayEnemy = gpGlobals->time;
    }
    */
}

// NeoTF 1.9: NeoTFRadar now lives in ntf_specials.cpp -- the 1.9 body is a
// rewrite rather than a patched 1.1 body. Prototype in ntf_specials.h.

void NeoTFGlyph(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
    char tString[8192];
    int counter;
    int GlyphNumber = -1;
	if(Cmd_Argc()>1 && (FStrEq(Cmd_Argv(0),"glyph_team") || FStrEq(Cmd_Argv(0),"icon_team")) && (!pEntity->v.deadflag) && (gpGlobals->time - EntTimes[ENTINDEX(pEntity)].LastGlyph > GLYPH_INTERVAL))
    {
    	//Check if this glyph is valid
        for(counter=0;counter<GlyphCount;counter++)
        {
        	if(FStrEq(Glyph[counter].Name, Cmd_Argv(1)))
            	GlyphNumber = counter;
        }
        if(GlyphNumber != -1)
        {
	    	pCEntity=NULL;
	    	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
	    	{
	        	if(pCEntity->pev->team==pEntity->v.team || (TeamAlly[pEntity->v.team-1] & (1<<pCEntity->pev->team)))
	            {
					// byte (entity index of player)
					// coord (vertical offset) ( attachment origin.z = player origin.z + vertical offset )
					// short (model index)
					// short (life * 10 );
					MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, ENT(pCEntity->pev));
						WRITE_BYTE(TE_PLAYERATTACHMENT);
	                    WRITE_BYTE(ENTINDEX(pEntity));
	                    WRITE_COORD(88);
	                    WRITE_SHORT(Glyph[GlyphNumber].SpriteIndex);
	                    WRITE_SHORT(GLYPH_TIME);
					MESSAGE_END();
	            }
	    	}
            EntTimes[ENTINDEX(pEntity)].LastGlyph = gpGlobals->time;
        }
    }


	if(Cmd_Argc()>1 && (FStrEq(Cmd_Argv(0),"glyph") || FStrEq(Cmd_Argv(0),"icon")) && (!pEntity->v.deadflag) && (gpGlobals->time - EntTimes[ENTINDEX(pEntity)].LastGlyph > GLYPH_INTERVAL))
    {
    	//Check if this glyph is valid
        for(counter=0;counter<GlyphCount;counter++)
        {
        	if(FStrEq(Glyph[counter].Name, Cmd_Argv(1)))
            	GlyphNumber = counter;
        }
        if(GlyphNumber != -1)
        {
	    	pCEntity=NULL;
	    	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
	    	{
				MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, ENT(pCEntity->pev));
					WRITE_BYTE(TE_PLAYERATTACHMENT);
                    WRITE_BYTE(ENTINDEX(pEntity));
                    WRITE_COORD(88);
                    WRITE_SHORT(Glyph[GlyphNumber].SpriteIndex);
                    WRITE_SHORT(GLYPH_TIME);
				MESSAGE_END();
	    	}
            EntTimes[ENTINDEX(pEntity)].LastGlyph = gpGlobals->time;
        }
    }

   	if(Cmd_Argc()==1 && (FStrEq(Cmd_Argv(0),"glyph_list") || FStrEq(Cmd_Argv(0),"icon_list")))
    {
        pCEntity = CBaseEntity::Instance(pEntity);
    	for(counter=0;counter<GlyphCount;counter++)
        {
        	sprintf(tString, "> Glyph: %s\n", Glyph[counter].Name);
        	pCEntity->PrintConsole(tString);
        }
        sprintf(tString, "> %d glyphs.\n", GlyphCount);
        pCEntity->PrintConsole(tString);
    }
}

void NeoTFLoadGlyphs(void)
{
	FILE *glyphfile;
#ifndef __linux__
    glyphfile = fopen("tfc\\ntf_glyphs.txt","rt");
#else
    glyphfile = fopen("tfc/ntf_glyphs.txt","rt");
#endif
    if(glyphfile)
    	ALERT(at_console, "{NeoTF} File glyphs.txt found, loading glyphs.\n");
    else
    	ALERT(at_console, "{NeoTF} File glyphs.txt not found, not loading glyphs.\n");
    GlyphCount = 0;
    // Gotta keep the filename recorded in the array too because if the string is corrupted HL's model index gets all screwed.
    while(fscanf(glyphfile, "%s%s", Glyph[GlyphCount].Name, Glyph[GlyphCount].FileName)==2)
    {
    	Glyph[GlyphCount].SpriteIndex = PRECACHE_MODEL(Glyph[GlyphCount].FileName);
    	GlyphCount++;
    }
    fclose(glyphfile);
    ALERT(at_console, "{NeoTF} Loaded %d glyphs.\n", GlyphCount);
}

// NeoTF 1.9: NeoTFFlashGren now lives in ntf_specials.cpp -- the 1.9 body is a
// rewrite rather than a patched 1.1 body. Prototype in ntf_specials.h.

void NeoTFSGCamera(edict_t *pEntity)
{
	if(FStrEq(Cmd_Argv(0), "sgcam_switch"))
    {
    	int Next = NeoTFGetNextSG(pEntity);
        if(Next)
        	EntInfo[ENTINDEX(pEntity)].SelectedSG = Next;
        else
        	EntInfo[ENTINDEX(pEntity)].SelectedSG = NULL;

        if(EntInfo[ENTINDEX(pEntity)].SGCamFlags && EntInfo[ENTINDEX(pEntity)].SelectedSG)
        {
        	NeoTFDeactivateRemoteCamera(pEntity);
        	NeoTFActivateRemoteCamera(pEntity, INDEXENT(EntInfo[ENTINDEX(pEntity)].SelectedSG));
        }
    }

    if(FStrEq(Cmd_Argv(0), "+sgcam") && !EntInfo[ENTINDEX(pEntity)].SGCamFlags)
    {
    	edict_t *pSelected;
        pSelected = INDEXENT(EntInfo[ENTINDEX(pEntity)].SelectedSG);
    	if(pSelected && !pSelected->free)
        {
        	if(FStrEq(STRING(pSelected->v.classname), "building_sentrygun") && NeoTFGetSGTeam(pSelected)==pEntity->v.team)
            {
            	NeoTFDeactivateRemoteCamera(pEntity);
	        	NeoTFActivateRemoteCamera(pEntity, pSelected);
                EntInfo[ENTINDEX(pEntity)].SGCamFlags = 1;
            }
            else
            {
            	EntInfo[ENTINDEX(pEntity)].SelectedSG = NeoTFGetNextSG(pEntity);
                pSelected = INDEXENT(EntInfo[ENTINDEX(pEntity)].SelectedSG);
                if(pSelected && !pSelected->free && FStrEq(STRING(pSelected->v.classname), "building_sentrygun") && NeoTFGetSGTeam(pSelected)==pEntity->v.team)
                {
                	NeoTFDeactivateRemoteCamera(pEntity);
		        	NeoTFActivateRemoteCamera(pEntity, pSelected);
	                EntInfo[ENTINDEX(pEntity)].SGCamFlags = 1;
                }
            }
        }
        else
        {
	        EntInfo[ENTINDEX(pEntity)].SelectedSG = NeoTFGetNextSG(pEntity);
            pSelected = INDEXENT(EntInfo[ENTINDEX(pEntity)].SelectedSG);
            if(pSelected && !pSelected->free && FStrEq(STRING(pSelected->v.classname), "building_sentrygun") && NeoTFGetSGTeam(pSelected)==pEntity->v.team)
            {
            NeoTFDeactivateRemoteCamera(pEntity);
	       	NeoTFActivateRemoteCamera(pEntity, pSelected);
            EntInfo[ENTINDEX(pEntity)].SGCamFlags = 1;
            }
        }
    }

    if(FStrEq(Cmd_Argv(0), "-sgcam") && EntInfo[ENTINDEX(pEntity)].SGCamFlags)
    {
    	NeoTFDeactivateRemoteCamera(pEntity);
        EntInfo[ENTINDEX(pEntity)].SGCamFlags = 0;
    }
}

int NeoTFGetSGTeam(edict_t *pEntity)
{
	// Thankyou, botman :)
    
	int ColourMap;

    ColourMap = pEntity->v.colormap;

    if(ColourMap == 0xA096)
    	return 1;
    if(ColourMap == 0x04FA)
    	return 2;
    if(ColourMap == 0x372D)
    	return 3;
    if(ColourMap == 0x6E64)
    	return 4;

   	//ALERT(at_console, "SG TEAM: UNKNOWN\n");
    return 0;
}

int NeoTFGetNextSG(edict_t *pEntity)
{
	edict_t *pSelected;
	CBaseEntity *pCSelected;
	pSelected = INDEXENT(EntInfo[ENTINDEX(pEntity)].SelectedSG);
	pCSelected = NULL;

	// Determine if current camera is valid
	if(pSelected && pSelected->free)
    {
    	pSelected = NULL;
    }

	pCSelected = CBaseEntity::Instance(pSelected);

	do
	{
    	//ALERT(at_console, "LOOKING FOR SG...\n");
		pCSelected = UTIL_FindEntityByClassname(pCSelected, "building_sentrygun");
	} while(pCSelected && NeoTFGetSGTeam(ENT(pCSelected->pev))!=pEntity->v.team);
	if(pCSelected) return ENTINDEX(ENT(pCSelected->pev));
    //ALERT(at_console, "FIRST PASS: NO SG FOUND!\n");
    // If above search returned NULL, try once more to loop back to the start
    if(!pCSelected)
    {
		do
		{
	    	//ALERT(at_console, "LOOKING FOR SG...\n");
			pCSelected = UTIL_FindEntityByClassname(pCSelected, "building_sentrygun");
		} while(pCSelected && NeoTFGetSGTeam(ENT(pCSelected->pev))!=pEntity->v.team);
    }
    if(pCSelected) return ENTINDEX(ENT(pCSelected->pev));
    //ALERT(at_console, "SECOND PASS: NO SG FOUND!\n");
  	return NULL;
}

void NeoTFActivateRemoteCamera(edict_t *pPlayer, edict_t *pEntity)
{
	//ALERT(at_console, "SPAWNING CAMERA\n");
	// Create a ntf_camera entity
    edict_t *pCamera;

    pCamera = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
    DispatchSpawn(pCamera);
    pCamera->v.origin = pEntity->v.origin;
    if(FStrEq(STRING(pEntity->v.classname), "building_sentrygun"))
    	pCamera->v.origin = pCamera->v.origin + Vector(0, 0, 16);
    pCamera->v.angles = pEntity->v.angles;
    pCamera->v.velocity = pEntity->v.velocity;
    pCamera->v.takedamage = DAMAGE_NO;
    pCamera->v.solid = SOLID_NOT;
    pCamera->v.owner = pPlayer;
    pCamera->v.euser1 = pEntity;
    pCamera->v.movetype = MOVETYPE_NOCLIP;
    pCamera->v.classname = MAKE_STRING("ntf_camera");
    pCamera->v.nextthink = gpGlobals->time;
    pCamera->v.renderamt = 0;
    pCamera->v.rendermode = kRenderTransColor;
    pCamera->v.renderfx = kRenderFxNone;
   	SET_MODEL(pCamera, "models/nail.mdl");
    SET_VIEW(pPlayer, pCamera);
}

void NeoTFDeactivateRemoteCamera(edict_t *pPlayer)
{
	CBaseEntity *pCCamera;
    pCCamera = NULL;
    while(pCCamera = UTIL_FindEntityByClassname(pCCamera, "ntf_camera"))
    {
    	if(pCCamera->pev->owner == pPlayer)
        {
			//ALERT(at_console, "REMOVING CAMERA\n");
        	pCCamera->pev->flags |= FL_KILLME;
        }
    }
    SET_VIEW(pPlayer, pPlayer);
}

void NeoTFLaserRocket(edict_t *pEntity)
{
	if((FStrEq(Cmd_Argv(0), "laserrocket") || FStrEq(Cmd_Argv(0), "_special2")) && !pEntity->v.deadflag)
    {
    	CBaseEntity *pCLauncher;
        CBaseEntity *pCClosest;
        CBaseEntity *pCPlayer;
        CBaseEntity *pCTarget;
        TraceResult tr;
        bool foundlaser = 0;
        edict_t *pRocket;
        pCPlayer = CBaseEntity::Instance(pEntity);
        pCLauncher = NULL;
        pCClosest = NULL;
        pCTarget = NULL;
        // First find this sniper's dot
        while(!foundlaser && (pCTarget = UTIL_FindEntityByClassname(pCTarget, "laser_spot")))
        {
        	if(!FNullEnt(pCTarget->pev->owner) && (!pCTarget->pev->owner->free))
            {
            	if(pCTarget->pev->owner == pEntity)
                	foundlaser = 1;
            }
        }

        if(foundlaser == 0) return;

        while(pCLauncher = UTIL_FindEntityByClassname(pCLauncher, "ntf_amlauncher"))
        {
        	UTIL_TraceLine(pCTarget->pev->origin, pCLauncher->pev->origin, dont_ignore_monsters, pCTarget->edict(), &tr);
            if((tr.pHit == pCLauncher->edict()) && (EntInfo[ENTINDEX(pCLauncher->edict())].UsedLaserRocket < LASERROCKET_AMMO) && (gpGlobals->time - EntTimes[ENTINDEX(pCLauncher->edict())].LastLaserRocket > LASERROCKET_INTERVAL) && (pCLauncher->pev->team == pCPlayer->pev->team))
            {
            	if(pCClosest==NULL)
                	pCClosest = pCLauncher;
                else
                {
                	if((pCLauncher->pev->origin - pCPlayer->pev->origin).Length() < (pCClosest->pev->origin - pCPlayer->pev->origin).Length())
                    	pCClosest = pCLauncher;
                }
            }
        }

        pCLauncher = NULL;

        while(pCLauncher = UTIL_FindEntityByClassname(pCLauncher, "player"))
        {
        	UTIL_TraceLine(pCTarget->pev->origin, pCLauncher->pev->origin, dont_ignore_monsters, pCTarget->edict(), &tr);
            if((tr.pHit == pCLauncher->edict()) && (EntInfo[ENTINDEX(pCLauncher->edict())].UsedLaserRocket < LASERROCKET_AMMO) && (gpGlobals->time - EntTimes[ENTINDEX(pCLauncher->edict())].LastLaserRocket > LASERROCKET_INTERVAL) && (pCLauncher->pev->team == pCPlayer->pev->team) && ((pCLauncher->pev->playerclass == LASERROCKET_CLASS1) || (pCLauncher->pev->playerclass == LASERROCKET_CLASS2)) && (!pCLauncher->pev->deadflag))
            {
            	if(pCClosest==NULL)
                	pCClosest = pCLauncher;
                else
                {
                	if((pCLauncher->pev->origin - pCPlayer->pev->origin).Length() < (pCClosest->pev->origin - pCPlayer->pev->origin).Length())
                    	pCClosest = pCLauncher;
                }
            }
        }

        if(pCClosest == NULL) return;

        pCLauncher = pCClosest;

        EntInfo[ENTINDEX(pCLauncher->edict())].UsedLaserRocket++;
        EntTimes[ENTINDEX(pCLauncher->edict())].LastLaserRocket = gpGlobals->time;

		EMIT_SOUND(pCLauncher->edict(), CHAN_VOICE, "weapons/sgun1.wav", 1, ATTN_NORM);
       	pRocket = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
        pRocket->v.origin = pCLauncher->pev->origin;
        pRocket->v.owner = pCPlayer->edict();
        DispatchSpawn(pRocket);
        pRocket->v.angles = Vector(90, 0, 0);
        pRocket->v.velocity = pCLauncher->pev->velocity + Vector(0, 0, 1024);
        pRocket->v.euser1 = pCTarget->edict();
        pRocket->v.classname = MAKE_STRING("ntf_laserrocket");
        pRocket->v.movetype = MOVETYPE_BOUNCEMISSILE;
        pRocket->v.nextthink = gpGlobals->time;
        pRocket->v.fuser1 = gpGlobals->time+15;
        pRocket->v.dmg = LASERROCKET_DAMAGE;
        pRocket->v.effects |= EF_LIGHT;

   		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );

   		WRITE_BYTE( TE_BEAMFOLLOW );
		WRITE_SHORT( ENTINDEX(pRocket) );
		WRITE_SHORT( precached_models[0] );
		WRITE_BYTE( 40 ); // life
		WRITE_BYTE( 4 ); // width
		WRITE_BYTE( 255 ); // r
		WRITE_BYTE( 127 ); // g
		WRITE_BYTE( 0 ); // b
		WRITE_BYTE( 192 ); // brightness

        MESSAGE_END();
    }
}

void NeoTFAquaSpy(edict_t *pEntity)
{
	if(FStrEq(Cmd_Argv(0), "+aquajet"))
    {
    	if(gpGlobals->time - EntTimes[ENTINDEX(pEntity)].LastAquaJet > 2)
		 	EMIT_SOUND(pEntity, CHAN_ITEM, "doors/doormove2.wav", 1, ATTN_NORM);
    	EntInfo[ENTINDEX(pEntity)].AquaJetOn = 1;
	    EntTimes[ENTINDEX(pEntity)].LastAquaJet = gpGlobals->time;
	}
    if(FStrEq(Cmd_Argv(0), "-aquajet"))
    {
    	EntInfo[ENTINDEX(pEntity)].AquaJetOn = 0;
    }
}

void NeoTFAntiMissile(edict_t *pEntity)
{
	if(FStrEq(Cmd_Argv(0), "buildamlauncher") && (EntInfo[ENTINDEX(pEntity)].UsedAntiMissile < ANTIMISSILE_BUILDUSES) && !pEntity->v.deadflag)
    {
    	TraceResult tr;
        UTIL_MakeVectors(pEntity->v.v_angle);
        UTIL_TraceLine(pEntity->v.origin, pEntity->v.origin + Vector(gpGlobals->v_forward.x*32, gpGlobals->v_forward.y*32, 0), dont_ignore_monsters, pEntity, &tr);
        if(tr.flFraction==1.0)
        {
	    	if(pEntity->v.armorvalue >= ANTIMISSILE_REQUIREDARMOR)
	        {
	        	pEntity->v.armorvalue -= ANTIMISSILE_REQUIREDARMOR;
	 			EMIT_SOUND(pEntity, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
	 	    	edict_t *pAM;
		        pAM = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		        DispatchSpawn(pAM);
		        pAM->v.origin = pEntity->v.origin;
		        pAM->v.angles = pEntity->v.v_angle;
		        pAM->v.angles.x = 0;
                pAM->v.angles.z = 0;
		        UTIL_MakeVectors(pEntity->v.v_angle);
		        pAM->v.velocity = pEntity->v.velocity * 0.5 + gpGlobals->v_forward * 256 + Vector(0,0,128);
		        pAM->v.euser1 = pEntity;
		        pAM->v.owner = pEntity;
		        pAM->v.takedamage = DAMAGE_YES;
		        pAM->v.health = 100000;
		        pAM->v.movetype = MOVETYPE_TOSS;
		        pAM->v.solid = SOLID_BBOX;
		        pAM->v.team = pEntity->v.team;
		        SET_MODEL(pAM, "models/w_battery.mdl");
				UTIL_SetSize(VARS(pAM), Vector(-16, -16, 0), Vector(16, 16, 16));
		        pAM->v.classname = MAKE_STRING("ntf_amlauncher");
		        pAM->v.nextthink = gpGlobals->time;
		        EntInfo[ENTINDEX(pEntity)].UsedAntiMissile++;
	        }
	        else
	        {
		        CBaseEntity *pCEntity;
		        pCEntity = CBaseEntity::Instance(pEntity);
		        pCEntity->PrintTalk("> You need 25 armor to build this.\n");
	        }
        }
        return;
    }

	if(FStrEq(Cmd_Argv(0), "buildamlauncher") && (EntInfo[ENTINDEX(pEntity)].UsedAntiMissile >= ANTIMISSILE_BUILDUSES) && !pEntity->v.deadflag)
    {
    	CBaseEntity *pCEntity;
        pCEntity = CBaseEntity::Instance(pEntity);
        pCEntity->PrintTalk("> You already have an anti-missile launcher.\n");
        return;
    }

    if(FStrEq(Cmd_Argv(0), "detamlauncher"))
    {
    	CBaseEntity *pCLauncher;
        edict_t *pBomb;
        pCLauncher = NULL;
        EntInfo[ENTINDEX(pEntity)].UsedAntiMissile = 0;
        while(pCLauncher = UTIL_FindEntityByClassname(pCLauncher, "ntf_amlauncher"))
        {
        	if(pCLauncher->pev->euser1 == pEntity)
            {
            	pCLauncher->pev->flags |= FL_KILLME;
                pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
                DispatchSpawn(pBomb);
                pBomb->v.origin = pCLauncher->pev->origin;
                pBomb->v.velocity = Vector(0,0,0);
                pBomb->v.dmg = 100;
                pBomb->v.owner = pEntity;
                pBomb->v.effects |= EF_NODRAW;
                pBomb->v.nextthink = gpGlobals->time;
                pBomb->v.classname = MAKE_STRING("ntf_amlauncher_detonation");
            }
        }
        return;
    }
}

bool NeoTFAntiMissileLauncherThink(edict_t *pEntity)
{
	CBaseEntity *pCMissile;
    edict_t *pAMM;
    TraceResult tr;
    pCMissile = NULL;
    while(pCMissile = UTIL_FindEntityInSphere(pCMissile, pEntity->v.origin, ANTIMISSILE_RANGE))
    {
    	// Find any rockets in range
        if(!FNullEnt(pCMissile->pev->owner) && !ENT(pCMissile->pev)->free && !FNullEnt(pEntity->v.euser1))
        {
        UTIL_TraceLine(pEntity->v.origin, pCMissile->pev->origin, dont_ignore_monsters, pEntity, &tr);
    	if((FStrEq(STRING(pCMissile->pev->classname), "tf_rpg_rocket") || FStrEq(STRING(pCMissile->pev->classname), "tf_ic_rocket")) && (pCMissile->pev->owner->v.team != pEntity->v.team) && ((tr.vecEndPos-pCMissile->pev->origin).Length()<64))
        {
            if(!pCMissile->pev->iuser2)
            {
            	pCMissile->pev->iuser2 = 1;
				EMIT_SOUND(pEntity, CHAN_ITEM, "weapons/electro5.wav", 1, ATTN_NORM);
            	pAMM = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
                DispatchSpawn(pAMM);
                pAMM->v.origin = pEntity->v.origin + Vector(0,0,4);
                pAMM->v.owner = pEntity->v.euser1;
                pAMM->v.angles = Vector(90,0,0);
                pAMM->v.velocity = Vector(0,0,512);
                pAMM->v.euser1 = ENT(pCMissile->pev);
                pAMM->v.movetype = MOVETYPE_BOUNCEMISSILE;
                pAMM->v.classname = MAKE_STRING("ntf_amm");
                pAMM->v.fuser1 = gpGlobals->time + 4;
                pAMM->v.nextthink = gpGlobals->time;
                pAMM->v.dmg = 5;
                pAMM->v.effects |= EF_LIGHT;

	       		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
					WRITE_BYTE( TE_BEAMFOLLOW );
					WRITE_SHORT( ENTINDEX(pAMM) );
					WRITE_SHORT( precached_models[0] );
					WRITE_BYTE( 10 ); // life
					WRITE_BYTE( 2 ); // width
					WRITE_BYTE( 255 ); // r
					WRITE_BYTE( 127 ); // g
					WRITE_BYTE( 0 ); // b
					WRITE_BYTE( 192 ); // brightness
	            MESSAGE_END();
            }
        }
        }
    }


    // Check to see that it isn't dead

    if(FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free || (pEntity->v.health <= (100000-ANTIMISSILE_HEALTH)) || (pEntity->v.team != pEntity->v.euser1->v.team) || (pEntity->v.euser1->v.playerclass!=CLASS_SNIPER))
    {
		edict_t *pBomb;
		if(EntInfo[ENTINDEX(pEntity->v.euser1)].UsedAntiMissile>0) EntInfo[ENTINDEX(pEntity->v.euser1)].UsedAntiMissile--;
		pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		DispatchSpawn(pBomb);
		pBomb->v.origin = pEntity->v.origin;
		pBomb->v.velocity = Vector(0,0,0);
		pBomb->v.dmg = 100;
		pBomb->v.owner = pEntity->v.euser1;
		pBomb->v.effects |= EF_NODRAW;
		pBomb->v.nextthink = gpGlobals->time;
		pBomb->v.classname = MAKE_STRING("ntf_amlauncher_detonation");
		pEntity->v.flags |= FL_KILLME;
    }

    if((pEntity->v.flags & FL_ONGROUND) && ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() > 32))
    {
    	pEntity->v.owner = NULL;
    }
    
    pEntity->v.nextthink = gpGlobals->time + 0.1;
    return 1;
}

bool NeoTFAMMThink(edict_t *pEntity)
{
	if(pEntity->v.euser1->free) return 0;
	if((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() < 32)
    {
    	pEntity->v.euser1->v.flags |= FL_KILLME;
    	return 0;
    }
	pEntity->v.velocity = pEntity->v.velocity * 0.2 + (pEntity->v.euser1->v.origin - pEntity->v.origin).Normalize() * 1024;
	if(pEntity->v.velocity.Length() > 2000)
		pEntity->v.velocity = 2000 * pEntity->v.velocity.Normalize();
	pEntity->v.nextthink = gpGlobals->time + 0.05;
	if(pEntity->v.fuser1 < gpGlobals->time)
		return 0;
	else
		return 1;

}

bool NeoTFLocation(edict_t *pEntity)
{
	// Search the say or say_team string for %l and replace with the player's location

    if((FStrEq(Cmd_Argv(0), "say") || FStrEq(Cmd_Argv(0), "say_team")) && (Cmd_Argc() >= 1))
    {
		static char *New_Args;
    	if(strstr(Cmd_Args(), "%l")) // display own location
        {
        	// Find the nearest beacon the player has LOS to
            CBaseEntity *pCPlayer = CBaseEntity::Instance(pEntity);
            TraceResult tr;
            int ClosestBeacon = -1;
            int ClosestRange = 8192; // So we don't have to keep calculating it
            int counter;
            char location[512];
            char buf[8192];
            for(counter = 0; counter<BeaconCount; counter++)
            {
            	// Perform range check first to cut down on the number of necessary tracelines
            	if((pCPlayer->pev->origin - Beacon[counter].origin).Length() < ClosestRange)
                {
            	UTIL_TraceLine(Beacon[counter].origin, pCPlayer->pev->origin, ignore_monsters, pCPlayer->edict(), &tr);
	                if((tr.vecEndPos - pCPlayer->pev->origin).Length() < 8)
	                {
                    	ClosestBeacon = counter;
                        ClosestRange = (pCPlayer->pev->origin - Beacon[counter].origin).Length();
	                }
                }
            }
            if(ClosestBeacon == -1)
            	sprintf(location, "unknown location");
            else
            	sprintf(location, "%s", Beacon[ClosestBeacon].name);
            New_Args = UTIL_StringSearchReplace("%l", location, Cmd_Args());

            // Client command = bad for some reason in SP but not in MP
            CLIENT_COMMAND(pEntity, "%s %s;", Cmd_Argv(0), New_Args);

             // Finally a way that works: it's very similar to botman's fake commands
             /*
             ModCmd.Argc = 2;
             if(FStrEq(Cmd_Argv(0), "say"))
             	sprintf(ModCmd.Argv1, "say");
             if(FStrEq(Cmd_Argv(0), "say_team"))
             	sprintf(ModCmd.Argv1, "say_team");
             sprintf(ModCmd.Argv2, "%s", New_Args);
             sprintf(ModCmd.Args, "%s", New_Args);
             // ALERT(at_console, "Modifying command (%d): %s %s\n", ModCmd.Argc, ModCmd.Argv1, ModCmd.Args);
             ModCmd.Modified = 1;

             // ClientCommand(pEntity);
             */
             return 1; // return 1 forces TFC to ignore this command
        }

    	if(strstr(Cmd_Args(), "%p")) // display location being looked at
        {
        	// Find the nearest beacon the player has LOS to
            CBaseEntity *pCPlayer = CBaseEntity::Instance(pEntity);
            TraceResult tr;
            Vector Target;
            int ClosestBeacon = -1;
            int ClosestRange = 8192; // So we don't have to keep calculating it
            int counter;
            char location[512];
            char buf[8192];
            static char *New_Args;
            UTIL_MakeVectors(pEntity->v.v_angle);
            UTIL_TraceLine((pEntity->v.origin + pEntity->v.view_ofs), (pEntity->v.origin + pEntity->v.view_ofs) + gpGlobals->v_forward * 8192, dont_ignore_monsters, pEntity, &tr);
            Target = tr.vecEndPos;
            for(counter = 0; counter<BeaconCount; counter++)
            {
            	// Perform range check first to cut down on the number of necessary tracelines
            	if((Target - Beacon[counter].origin).Length() < ClosestRange)
                {
            	UTIL_TraceLine(Beacon[counter].origin, Target, ignore_monsters, pCPlayer->edict(), &tr);
	                if((tr.vecEndPos - Target).Length() < 8)
	                {
                    	ClosestBeacon = counter;
                        ClosestRange = (Target - Beacon[counter].origin).Length();
	                }
                }
            }
            if(ClosestBeacon == -1)
            	sprintf(location, "unknown location");
            else
            	sprintf(location, "%s", Beacon[ClosestBeacon].name);
            New_Args = UTIL_StringSearchReplace("%p", location, Cmd_Args());

            CLIENT_COMMAND(pEntity, "%s %s;", Cmd_Argv(0), New_Args);
			/*
             ModCmd.Argc = 2;
             if(FStrEq(Cmd_Argv(0), "say"))
             	sprintf(ModCmd.Argv1, "say");
             if(FStrEq(Cmd_Argv(0), "say_team"))
             	sprintf(ModCmd.Argv1, "say_team");
             sprintf(ModCmd.Argv2, "%s", New_Args);
             sprintf(ModCmd.Args, "%s", New_Args);
             // ALERT(at_console, "Modifying command (%d): %s %s\n", ModCmd.Argc, ModCmd.Argv1, ModCmd.Args);
             ModCmd.Modified = 1;
        	*/

             // ClientCommand(pEntity);
             return 1; // return 1 forces TFC to ignore this CC
        }
        return 0;
    }

	if(FStrEq(Cmd_Argv(0), "beacon_add") && (Cmd_Argc() >= 2) && (Features & FEAT_DEVMODE))
    {
		FILE *fp;
	    char filename[256];
        char location[8192];
        char stemp[8192];
    #ifndef __linux__
        sprintf(filename, "tfc\\%s.nli", STRING(gpGlobals->mapname));
    #else
        sprintf(filename, "tfc/%s.nli", STRING(gpGlobals->mapname));
    #endif
        if(fp = fopen(filename, "at"))
        {
        	if(Cmd_Args()[0] == '\"')
            	sprintf(location, "%s", &Cmd_Args()[1]);
            else
            	sprintf(location, "%s", Cmd_Args());
            if(location[strlen(location)-1] == '\"')
            	location[strlen(location)-1] == '\0';
        	fprintf(fp, "[ %d %d %d %s ]\n", (int)pEntity->v.origin.x, (int)pEntity->v.origin.y, (int)pEntity->v.origin.z, location);
            fclose(fp);
            CBaseEntity *pCPlayer = CBaseEntity::Instance(pEntity);
            pCPlayer->PrintTalk("> Added a new location:\n");
            sprintf(stemp, "> %s\n", location);
            pCPlayer->PrintTalk(stemp);
            sprintf(Beacon[BeaconCount].name, "%s", location);
            Beacon[BeaconCount].origin.x = (int)pEntity->v.origin.x;
            Beacon[BeaconCount].origin.y = (int)pEntity->v.origin.y;
            Beacon[BeaconCount].origin.z = (int)pEntity->v.origin.z;
            BeaconCount++;
        }
        else
        {
	        ALERT(at_error, "{NeoTF} Couldn't open or create location file %s!\n", filename);
        }
        return 0;
    }

    if(FStrEq(Cmd_Argv(0), "beacon_show") && (Features & FEAT_DEVMODE))
    {
    	for(int counter = 0; counter < BeaconCount; counter++)
        {
        	Vector colour;
        	// Only show near beacons, or we'll reach the maximum beam limit and won't be able to draw them all
        	if((Beacon[counter].origin - pEntity->v.origin).Length() < 1024)
            {

            colour = Vector(255, 255, 255);
            if(strstr(Beacon[counter].name, "blue"))
            	colour = Vector(0, 0, 255);
            if(strstr(Beacon[counter].name, "red"))
            	colour = Vector(255, 0, 0);

        	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
            	WRITE_BYTE(TE_BEAMPOINTS);
                WRITE_COORD(Beacon[counter].origin.x);
                WRITE_COORD(Beacon[counter].origin.y);
                WRITE_COORD(Beacon[counter].origin.z-16);
                WRITE_COORD(Beacon[counter].origin.x);
                WRITE_COORD(Beacon[counter].origin.y);
                WRITE_COORD(Beacon[counter].origin.z+16);
                WRITE_SHORT(precached_models[0]);
                WRITE_BYTE(1);
                WRITE_BYTE(10);
                WRITE_BYTE(255);
                WRITE_BYTE(10);
                WRITE_BYTE(0);
                WRITE_BYTE(colour.x); WRITE_BYTE(colour.y); WRITE_BYTE(colour.z);
                WRITE_BYTE(255);
                WRITE_BYTE(1);
            MESSAGE_END();

        	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
            	WRITE_BYTE(TE_BEAMPOINTS);
                WRITE_COORD(Beacon[counter].origin.x);
                WRITE_COORD(Beacon[counter].origin.y-16);
                WRITE_COORD(Beacon[counter].origin.z);
                WRITE_COORD(Beacon[counter].origin.x);
                WRITE_COORD(Beacon[counter].origin.y+16);
                WRITE_COORD(Beacon[counter].origin.z);
                WRITE_SHORT(precached_models[0]);
                WRITE_BYTE(1);
                WRITE_BYTE(10);
                WRITE_BYTE(255);
                WRITE_BYTE(10);
                WRITE_BYTE(0);
                WRITE_BYTE(colour.x); WRITE_BYTE(colour.y); WRITE_BYTE(colour.z);
                WRITE_BYTE(255);
                WRITE_BYTE(1);
            MESSAGE_END();

        	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
            	WRITE_BYTE(TE_BEAMPOINTS);
                WRITE_COORD(Beacon[counter].origin.x-16);
                WRITE_COORD(Beacon[counter].origin.y);
                WRITE_COORD(Beacon[counter].origin.z);
                WRITE_COORD(Beacon[counter].origin.x+16);
                WRITE_COORD(Beacon[counter].origin.y);
                WRITE_COORD(Beacon[counter].origin.z);
                WRITE_SHORT(precached_models[0]);
                WRITE_BYTE(1);
                WRITE_BYTE(10);
                WRITE_BYTE(255);
                WRITE_BYTE(10);
                WRITE_BYTE(0);
                WRITE_BYTE(colour.x); WRITE_BYTE(colour.y); WRITE_BYTE(colour.z);
                WRITE_BYTE(255);
                WRITE_BYTE(1);
            MESSAGE_END();
            }
        }
        return 0;
    }

    if(FStrEq(Cmd_Argv(0), "beacon_list") && (Features & FEAT_DEVMODE))
    {
    	// Overflow ahoy!
    	CBaseEntity *pCPlayer = CBaseEntity::Instance(pEntity);
        char buf[8192];
    	for(int counter = 0; counter < BeaconCount; counter++)
        {
        	sprintf(buf, "> [ %d %d %d %s ]\n", (int)Beacon[counter].origin.x, (int)Beacon[counter].origin.y, (int)Beacon[counter].origin.z, Beacon[counter].name);
            pCPlayer->PrintTalk(buf);
        }
    }

    if(FStrEq(Cmd_Argv(0), "beacon_rotate_blue_to_red") && (Features & FEAT_DEVMODE))
    {
    	// Only really useful on maps that have odd (rotational) symmetry -- a version that works on maps like flagrun would be more difficult
        // because an axis of rotation would have to be specified
    	int newx;
        int newy;
        int newz;
        int i;
        bool FoundDuplicate;
        int NewBeaconCount = BeaconCount;
        FILE *fp;
        char filename[256];
        char *NewName;

    #ifndef __linux__
		sprintf(filename, "tfc\\%s.nli", STRING(gpGlobals->mapname));
    #else
		sprintf(filename, "tfc/%s.nli", STRING(gpGlobals->mapname));
    #endif
        if(fp = fopen(filename, "at"))
        {
	    	// Rotate all beacons 180 degrees around [0, 0, 0] and replace BLUE with RED in their names (ie. reverse signs of x and y coordinates)
	    	for(int counter = 0; counter < BeaconCount; counter++)
	        {
	        	newx = -Beacon[counter].origin.x;
	        	newy = -Beacon[counter].origin.y;
	        	newz = Beacon[counter].origin.z; // Don't mirror z coordinate
	        	// First, search through existing beacons and check that there isn't already one at this beacon's rotated position
	            FoundDuplicate = 0;
	            for(int i = 0; i < BeaconCount; i++)
	            	if((Beacon[i].origin.x == newx) && (Beacon[i].origin.y == newy) && (Beacon[i].origin.z = newz) && (i!=counter)) FoundDuplicate = 1;
	            if(!FoundDuplicate)
	            {
	            	NewBeaconCount++;
                    NewName = UTIL_StringSearchReplace("blue", "red", Beacon[counter].name);
	                sprintf(Beacon[NewBeaconCount].name, "%s", NewName);
	                Beacon[NewBeaconCount].origin = Vector(newx, newy, newz);
					fprintf(fp, "[ %d %d %d %s ]\n", (int)Beacon[NewBeaconCount].origin.x, (int)Beacon[NewBeaconCount].origin.y, (int)Beacon[NewBeaconCount].origin.z, Beacon[NewBeaconCount].name);
	            }
	        }
        }
        else
        {
        	ALERT(at_error, "{NeoTF} Couldn't open or create location file %s!\n", filename);
        }
        BeaconCount = NewBeaconCount;
        fclose(fp);
    }

    if(FStrEq(Cmd_Argv(0), "beacon_rotate_red_to_blue") && (Features & FEAT_DEVMODE))
    {
    	int newx;
        int newy;
        int newz;
        int i;
        bool FoundDuplicate;
        int NewBeaconCount = BeaconCount;
        FILE *fp;
        char filename[256];
        char *NewName;
    #ifndef __linux__
		sprintf(filename, "tfc\\%s.nli", STRING(gpGlobals->mapname));
    #else
		sprintf(filename, "tfc/%s.nli", STRING(gpGlobals->mapname));
    #endif
        if(fp = fopen(filename, "at"))
        {
	    	// Rotate all beacons 180 degrees around [0, 0, 0] and replace RED with BLUE in their names (ie. reverse signs of x and y coordinates)
	    	for(int counter = 0; counter < BeaconCount; counter++)
	        {
	        	newx = -Beacon[counter].origin.x;
	        	newy = -Beacon[counter].origin.y;
	        	newz = Beacon[counter].origin.z;
	        	// First, search through existing beacons and check that there isn't already one at this beacon's rotated position
	            FoundDuplicate = 0;
	            for(int i = 0; i < BeaconCount; i++)
	            	if((Beacon[i].origin.x == newx) && (Beacon[i].origin.y == newy) && (Beacon[i].origin.z = newz) && (i!=counter)) FoundDuplicate = 1;
	            if(!FoundDuplicate)
	            {
	            	NewBeaconCount++;
                    NewName = UTIL_StringSearchReplace("red", "blue", Beacon[counter].name);
	                sprintf(Beacon[NewBeaconCount].name, "%s", NewName);
	                Beacon[NewBeaconCount].origin = Vector(newx, newy, newz);
					fprintf(fp, "[ %d %d %d %s ]\n", (int)Beacon[NewBeaconCount].origin.x, (int)Beacon[NewBeaconCount].origin.y, (int)Beacon[NewBeaconCount].origin.z, Beacon[NewBeaconCount].name);
	            }
	        }
        }
        else
        {
        	ALERT(at_error, "{NeoTF} Couldn't open or create location file %s!\n", filename);
        }
        BeaconCount = NewBeaconCount;
        fclose(fp);
    }
    return 0;
}

void NeoTFLoadBeacons(void)
{
	FILE *fp;
    char filename[256];
    char location[512];
    char word[256];
    int CurrentBeacon = 0;
    int tx, ty, tz;

    BeaconCount = 0;
    #ifndef __linux__
		sprintf(filename, "tfc\\%s.nli", STRING(gpGlobals->mapname));
    #else
		sprintf(filename, "tfc/%s.nli", STRING(gpGlobals->mapname));
    #endif
    if(fp = fopen(filename, "rt"))
    {
    	while(fscanf(fp, "%s", word) != EOF)
        {
        	if(FStrEq(word, "["))
            {
            	sprintf(Beacon[CurrentBeacon].name, "\0");
            	fscanf(fp, "%d %d %d", &tx, &ty, &tz);
                Beacon[CurrentBeacon].origin.x = tx;
                Beacon[CurrentBeacon].origin.y = ty;
                Beacon[CurrentBeacon].origin.z = tz;
                do
                {
                	fscanf(fp, "%s", word);
                    if(!FStrEq(word, "]"))
                    {
                    	// /me doesn't trust strcat
                    	sprintf(location, "%s", Beacon[CurrentBeacon].name);
                        // Choose whether to start or append to the string
                        if(Beacon[CurrentBeacon].name[0]!='\0')
	                        sprintf(Beacon[CurrentBeacon].name, "%s %s", location, word);
                        else
	                        sprintf(Beacon[CurrentBeacon].name, "%s", word);

                        // ALERT(at_console, "%s\n", Beacon[CurrentBeacon].name);
                    }

                } while(!FStrEq(word, "]"));
                CurrentBeacon++;
                BeaconCount++;
            }
        }
    }
    else
    {
    	ALERT(at_console, "{NeoTF} No location information available on this map. See help to learn how to add locations.\n");
    }
    fclose(fp);
    ALERT(at_console, "{NeoTF} Loaded %d beacons.\n", BeaconCount);
}

void NeoTFMedDispBuild(edict_t *pPlayer, edict_t *pDispenser)
{
	// ALERT(at_console, "> Player %s used dispenser of index %d.\n", STRING(pPlayer->v.netname), ENTINDEX(pDispenser));
	if(pDispenser->v.euser1 != NULL) return;
    EMIT_SOUND(pDispenser, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
	edict_t *pAddon;
    pAddon = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
    DispatchSpawn(pAddon);
    pAddon->v.origin = pDispenser->v.origin + Vector(0, 0, 16);
    pAddon->v.owner = pPlayer;
    pAddon->v.solid = SOLID_NOT;
    pAddon->v.angles = Vector(0, 0, 0);
    pAddon->v.velocity = Vector(0, 0, 0);
    pAddon->v.movetype = MOVETYPE_NOCLIP;
    pAddon->v.euser1 = pDispenser; // Associated disp
    pAddon->v.fuser1 = gpGlobals->time; // Next recharge ping
    pDispenser->v.euser1 = pAddon; // Disp's associated meddisp
    SET_MODEL(pAddon, "models/p_medkit.mdl");
    pAddon->v.takedamage = DAMAGE_NO;
    pAddon->v.team = pPlayer->v.team;
    pAddon->v.classname = MAKE_STRING("ntf_meddisp");
    pAddon->v.nextthink = gpGlobals->time;
}

bool NeoTFMedDispThink(edict_t *pEntity)
{
	// Check disp is still around
    if(FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
    	pEntity->v.flags |= FL_KILLME;
        
	// Find any players in range
    CBaseEntity *pCPlayer = NULL;
    bool HealedOne = 0;

    if(gpGlobals->time > pEntity->v.fuser1)
    {
	    while(pCPlayer = UTIL_FindEntityInSphere(pCPlayer, pEntity->v.origin, MEDDISP_RANGE))
	    {
	    	if(FStrEq(STRING(pCPlayer->pev->classname), "player") && (pCPlayer->pev->team == pEntity->v.team) && (!pCPlayer->pev->deadflag))
	        {
	        	if(pCPlayer->pev->health < pCPlayer->pev->max_health)
	            {
                	HealedOne = 1;
	            	pCPlayer->pev->health+=(pCPlayer->pev->max_health < pCPlayer->pev->health + MEDDISP_HEAL) ? (pCPlayer->pev->max_health - pCPlayer->pev->health) : MEDDISP_HEAL;
	            }
	        }
	    }
        // If we healed at least one player
        if(HealedOne)
        {
        	// Sound
			EMIT_SOUND(pEntity, CHAN_ITEM, "items/medshot4.wav", 1, ATTN_NORM);

			MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
				WRITE_BYTE( TE_BEAMTORUS );
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + MEDDISP_RANGE);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE( 0 ); // startframe
				WRITE_BYTE( 0 ); // framerate
				WRITE_BYTE( MEDDISP_INTERVAL * 5 ); // life
				WRITE_BYTE( 4 );  // width
				WRITE_BYTE( 0 );   // noise
				WRITE_BYTE( 255 );   // r, g, b
				WRITE_BYTE( 0 );   // r, g, b
				WRITE_BYTE( 0 );   // r, g, b
				WRITE_BYTE( 255 );	// brightness
				WRITE_BYTE( 0 );		// speed
			MESSAGE_END();
        }

        pEntity->v.fuser1 = gpGlobals->time + MEDDISP_INTERVAL;
    }

    pEntity->v.avelocity = Vector (0, 180/MEDDISP_INTERVAL, 0);

    pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// NOTE: Flamethrower wasn't working, so it's disabled (can't upgrade multigun ot it)

void NeoTFFlamegunBuild(edict_t *pPlayer, edict_t *pMultigun)
{
	pMultigun->v.classname = MAKE_STRING("ntf_flamegun");
    pMultigun->v.fuser1 = gpGlobals->time; // Next time to fire
	EMIT_SOUND(pMultigun, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
    pMultigun->v.nextthink = gpGlobals->time;
    CBaseEntity *pCTemp;
    pCTemp = CBaseEntity::Instance(pPlayer);
    pCTemp->PrintTalk("> You upgraded the multigun to a flamegun.\n");
    pCTemp = CBaseEntity::Instance(pMultigun->v.euser1);
    pCTemp->PrintTalk("> Your multigun was upgraded to a flamegun.\n");
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.renderamt = 255;
}

void NeoTFTeslaCoilBuild(edict_t *pPlayer, edict_t *pMultigun)
{
	pMultigun->v.classname = MAKE_STRING("ntf_teslacoil");
    pMultigun->v.fuser1 = gpGlobals->time; // Next time to fire
    pMultigun->v.fuser2 = 0; // Time spent charging
	EMIT_SOUND(pMultigun, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
    pMultigun->v.nextthink = gpGlobals->time;
    CBaseEntity *pCTemp;
    pCTemp = CBaseEntity::Instance(pPlayer);
    pCTemp->PrintTalk("> You upgraded the multigun to a tesla coil.\n");
    pCTemp = CBaseEntity::Instance(pMultigun->v.euser1);
    pCTemp->PrintTalk("> Your multigun was upgraded to a tesla coil.\n");
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.renderamt = 255;
    if(Features & FEAT_CUSTOMMODELS)
    {
    	SET_MODEL(pMultigun, "avatar-x/avadd44.avfil");
		UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 64));
    }
}

// Updated to 1.9 from NeoTFCallAirStrike @ 001085b4 (raw disassembly).
// Deltas from the 1.1 body: the "buildspecial" alias, the interval moving to a
// clamped cvar, all three player messages going through NeoTFNoSpamTalkEntity
// instead of PrintTalk, two of them being reworded, the NeoTFLogCommand call,
// and m_DispatchSpawn replacing DispatchSpawn.
void NeoTFCallAirStrike(edict_t *pPlayer)
{
	// Declared at block scope: neotf.h does not carry these yet. Move them to a
	// header once the owning subsystems land.
	extern void  NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszText);
	extern void  NeoTFLogCommand(edict_t *pEntity, char *pszCmd);
	extern void  m_DispatchSpawn(edict_t *pEntity);
	extern float NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax);

	if((FStrEq(Cmd_Argv(0), "airstrike") || FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "_special2")) && !pPlayer->v.deadflag)
    {
	    TraceResult tr;
	    // 1.9 replaces the AIRSTRIKE_INTERVAL constant with a clamped cvar.
	    float flInterval = NTF_SetCvarLimits("ntf_airstrike_interval", 1, 3600);
	    if(AirStrike[pPlayer->v.team-1].NextCallTime > gpGlobals->time)
	    	{
	        	char buf[1024];
	            sprintf(buf, "> You must wait %d seconds.\n", (int)(AirStrike[pPlayer->v.team-1].NextCallTime - gpGlobals->time));
	        	NeoTFNoSpamTalkEntity(pPlayer, buf);
	        	return;
	        }
	    UTIL_MakeVectors(pPlayer->v.v_angle);
	    UTIL_TraceLine(pPlayer->v.origin + pPlayer->v.view_ofs, pPlayer->v.origin + pPlayer->v.view_ofs + gpGlobals->v_forward * 8192, ignore_monsters, pPlayer, &tr);
	    if(UTIL_PointContents(tr.vecEndPos) == CONTENTS_SKY)
    	{
	    	NeoTFLogCommand(pPlayer, "ntf_airstrike");
	    	NeoTFNoSpamTalkEntity(pPlayer, "> Airstrike called.\n");
	    	edict_t *pStrike;
	    	AirStrike[pPlayer->v.team-1].NextCallTime = gpGlobals->time + flInterval;
	        pStrike = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	        m_DispatchSpawn(pStrike);
	        pStrike->v.origin = pPlayer->v.origin + Vector(0, 0, -32);
	        pStrike->v.effects |= EF_NODRAW;
	        pStrike->v.solid = SOLID_NOT;
	        pStrike->v.velocity = Vector(0, 0, 0);
	        pStrike->v.vuser1 = tr.vecEndPos;
	        pStrike->v.owner = pPlayer;
	        pStrike->v.iuser1 = 0;
	        pStrike->v.classname = MAKE_STRING("ntf_airstrike");
	        pStrike->v.nextthink = gpGlobals->time + AIRSTRIKE_CALLDELAY;
            EMIT_SOUND(pPlayer, CHAN_VOICE, "buttons/bell1.wav", 1, ATTN_NORM);

 			MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
				WRITE_BYTE( TE_BEAMTORUS );
				WRITE_COORD(pPlayer->v.origin.x);
				WRITE_COORD(pPlayer->v.origin.y);
				WRITE_COORD(pPlayer->v.origin.z - 32);
				WRITE_COORD(pPlayer->v.origin.x);
				WRITE_COORD(pPlayer->v.origin.y);
				WRITE_COORD(pPlayer->v.origin.z + 128);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE( 0 ); // startframe
				WRITE_BYTE( 0 ); // framerate
				WRITE_BYTE( 10 ); // life
				WRITE_BYTE( 2 );  // width
				WRITE_BYTE( 0 );   // noise
				WRITE_BYTE( 64 );   // r, g, b
				WRITE_BYTE( 255 );   // r, g, b
				WRITE_BYTE( 64 );   // r, g, b
				WRITE_BYTE( 128 );	// brightness
				WRITE_BYTE( 0 );		// speed
			MESSAGE_END();

         	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
            	WRITE_BYTE(TE_BEAMPOINTS);
                WRITE_COORD(pPlayer->v.origin.x);
                WRITE_COORD(pPlayer->v.origin.y);
                WRITE_COORD(pPlayer->v.origin.z-32);
                WRITE_COORD(pStrike->v.vuser1.x);
                WRITE_COORD(pStrike->v.vuser1.y);
                WRITE_COORD(pStrike->v.vuser1.z);
                WRITE_SHORT(precached_models[0]);
                WRITE_BYTE(1);
                WRITE_BYTE(0);
                WRITE_BYTE(10);
                WRITE_BYTE(20);
                WRITE_BYTE(0);
                WRITE_BYTE(64); WRITE_BYTE(255); WRITE_BYTE(64);
                WRITE_BYTE(255);
                WRITE_BYTE(0);
            MESSAGE_END();
	    }
	    else
	    {
	    	NeoTFNoSpamTalkEntity(pPlayer, "> You must be aiming at the sky.\n");
	    }
    }
}

// Updated to 1.9 from NeoTFAirStrikeThink @ 00108bdc (raw disassembly).
// Deltas from the 1.1 body: m_DispatchSpawn replaces DispatchSpawn, the strike
// count drops from 20 to 10, and calling a strike now blows a spy's disguise.
// Everything else -- mortar.wav, both 128 spreads, velocity 1024, damage 200,
// MOVETYPE_NOCLIP, fuser1 +10, TE_KILLBEAM, sgun1.wav, the 0.3 s cadence --
// is byte-for-byte what 1.1 already had.
bool NeoTFAirStrikeThink(edict_t *pEntity)
{
	// Declared at block scope: neotf.h does not carry these yet.
	extern void m_DispatchSpawn(edict_t *pEntity);
	extern bool UTIL_IsDisguisedSpy(edict_t *pEntity, int iTeam);
	extern void NeoTFUndisguiseSpy(edict_t *pEntity);

	// If this is the first missile, play the incoming mortar sound
    if(pEntity->v.iuser1 == 0)
		EMIT_SOUND(pEntity, CHAN_ITEM, "weapons/mortar.wav", 1, ATTN_NORM);
	// Find a random location near the airstrike origin -- assumes skybox is flat
    pEntity->v.vuser2 = pEntity->v.vuser1 + Vector(RANDOM_LONG(-AIRSTRIKE_ORIGIN_SPREAD, AIRSTRIKE_ORIGIN_SPREAD), RANDOM_LONG(-AIRSTRIKE_ORIGIN_SPREAD, AIRSTRIKE_ORIGIN_SPREAD), 0);
    // Only launch this missile if it's spawning in the sky
    if(UTIL_PointContents(pEntity->v.vuser2) == CONTENTS_SKY)
    {
    	edict_t *pMissile;
        pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
        m_DispatchSpawn(pMissile);
        pMissile->v.origin = pEntity->v.vuser2;
        pMissile->v.vuser1 = pEntity->v.origin - Vector(RANDOM_LONG(-AIRSTRIKE_TARGET_SPREAD, AIRSTRIKE_TARGET_SPREAD), RANDOM_LONG(-AIRSTRIKE_TARGET_SPREAD, AIRSTRIKE_TARGET_SPREAD), 0);
        pMissile->v.velocity = (pMissile->v.vuser1 - pMissile->v.origin).Normalize() * AIRSTRIKE_MISSILE_VELOCITY;
        pMissile->v.effects |= EF_LIGHT;
        pMissile->v.dmg = AIRSTRIKE_DAMAGE;
        pMissile->v.classname = MAKE_STRING("ntf_airstrike_missile");
        pMissile->v.movetype = MOVETYPE_NOCLIP;
        pMissile->v.owner = pEntity->v.owner;
        pMissile->v.nextthink = gpGlobals->time;
        // Safety check to remove missile if it's still around at this time
        pMissile->v.fuser1 = gpGlobals->time + 10;
        // Missile left the sky yet?
        pMissile->v.iuser1 = 0;

   		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
			WRITE_BYTE( TE_KILLBEAM );
            WRITE_SHORT( ENTINDEX(pMissile) );
        MESSAGE_END();

		EMIT_SOUND(pMissile, CHAN_WEAPON, "weapons/sgun1.wav", 1, ATTN_NORM);
    }
    int iPrev = pEntity->v.iuser1;
    pEntity->v.iuser1++;
    // NEW in 1.9: the second missile blows the caller's disguise.
    if((Features & FEAT_UNDISGUISE) && iPrev == 1 && UTIL_IsDisguisedSpy(pEntity->v.owner, -1))
    	NeoTFUndisguiseSpy(pEntity->v.owner);
    if(pEntity->v.iuser1 == AIRSTRIKE_STRIKES)		// 10 in 1.9, was 20 in 1.1
    {
    	pEntity->v.flags |= FL_KILLME;
    }
    pEntity->v.nextthink = gpGlobals->time + AIRSTRIKE_STRIKEDELAY;
	return 1;
}

// Verified against NeoTFAirStrikeMissileThink @ 00108f5c (raw disassembly):
// UNCHANGED between 1.1 and 1.9. Both condition-code tests decode to the same
// polarity the 1.1 source already has, the 921.6 threshold is 1024*0.9, the
// beam is life 10 / width 5 / 255,255,255 / 128, and the cadence is 0.1 s.
// Left alone deliberately.
bool NeoTFAirStrikeMissileThink(edict_t *pEntity)
{
	if(gpGlobals->time > pEntity->v.fuser1)
    	return 0;
	//if(((pEntity->v.origin - pEntity->v.vuser1).Length() < (AIRSTRIKE_MISSILE_VELOCITY*0.05)) || (pEntity->v.velocity.Length() < (AIRSTRIKE_MISSILE_VELOCITY*0.9)))
    //	return 0;
	if(pEntity->v.velocity.Length() < (AIRSTRIKE_MISSILE_VELOCITY*0.9))
    	return 0;
   	if(pEntity->v.iuser1 == 0)
	{
	    if(UTIL_PointContents(pEntity->v.origin) != CONTENTS_SKY)
	    {
		    	pEntity->v.movetype = MOVETYPE_FLY;
	      		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
					WRITE_BYTE( TE_BEAMFOLLOW );
					WRITE_SHORT( ENTINDEX(pEntity) );
					WRITE_SHORT( precached_models[0] );
					WRITE_BYTE( 10 ); // life
					WRITE_BYTE( 5 ); // width
					WRITE_BYTE( 255 ); // r
					WRITE_BYTE( 255 ); // g
					WRITE_BYTE( 255 ); // b
					WRITE_BYTE( 128 ); // brightness
				MESSAGE_END();
	            pEntity->v.iuser1 = 1;
        }
    }
	pEntity->v.nextthink = gpGlobals->time + 0.1;
    return 1;
}

void NeoTFGrenLaunchBuild(edict_t *pPlayer, edict_t *pMultigun)
{
	pMultigun->v.classname = MAKE_STRING("ntf_grenlauncher");
    pMultigun->v.fuser1 = gpGlobals->time; // Next time to fire
	EMIT_SOUND(pMultigun, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
    pMultigun->v.nextthink = gpGlobals->time;
    CBaseEntity *pCTemp;
    pCTemp = CBaseEntity::Instance(pPlayer);
    pCTemp->PrintTalk("> You upgraded the multigun to a grenade launcher.\n");
    pCTemp = CBaseEntity::Instance(pMultigun->v.euser1);
    pCTemp->PrintTalk("> Your multigun was upgraded to a grenade launcher.\n");
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.renderamt = 255;
}

void NeoTFRockLaunchBuild(edict_t *pPlayer, edict_t *pMultigun)
{
	pMultigun->v.classname = MAKE_STRING("ntf_rocklauncher");
    pMultigun->v.fuser1 = gpGlobals->time; // Next time to fire
    pMultigun->v.iuser1 = 0; // Rockets in salvo used
	EMIT_SOUND(pMultigun, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
    pMultigun->v.nextthink = gpGlobals->time;
    CBaseEntity *pCTemp;
    pCTemp = CBaseEntity::Instance(pPlayer);
    pCTemp->PrintTalk("> You upgraded the multigun to a rocket launcher.\n");
    pCTemp = CBaseEntity::Instance(pMultigun->v.euser1);
    pCTemp->PrintTalk("> Your multigun was upgraded to a rocket launcher.\n");
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.renderamt = 255;
    if(Features & FEAT_CUSTOMMODELS)
    {
    	SET_MODEL(pMultigun, "avatar-x/avadd45.avfil");
		UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 32));
    }
}


// NeoTFStartFrame @ 00102f18 -- the per-frame heart of the mod. Four
// independent time gates: a 10 s cvar/feature refresh, a 0.1 s entity sweep,
// a 300 s stored-message check, and the hud-help rotation.
int NeoTFStartFrame(void)
{
	// ---- 10 s: feature masks, version cvars, user messages -----------------
	if(NextCvarCheck < gpGlobals->time)
	{
		// A map with trigger_gravity breaks the beam ladder, so disable it.
		if((Features2 & FEAT2_BEAMLADDER) && CVAR_GET_FLOAT("ntf_beamladder_autodisable") > 0.0)
		{
			if(g_flNextGravityCheck < gpGlobals->time)
			{
				if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
					UTIL_LogPrintf("[NEOTF] Checking for trigger_gravity...\n");
				if(UTIL_FindEntityByClassname((CBaseEntity *)NULL, "trigger_gravity"))
				{
					UTIL_LogPrintf("[NEOTF] trigger_gravity entity found...disabling beamladder!\n");
					CVAR_SET_FLOAT("ntf_feature_beamladder", 0);
				}
				g_flNextGravityCheck = gpGlobals->time + 600.0;
			}
		}

		int iOldFeatures  = Features;
		int iOldFeatures2 = Features2;
		NeoTFSetFeatures();
		NeoTFSetFeaturesAtMapChange(iOldFeatures, iOldFeatures2);

		if(strcmp(CVAR_GET_STRING("ntf_version"), "1.9.0"))
			CVAR_SET_STRING("ntf_version", "1.9.0");
		if(strcmp(CVAR_GET_STRING("neotf"), "1"))
			CVAR_SET_STRING("neotf", "1");

		NeoTFRegisterUserMessages();
		g_iMaxMultiguns = (int)NTF_SetCvarLimits("ntf_max_multiguns", 0.0, 10.0);
		NextCvarCheck = gpGlobals->time + 10.0;
	}

	// ---- 0.1 s: entity sweep ----------------------------------------------
	if(NextEntityCheck < gpGlobals->time)
	{
		if(Features & FEAT_FUNKYTRAILS)
		{
			// Blue helix on every rocket that has no trail yet.
			CBaseEntity *pRocket = NULL;
			while((pRocket = UTIL_FindEntityByClassname(pRocket, "tf_rpg_rocket")) != NULL)
			{
				edict_t *pRocketEdict = pRocket->pev->pContainingEntity;
				bool bHasTrail = false;
				CBaseEntity *pTrail = NULL;
				while((pTrail = UTIL_FindEntityByClassname(pTrail, "ntf_trail")) != NULL)
				{
					if(pTrail->pev->euser2 == pRocketEdict)
						bHasTrail = true;
				}
				if(!bHasTrail)
					NeoTFAddDHelixTrailToEntity(pRocketEdict, Vector(64, 64, 255),
					                            Vector(127, 127, 255), Vector(64, 64, 255),
					                            8, false, 2.0);
			}
			// Green helix on engineer (class 9) nails.
			CBaseEntity *pNail = NULL;
			while((pNail = UTIL_FindEntityByClassname(pNail, "tf_nailgun_nail")) != NULL)
			{
				edict_t *pOwner = pNail->pev->owner;
				if(!pOwner || pOwner->v.playerclass != 9)
					continue;
				edict_t *pNailEdict = pNail->pev->pContainingEntity;
				bool bHasTrail = false;
				CBaseEntity *pTrail = NULL;
				while((pTrail = UTIL_FindEntityByClassname(pTrail, "ntf_trail")) != NULL)
				{
					if(pTrail->pev->euser2 == pNailEdict)
						bHasTrail = true;
				}
				if(!bHasTrail)
					NeoTFAddDHelixTrailToEntity(pNailEdict, Vector(0, 72, 0),
					                            Vector(0, 72, 0), Vector(0, 72, 0),
					                            8, false, 2.0);
			}
		}

		// Soldier nailgrenade exploit: a primed nailgren that is not resting on
		// the world gets its think forced so it cannot be carried.
		if((int)CVAR_GET_FLOAT("ntf_nailgren_fix"))
		{
			CBaseEntity *pGren = NULL;
			while((pGren = UTIL_FindEntityByClassname(pGren, "tf_weapon_nailgrenade")) != NULL)
			{
				edict_t *pOwner = pGren->pev->owner;
				if(!pOwner || !OFFSET(pOwner))
					continue;
				edict_t *pGrenEdict = pGren->pev->pContainingEntity;
				if(!pGrenEdict || pGrenEdict->free)
					continue;

				bool bExploit = false;
				if(pGren->pev->movetype == MOVETYPE_BOUNCE && !pGren->pev->solid)
				{
					UTIL_MakeVectors(pGren->pev->angles);
					Vector vecOrigin = pGren->pev->origin;
					Vector vecEnd    = vecOrigin + gpGlobals->v_forward * 8.0;
					Vector vecStart  = vecOrigin - gpGlobals->v_forward * 8.0;
					TraceResult tr;
					UTIL_TraceLine(vecEnd, vecStart, dont_ignore_monsters, pGrenEdict, &tr);
					if(tr.fAllSolid || tr.fStartSolid || tr.flFraction < 1.0)
						bExploit = true;
				}
				if(bExploit && pGren->pev->movetype != MOVETYPE_TOSS)
				{
					UTIL_LogPrintf("[NEOTF] NeoTFStartFrame: Detected Soldier nailgren exploit.\n");
					NeoTFLogTriggerCommand(pOwner, "ntf_nailgren_exploit_punishment", pOwner);
					pGren->pev->enemy    = pOwner;
					pGren->pev->movetype = MOVETYPE_TOSS;
				}
			}
		}

		// TODO(1.9 port): the ntf_apachenuke detonation + radiation sweep from
		// this same gate (guarded by FEAT_ADMIN|FEAT_EXCLUSIVE) is NOT ported --
		// see 00102f18. It needs ntf_apachenuke / ntf_apachenuke_radiation
		// handling and the nuke explosion sprite index.

		NextEntityCheck = gpGlobals->time + 0.1;
	}

	// ---- speedball team colour ---------------------------------------------
	if(Features2 & FEAT2_MAPPOWERUP)
	{
		if(g_flNextSpeedballCheck < gpGlobals->time)
		{
			CBaseEntity *pBall = NULL;
			while((pBall = UTIL_FindEntityByString(pBall, "netname", "ntf_speedball")) != NULL)
			{
				int iTeam;
				edict_t *pOwner = pBall->pev->owner;
				if(pOwner)
					iTeam = pOwner->v.team;
				else if(pBall->pev->colormap)
					iTeam = pBall->pev->team;
				else
					continue;
				int iColormap = NTF_GetTeamColormap(iTeam);
				if(pBall->pev->colormap != iColormap)
					pBall->pev->colormap = iColormap;
			}
			g_flNextSpeedballCheck = gpGlobals->time + RANDOM_FLOAT(1.0, 1.5);
		}
	}

	// ---- 300 s: stored messages -------------------------------------------
	if(NextMsgCheck < gpGlobals->time)
	{
		NeoTFCheckForMsg(NULL);
		NextMsgCheck = gpGlobals->time + 300.0;
	}

	// ---- per-map ncf config exec -------------------------------------------
	if((int)CVAR_GET_FLOAT("ntf_feature_loadconfig"))
	{
		if(g_flConfigReloadTime > 0.0 && g_flConfigReloadTime < gpGlobals->time)
		{
			NTF_SVExecConfigFile();
			g_flConfigReloadTime = 0;
		}
	}

	// ---- bodyque discovery --------------------------------------------------
	if(g_flBodyQueueDetectTime > 0.0 && g_flBodyQueueDetectTime < gpGlobals->time)
	{
		g_pBodyQueueHead = NTF_GetBodyQueueHead();
		if((int)CVAR_GET_FLOAT("ntf_feature_devmode"))
		{
			if(g_pBodyQueueHead)
				UTIL_LogPrintf("[NEOTF] NeoTFStartFrame: Detected bodyque entity.\n");
			else
				UTIL_LogPrintf("[NEOTF] NeoTFStartFrame: ERROR detecting bodyque entity.\n");
		}
		g_flBodyQueueDetectTime = 0;
	}

	// ---- bodyque flag repair (only matters with mp_flashlight on) ----------
	if((int)CVAR_GET_FLOAT("mp_flashlight"))
	{
		if(g_flNextBodyQueueFix > 0.0 && g_flNextBodyQueueFix < gpGlobals->time)
		{
			int iFixed = NTF_BodyQueueFix();
			if(iFixed)
			{
				char s[128];
				sprintf(s, "[NEOTF] Fixed %d Bodyque entities.\n", iFixed);
				UTIL_LogPrintf(s);
			}
			g_flNextBodyQueueFix = gpGlobals->time + 60.0;
		}
	}

	// ---- rotating hud help --------------------------------------------------
	if(CVAR_GET_FLOAT("ntf_hudhelp_interval") > 0.0)
	{
		float flInterval = NTF_SetCvarLimits("ntf_hudhelp_interval", 30.0, 120.0);
		if(g_flNextHudHelp < gpGlobals->time)
		{
			char s[128];
			s[0] = 0;
			switch(g_iHudHelpIndex)
			{
			case 1:
				strncpy(s, "To open your console:\n press the ~ KEY above TAB key\n", 0x4F);
				break;
			case 2:
				strncpy(s, "For NeoTF Build MENU:\nbind a key to togglemenu in console\n", 0x4F);
				break;
			case 3:
				strncpy(s, "Some Neo commands:\n_special2 buildspecial buildspecial2\ndetspecial detspecial2\n", 0x4F);
				break;
			case 4:
				strncpy(s, "Example key binding, type in console:\nbind F12 togglemenu\n", 0x4F);
				break;
			default:
				strncpy(s, "For NeoTF help list:\nType ntf_help in console\n", 0x4F);
				break;
			}
			NTF_HudHelpMsgAll(s, 1);
			if(g_iHudHelpIndex++ == 4)
				g_iHudHelpIndex = 0;
			g_flNextHudHelp = flInterval + gpGlobals->time;
		}
	}

	return 0;
}

bool NeoTFLRLaunchBuild(edict_t *pPlayer, edict_t *pMultigun)
{
	pMultigun->v.classname = MAKE_STRING("ntf_lrlauncher");
    pMultigun->v.fuser1 = gpGlobals->time; // Next time to fire
	EMIT_SOUND(pMultigun, CHAN_ITEM, "weapons/building.wav", 1, ATTN_NORM);
    pMultigun->v.nextthink = gpGlobals->time;
    CBaseEntity *pCTemp;
    pCTemp = CBaseEntity::Instance(pPlayer);
    pCTemp->PrintTalk("> You upgraded the multigun to a laser-guided rocket launcher.\n");
    pCTemp = CBaseEntity::Instance(pMultigun->v.euser1);
    pCTemp->PrintTalk("> Your multigun was upgraded to a laser-guided rocket launcher.\n");
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.renderamt = 255;

    // TODO(1.9 port): 1.9 has no NeoTFLRLaunchBuild symbol at all -- the MG
    // build functions were restructured. Kept compiling until that port lands.
    return true;
}

// ---------------------------------------------------------------------------
// Per-entity predicate / flag helpers, reversed from NeoTF_i486.so 1.9.
// All entvars offsets checked against progdefs.h (edict->v is at edict+128).
// ---------------------------------------------------------------------------

// NEOFLAG @ 001139b8 -- OR a flag bit into Anim[i].NeoFlags for a live edict.
void NEOFLAG(edict_t *pEntity, int iFlag)
{
	bool bInvalid = false;
	if(!pEntity || !OFFSET(pEntity))
		bInvalid = true;
	if(!bInvalid && !pEntity->free)
		Anim[ENTINDEX(pEntity)].NeoFlags |= iFlag;
}

// FNeoFlagged @ 00113a0c
bool FNeoFlagged(edict_t *pEntity, int iFlag)
{
	return (iFlag & Anim[ENTINDEX(pEntity)].NeoFlags) != 0;
}

// IsAlive @ 00129f18 -- deadflag clear, health > 0, and not noclipping.
bool IsAlive(edict_t *pEntity)
{
	if(pEntity->v.deadflag == DEAD_NO && pEntity->v.health > 0)
		return pEntity->v.movetype != MOVETYPE_NOCLIP;
	return false;
}

// NeoTFIsPlayer @ 00111cb0
bool NeoTFIsPlayer(edict_t *pEntity)
{
	return FStrEq(STRING(pEntity->v.classname), "player");
}

// NeoTFIsPlayerBot @ 00111890 -- FL_FAKECLIENT.
bool NeoTFIsPlayerBot(edict_t *pEntity)
{
	return (pEntity->v.flags & FL_FAKECLIENT) != 0;
}

// NeoTFIsInvulnerable @ 0011093c -- an ntf_invulnerable ent guards this player (euser2).
bool NeoTFIsInvulnerable(edict_t *pEntity)
{
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "ntf_invulnerable")) != NULL)
	{
		if(pFind->pev->euser2 == pEntity)
			return true;
	}
	return false;
}

// NeoTFIsFlagCarrier @ 0011046c -- an item_tfgoal is owned by this player.
bool NeoTFIsFlagCarrier(edict_t *pEntity)
{
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "item_tfgoal")) != NULL)
	{
		if(pFind->pev->owner == pEntity)
			return true;
	}
	return false;
}

// NeoTFHasInvisPowerUp @ 0009dcf0 -- only the FIRST ntf_invis_powerup is checked (sic).
bool NeoTFHasInvisPowerUp(edict_t *pEntity)
{
	CBaseEntity *pFind = UTIL_FindEntityByClassname((CBaseEntity *)NULL, "ntf_invis_powerup");
	if(pFind && (pFind->pev->owner == pEntity || pFind->pev->euser1 == pEntity))
		return true;
	return false;
}

// NeoTFIsFeignedSpy @ 00113070 -- a spy (playerclass 8) carrying the feign-death deadflag 5.
bool NeoTFIsFeignedSpy(edict_t *pEntity)
{
	if(!pEntity || !OFFSET(pEntity))
		return false;
	return !FStrEq(STRING(pEntity->v.netname), "")
	    && FStrEq(STRING(pEntity->v.classname), "player")
	    && pEntity->v.playerclass == 8      // spy
	    && pEntity->v.deadflag == 5;        // NeoTF feign-death
}

// NeoTFClientDisconnected @ 001116a8 -- classname still "player" but userid gone or netname empty.
bool NeoTFClientDisconnected(edict_t *pEntity)
{
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return false;
	return GETPLAYERUSERID(pEntity) == -1
	    || FStrEq(STRING(pEntity->v.netname), "");
}

// NTF_GetTeamColormap @ 00114578 -- fixed top/bottom colour pair per team.
int NTF_GetTeamColormap(int iTeam)
{
	switch(iTeam)
	{
	case 1: return 41110;
	case 2: return 1274;
	case 3: return 14125;
	case 4: return 28260;
	default: return 0;
	}
}

// NTF_ClassLock @ 000b2614 -- force a live player onto their locked class, killing them.
bool NTF_ClassLock(edict_t *pEntity)
{
	if(!pEntity || !OFFSET(pEntity))
		return false;
	if(!pEntity->free && NeoTFIsPlayer(pEntity) && pEntity->v.playerclass && pEntity->v.team)
	{
		int iLock = EntInfo2[ENTINDEX(pEntity)].ClassLock;
		if(iLock > 0 && iLock != 10 && iLock <= 11 && pEntity->v.playerclass != iLock)
		{
			pEntity->v.playerclass = iLock;
			if(IsAlive(pEntity))
				ClientKill(pEntity);
		}
	}
	return false;
}

// ntfTeamNames @0x6CFA80 -- runtime-filled team-name buffer (.bss, 320 bytes =
// 5 x 64). NeoTFSetTeamName strncpy's up to 64 bytes per team, so the stride is
// 64, not 16 -- the earlier [5][16] undersized it.
char ntfTeamNames[5][64];
int  ntfDidSetTeam = 0;    // 0x14d6a8 -- how many team names set this map

// NeoTFGetTeamName @ 0010e704 -- team 1..4 name, else the [0] slot.
char *NeoTFGetTeamName(int iTeam)
{
	if((unsigned)(iTeam - 1) <= 3)
		return ntfTeamNames[iTeam];
	return ntfTeamNames[0];
}

// NeoTFIsAlly @ 001126fc -- bit b of TeamAlly[a] (teams are 1-based; -1 to index).
bool NeoTFIsAlly(edict_t *pOne, edict_t *pTwo)
{
	int a = pOne->v.team - 1;
	int b = pTwo->v.team - 1;
	return a >= 0 && b >= 0 && ((TeamAlly[a] >> b) & 1) != 0;
}

// NeoTFGetIFF @ 001127c0 -- 0 no-team, 1 same team, 2 allied, 3 enemy.
int NeoTFGetIFF(edict_t *pEntity, edict_t *pOther)
{
	if(pEntity->v.team == 0)
		return 0;
	if(pOther->v.team == 0)
		return 0;
	if(pEntity->v.team == pOther->v.team)
		return 1;
	if(NeoTFIsAlly(pEntity, pOther))
		return 2;
	return 3;
}

// GetTFCBuildingType @ 000c5e44 -- classify a TFC building by classname.
int GetTFCBuildingType(edict_t *pEntity)
{
	const char *cn = STRING(pEntity->v.classname);
	if(FStrEq(cn, "building_sentrygun"))      return 1;
	if(FStrEq(cn, "building_sentrygun_base")) return 2;
	if(FStrEq(cn, "building_dispenser"))      return 3;
	if(FStrEq(cn, "building_teleporter"))     return 4;
	return 0;
}

// NeoTFNoBuildAreas @ 0010e76c -- any blocking brush/monster within iSize of the player.
bool NeoTFNoBuildAreas(edict_t *pEntity, int iSize)
{
	CBaseEntity *pFind = NULL;
	bool bFound = false;
	while((pFind = UTIL_FindEntityInSphere(pFind, pEntity->v.origin, (float)iSize)) != NULL)
	{
		const char *cn = STRING(pFind->pev->classname);
		if(FStrEq(cn, "func_nobuild") || FStrEq(cn, "func_door") || FStrEq(cn, "func_door_rotating")
		|| FStrEq(cn, "func_plat") || FStrEq(cn, "func_platrot") || FStrEq(cn, "func_nogrenades")
		|| FStrEq(cn, "monster_turret") || FStrEq(cn, "monster_miniturret")
		|| FStrEq(cn, "info_player_teamspawn") || FStrEq(cn, "func_conveyer"))
			bFound = true;
	}
	return bFound;
}

// NeoTFNoBuild @ 0010e950 -- reject a build: aiming too low, no room, or a nobuild area.
bool NeoTFNoBuild(edict_t *pEntity)
{
	if(CVAR_GET_FLOAT("ntf_disable_nobuild") != 0)
		return false;

	if(pEntity->v.v_angle.x > 65.0)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> ERROR: you cannot build/launch something at your feet...aim higher.\n");
		return true;
	}

	int iDist = 56;
	if(pEntity->v.playerclass == 4)      // demoman
		iDist = 40;

	UTIL_MakeVectors(pEntity->v.v_angle);
	Vector vecStart = pEntity->v.origin;
	Vector vecEnd = vecStart + gpGlobals->v_forward * iDist;
	TraceResult tr;
	UTIL_TraceLine(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);
	if(tr.flFraction != 1.0)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build/launch here.\n");
		return true;
	}

	if(NeoTFNoBuildAreas(pEntity, 64))
	{
		if(pEntity->v.playerclass == 3)
			NeoTFNoSpamTalkEntity(pEntity, "> You're not allowed to build or launch remotes from here!\n");
		else
			NeoTFNoSpamTalkEntity(pEntity, "> You're not allowed to build here!\n");
		return true;
	}
	return false;
}

// FVectorEq @ 0011439c -- exact per-component vector equality.
bool FVectorEq(const Vector &a, const Vector &b)
{
	if(a.x != b.x) return false;
	if(a.y != b.y) return false;
	return a.z == b.z;
}

// NeoTFSendStatusValue @ 001123c0 -- push up to three status HUD values.
void NeoTFSendStatusValue(edict_t *pEntity, int a, int b, int c)
{
	if(a) { MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusVal, NULL, pEntity); WRITE_BYTE(5); WRITE_SHORT(a); MESSAGE_END(); }
	if(b) { MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusVal, NULL, pEntity); WRITE_BYTE(6); WRITE_SHORT(b); MESSAGE_END(); }
	if(c) { MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusVal, NULL, pEntity); WRITE_BYTE(7); WRITE_SHORT(c); MESSAGE_END(); }
}

// UTIL_ClientSpeak @ 0012dad8 -- make a live classed player speak a sentence.
void UTIL_ClientSpeak(edict_t *pEntity, const char *pszSentence)
{
	if(!FStrEq(STRING(pEntity->v.classname), "player")) return;
	if(!IsAlive(pEntity)) return;
	if(pEntity->v.playerclass == 0) return;
	static char szCmd[256];
	sprintf(szCmd, "speak \"%s\"\n", pszSentence);
	NeoTFExecClientCommand(pEntity, szCmd);
}

// NTF_PlayerMaxHeal @ 0011811c -- heal, capped at max_health.
void NTF_PlayerMaxHeal(edict_t *pEntity, float flAmount)
{
	float amt = flAmount;
	if(flAmount < 0.0)
		amt = 0.0;
	if(pEntity->v.max_health < flAmount + pEntity->v.health)
		amt = pEntity->v.max_health - pEntity->v.health;
	if(amt != 0.0)
		pEntity->v.health = pEntity->v.health + amt;
}

// NTF_SetCvarLimits @ 00113ad4 -- clamp a cvar into [flMin, flMax] (-2.1e9 = no limit).
float NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax)
{
	float flVal = CVAR_GET_FLOAT(pszCvar);
	if(flMax > -2147483600.0 && flMax < flVal)
	{
		CVAR_SET_FLOAT(pszCvar, flMax);
		flVal = flMax;
	}
	if(flMin > -2147483600.0 && flMin > flVal)
	{
		CVAR_SET_FLOAT(pszCvar, flMin);
		return flMin;
	}
	return flVal;
}

// NTF_SetInputLimits @ 00113b60 -- clamp a value into [flMin, flMax].
float NTF_SetInputLimits(float flValue, float flMin, float flMax)
{
	float v = flValue;
	if(flMax > -2147483600.0 && flMax < flValue)
		v = flMax;
	if(flMin <= -2147483600.0)
		return v;
	if(v < flMin)
		return flMin;
	return v;
}

// NTF_GetTFCMissileOwner @ 000c8a3c -- owner of a TFC projectile, if a live player.
edict_t *NTF_GetTFCMissileOwner(edict_t *pEntity)
{
	if(!UTIL_IsValidEntity(pEntity))
		return NULL;
	const char *cn = STRING(pEntity->v.classname);
	if(FStrEq(cn,"tf_weapon_concussiongrenade") || FStrEq(cn,"tf_weapon_gasgrenade")
	|| FStrEq(cn,"tf_weapon_empgrenade") || FStrEq(cn,"tf_weapon_mirvgrenade")
	|| FStrEq(cn,"tf_weapon_mirvbomblet") || FStrEq(cn,"tf_weapon_nailgrenade")
	|| FStrEq(cn,"tf_weapon_napalmgrenade") || FStrEq(cn,"tf_weapon_caltrop")
	|| FStrEq(cn,"tf_ic_rocket") || FStrEq(cn,"tf_nailgun_nail")
	|| FStrEq(cn,"tf_rpg_rocket") || FStrEq(cn,"tf_flamethrower_burst")
	|| FStrEq(cn,"detpack") || FStrEq(cn,"tf_gl_grenade") || FStrEq(cn,"tf_gl_pipebomb"))
	{
		edict_t *pOwner = pEntity->v.owner;
		if(pOwner && (*g_engfuncs.pfnEntOffsetOfPEntity)(pOwner) && !pOwner->free && NeoTFIsPlayer(pOwner))
			return pOwner;
	}
	return NULL;
}

// UTIL_GetSentryGunFromBase @ 0012cf0c -- the sentrygun sitting on this base, if any.
edict_t *UTIL_GetSentryGunFromBase(edict_t *pEntity)
{
	if(!FStrEq(STRING(pEntity->v.classname), "building_sentrygun_base"))
		return NULL;
	Vector vecStart = pEntity->v.origin;
	Vector vecEnd = vecStart;
	vecEnd.z += 128.0;
	UTIL_MakeVectors(pEntity->v.v_angle);
	TraceResult tr;
	UTIL_TraceLine(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);
	if(tr.flFraction == 1.0)
		return NULL;
	edict_t *pHit = tr.pHit;
	if(!pHit || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pHit)
	   || !FStrEq(STRING(pHit->v.classname), "building_sentrygun"))
		return NULL;
	return pHit;
}

// NeoTFFindEntityForward @ 000b1300 -- trace forward flRange from origin+vecOffset.
edict_t *NeoTFFindEntityForward(edict_t *pEntity, float flRange, const Vector &vecOffset)
{
	if(flRange < 1.0)
		flRange = 1.0;
	if(flRange > 8192.0)
		flRange = 8192.0;
	if(NeoTFIsPlayer(pEntity))
	{
		Vector vecAim = pEntity->v.v_angle + pEntity->v.punchangle;
		UTIL_MakeVectors(vecAim);
	}
	else
		UTIL_MakeVectors(pEntity->v.v_angle);
	Vector vecStart = pEntity->v.origin + vecOffset;
	Vector vecEnd = vecStart + gpGlobals->v_forward * flRange;
	TraceResult tr;
	UTIL_TraceLine(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);
	return tr.pHit;
}

// NeoTFFindEntityForward @ 000b143c -- range only, offset = view_ofs.
edict_t *NeoTFFindEntityForward(edict_t *pEntity, float flRange)
{
	return NeoTFFindEntityForward(pEntity, flRange, pEntity->v.view_ofs);
}

// NeoTFFindEntityForward @ 000b1464 -- default 8192u range.
edict_t *NeoTFFindEntityForward(edict_t *pEntity)
{
	return NeoTFFindEntityForward(pEntity, 8192.0);
}

// UTIL_GetTeamColor @ 0012b0cc -- map the player's "topcolor" infokey to a team.
int UTIL_GetTeamColor(edict_t *pEntity)
{
	if(!pEntity)
		return -1;
	char dest[32];
	char *pBuf = (*g_engfuncs.pfnGetInfoKeyBuffer)(pEntity);
	strcpy(dest, (*g_engfuncs.pfnInfoKeyValue)(pBuf, (char *)"topcolor"));
	if(!strcmp(dest,"150") || !strcmp(dest,"153") || !strcmp(dest,"148") || !strcmp(dest,"140"))
		return 1;
	if(!strcmp(dest,"250") || !strcmp(dest,"255") || !strcmp(dest,"5"))
		return 2;
	if(!strcmp(dest,"45"))
		return 3;
	if(!strcmp(dest,"100") || !strcmp(dest,"80"))
		return 4;
	return pEntity->v.team;
}

// UTIL_IsDisguisedSpy @ 0012cec4 -- a spy showing another team's colour.
bool UTIL_IsDisguisedSpy(edict_t *pEntity, int iTeam)
{
	if(pEntity->v.playerclass != 8)
		return false;
	int iColor = UTIL_GetTeamColor(pEntity);
	if(iTeam == -1)
		return pEntity->v.team != iColor;
	return iTeam == iColor;
}

// NeoTFTalkEntity @ 000ee944 -- HUD_PRINTTALK a message to a live player.
// (Binary routes through pvPrivateData->pev->pContainingEntity, which resolves
// back to pEntity for any normal entity; the NULL-privatedata path is UB.)
void NeoTFTalkEntity(edict_t *pEntity, char *pszMsg)
{
	if(!pEntity || pEntity->free)
		return;
	if(FStrEq(STRING(pEntity->v.classname), "player"))
		ClientPrint(pEntity, 3, pszMsg);
}

// NeoTFNoSpamTalkEntity @ 000ee9d0 -- as above but rate-limited to 1/sec via NextTalk.
void NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszMsg)
{
	if(!pEntity->free && NeoTFIsPlayer(pEntity))
	{
		if(EntTimes[ENTINDEX(pEntity)].NextTalk <= gpGlobals->time)
		{
			NeoTFTalkEntity(pEntity, pszMsg);
			EntTimes[ENTINDEX(pEntity)].NextTalk = gpGlobals->time + 1.0;
		}
	}
}

// UTIL_SpeakSound @ 0012d03c -- every live player in radius speaks the sentence.
void UTIL_SpeakSound(const Vector &vecOrigin, int iRange, int iMaxCount, const char *pszSentence)
{
	int count = iMaxCount;
	if(count <= 0) count = 1;
	if(count > 32) count = 32;
	if(iRange <= 11) iRange = 12;
	if(iRange > 2048) iRange = 2048;
	unsigned char spoken = 0;
	CBaseEntity *pFind = NULL;
	do
	{
		pFind = UTIL_FindEntityInSphere(pFind, vecOrigin, (float)iRange);
		if(!pFind) break;
		if(FStrEq(STRING(pFind->pev->classname), "player"))
		{
			edict_t *pEdict = pFind->pev->pContainingEntity;
			if(IsAlive(pEdict))
			{
				static char szCmd[516];
				sprintf(szCmd, "speak \"%s\"\n", pszSentence);
				NeoTFExecClientCommand(pEdict, szCmd);
				spoken = 1;
			}
		}
	} while(spoken < count);
}

// UTIL_SpeakSoundPlayer @ 0012d13c -- speak near a player's origin.
void UTIL_SpeakSoundPlayer(edict_t *pEntity, const char *pszSentence)
{
	UTIL_SpeakSound(pEntity->v.origin, 8, 1, pszSentence);
}

// UTIL_EmitPlayerPainSound @ 001143e8 -- random pain sound, 0.5s rate-limited.
void UTIL_EmitPlayerPainSound(edict_t *pEntity)
{
	if(!FStrEq(STRING(pEntity->v.classname), "player")) return;
	if(EntTimes[ENTINDEX(pEntity)].LastPainSound > gpGlobals->time) return;
	const char *snd;
	switch(RANDOM_LONG(0, 5))
	{
	case 0:  snd = "player/pain1.wav"; break;
	case 1:  snd = "player/pain2.wav"; break;
	case 2:  snd = "player/pain3.wav"; break;
	case 3:  snd = "player/pain4.wav"; break;
	case 4:  snd = "player/pain5.wav"; break;
	default: snd = "player/pain6.wav"; break;
	}
	EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, snd, 1.0, 0.8, 0, 100);
	EntTimes[ENTINDEX(pEntity)].LastPainSound = gpGlobals->time + 0.5;
}

// FInViewCone2 @ 0008dc00 -- pEntity inside pLooker's 2D (yaw) view cone > flDot.
bool FInViewCone2(edict_t *pEntity, edict_t *pLooker, float flDot)
{
	UTIL_MakeVectors(pLooker->v.angles);
	float dx = pEntity->v.origin.x - pLooker->v.origin.x;
	float dy = pEntity->v.origin.y - pLooker->v.origin.y;
	float dist = sqrt(dx * dx + dy * dy);
	float nx, ny;
	if(dist != 0.0)
	{
		nx = dx / dist;
		ny = dy / dist;
	}
	else
	{
		nx = 0.0;
		ny = 0.0;
	}
	return (nx * gpGlobals->v_forward.x + ny * gpGlobals->v_forward.y) > flDot;
}

// NTF_DmgNeoTFBuilding @ 000c662c -- subtract damage from a flagged NeoTF building.
void NTF_DmgNeoTFBuilding(edict_t *pEntity, float flDamage)
{
	if(!pEntity || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pEntity)) return;
	if(pEntity->free) return;
	if(pEntity->v.takedamage == 0 || !FNeoFlagged(pEntity, 1) || !FNeoFlagged(pEntity, 12))
		return;
	pEntity->v.health -= flDamage;
}

// UTIL_ComputerGibs @ 0012c864 -- broadcast a computer-gib temp entity (svc 23, te 107).
void UTIL_ComputerGibs(const Vector &vecOrigin, float flSize, int iCount, float flLife)
{
	int life = (int)flLife;
	if(life <= 0) life = 1;
	if(life > 100) life = 100;
	if(flSize > 800.0) flSize = 800.0;
	if(flSize < 128.0) flSize = 128.0;
	int count = iCount;
	if(iCount > 10) count = 10;
	if(count <= 0) count = 1;
	int iModel = PRECACHE_MODEL("models/computergibs.mdl");
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(107);
		WRITE_COORD(vecOrigin.x);
		WRITE_COORD(vecOrigin.y);
		WRITE_COORD(vecOrigin.z);
		WRITE_COORD(flSize);
		WRITE_SHORT(iModel);
		WRITE_SHORT(count);
		WRITE_BYTE(life);
	MESSAGE_END();
}

// ===== leaf dependencies =====

extern unsigned char PlayerList[];   // defined in ntf_svcmd.cpp (32 x 164 bytes)

// NTF_GiveTFCWeapon @ 001169cc -- give a TFC weapon unless already owned.
void NTF_GiveTFCWeapon(edict_t *pEntity, const char *pszWeapon)
{
	if(!NeoTFIsPlayer(pEntity)) return;
	if(UTIL_FindEntityByOwner(pEntity, 0, (char *)pszWeapon)) return;
	NeoTF_GiveNamedItem(pEntity, pszWeapon);
}

// UTIL_FVisibleWater @ 0012c67c -- can a1 see a2 given their waterlevels.
bool UTIL_FVisibleWater(edict_t *a1, edict_t *a2)
{
	if(!a1 || !(*g_engfuncs.pfnEntOffsetOfPEntity)(a1) || a1->free) return false;
	if(!a2 || !(*g_engfuncs.pfnEntOffsetOfPEntity)(a2) || a2->free) return false;
	int v4 = a1->v.waterlevel, v5 = a2->v.waterlevel;
	if(v4 == v5) return true;
	if(v4 == 0) { if(v5 == 1 || v5 == 2) return true; if(v5 == 3) return false; }
	if(v4 == 1) { if(v5 == 0 || v5 == 2) return true; if(v5 == 3) return false; }
	if(v4 == 2) { if(v5 >= 2) { if(v5 == 3) return false; return v4 == 3 && v5 == 2; } return true; }
	return v4 == 3 && v5 == 2;
}

// NTF_HasTimerInfection @ 00116db0 -- infection carried by a "timer" ent owned by this player.
edict_t *NTF_HasTimerInfection(edict_t *pEntity)
{
	if(!NeoTFIsPlayer(pEntity)) return NULL;
	edict_t *pResult = NULL;
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "timer")) != NULL)
	{
		if(pFind->pev->owner == pEntity && pFind->pev->enemy)
			pResult = pFind->pev->enemy;
	}
	return pResult;
}

// NTF_InitPlayerList @ 00118da8 -- clear the 32 player-list records.
void NTF_InitPlayerList(void)
{
	for(int i = 0; i < 32; ++i)
	{
		unsigned char *pRec = &PlayerList[164 * i];
		*(edict_t **)pRec = NULL;
		pRec[4] = 0;
		pRec[36] = 0;
	}
}

// UTIL_MaxPlayerName @ 0012e778 -- 31-char netname. Binary returns a stack buffer
// (dangling, consumed immediately by callers); static preserves that property.
char *UTIL_MaxPlayerName(edict_t *pEntity)
{
	static char dest[32];
	dest[0] = 0;
	if(pEntity && (*g_engfuncs.pfnEntOffsetOfPEntity)(pEntity) && !pEntity->free
	   && NeoTFIsPlayer(pEntity) && pEntity->v.netname
	   && ENTINDEX(pEntity) > 0 && ENTINDEX(pEntity) <= gpGlobals->maxClients)
	{
		strncpy(dest, STRING(pEntity->v.netname), 31);
		dest[31] = 0;
	}
	return dest;
}

// ===== callers unblocked above =====

// NTF_GiveClassTFCWeapon @ 00116a1c -- give the TFC loadout for the player class.
void NTF_GiveClassTFCWeapon(edict_t *pEntity)
{
	if(!NeoTFIsPlayer(pEntity)) return;
	switch(pEntity->v.playerclass)
	{
	case 1:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_ng");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 2:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_sniperrifle");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_autorifle");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_ng");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 3:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_rpg");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_supershotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 4:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_gl");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_pl");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 5:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_medikit");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_supershotgun");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_superng");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_shotgun");
		break;
	case 6:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_ac");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_supershotgun");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 7:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_flamethrower");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_ic");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_shotgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	case 8:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_knife");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_tranq");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_supershotgun");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_ng");
		NeoTFExecClientCommand(pEntity, "tf_weapon_ng");
		break;
	case 9:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_spanner");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_supershotgun");
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_railgun");
		NeoTFExecClientCommand(pEntity, "tf_weapon_spanner;");
		break;
	case 11:
		NTF_GiveTFCWeapon(pEntity, "tf_weapon_axe");
		NeoTFExecClientCommand(pEntity, "tf_weapon_axe;");
		break;
	default:
		break;
	}
}

// NTF_IsInfected @ 00116e10 -- player carries a biocannon timer infection (enemy IFF).
bool NTF_IsInfected(edict_t *pEntity)
{
	if(!NeoTFIsPlayer(pEntity)) return false;
	edict_t *pInf = NTF_HasTimerInfection(pEntity);
	if(pInf && NeoTFGetIFF(pEntity, pInf) != 3) return false;
	return pInf != NULL;
}

// NTF_FillPlayerList @ 00118c84 -- snapshot connected players into PlayerList.
void NTF_FillPlayerList(void)
{
	NTF_InitPlayerList();
	for(int i = 1; i <= gpGlobals->maxClients; ++i)
	{
		edict_t *pClient = INDEXENT(i);
		if(!pClient || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pClient)) continue;
		if(pClient->free || !NeoTFIsPlayer(pClient) || !pClient->v.netname) continue;
		int idx = 164 * (ENTINDEX(pClient) - 1);
		*(edict_t **)&PlayerList[idx] = pClient;
		strcpy((char *)&PlayerList[idx + 4], UTIL_MaxPlayerName(pClient));
		if(NeoTFIsPlayerBot(pClient))
			strncpy((char *)&PlayerList[idx + 36], "UNKNOWN", 127);
		else
			strncpy((char *)&PlayerList[idx + 36], (*g_engfuncs.pfnGetPlayerAuthId)(pClient), 127);
	}
}

// GetClosestEnemy @ 00113210 -- nearest visible in-cone enemy player within range.
CBaseEntity *GetClosestEnemy(CBaseEntity *pLooker, const Vector &vecOrigin, float flRange, float flCone, bool bWater)
{
	edict_t *pLookerEdict = pLooker->pev->pContainingEntity;
	if(!pLookerEdict) return NULL;
	CBaseEntity *pBest = NULL;
	int flBest = 8192;
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
	{
		if(FStrEq(STRING(pLookerEdict->v.classname), "player"))
			UTIL_MakeVectors(pLookerEdict->v.v_angle);
		else
			UTIL_MakeVectors(pLookerEdict->v.angles);
		edict_t *pTarget = pFind->pev->pContainingEntity;
		TraceResult tr;
		UTIL_TraceLine(vecOrigin, pFind->pev->origin, dont_ignore_monsters, pLookerEdict, &tr);
		int iff = NeoTFGetIFF(pLookerEdict, pTarget);
		bool waterOK = bWater ? UTIL_FVisibleWater(pTarget, pLookerEdict) : true;
		bool candidate = false;
		if(tr.pHit == pTarget)
		{
			int dist = (int)(pFind->pev->origin - vecOrigin).Length();
			if(flBest > dist && FVisible(vecOrigin, pTarget) && FInViewCone2(pTarget, pLookerEdict, flCone)
			   && pLookerEdict->v.team != pTarget->v.team && !NeoTFHasInvisPowerUp(pTarget)
			   && !UTIL_IsDisguisedSpy(pTarget, pLookerEdict->v.team) && !pTarget->v.deadflag && waterOK)
				candidate = (iff == 3);
		}
		if(candidate)
		{
			flBest = (int)(pFind->pev->origin - vecOrigin).Length();
			pBest = pFind;
		}
	}
	if(pBest && (float)flBest < flRange)
		return pBest;
	return NULL;
}

// GetClosestPlayer @ 001136c4 -- nearest visible in-cone player within range (any team).
CBaseEntity *GetClosestPlayer(CBaseEntity *pLooker, const Vector &vecOrigin, float flRange, float flCone, bool bWater)
{
	edict_t *pLookerEdict = pLooker->pev->pContainingEntity;
	if(!pLookerEdict) return NULL;
	CBaseEntity *pBest = NULL;
	int flBest = 8192;
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
	{
		if(FStrEq(STRING(pLookerEdict->v.classname), "player"))
			UTIL_MakeVectors(pLookerEdict->v.v_angle);
		else
			UTIL_MakeVectors(pLookerEdict->v.angles);
		edict_t *pTarget = pFind->pev->pContainingEntity;
		TraceResult tr;
		UTIL_TraceLine(vecOrigin, pFind->pev->origin, dont_ignore_monsters, pLookerEdict, &tr);
		bool waterOK = bWater ? UTIL_FVisibleWater(pTarget, pLookerEdict) : true;
		bool candidate = false;
		if(tr.pHit == pTarget)
		{
			int dist = (int)(pFind->pev->origin - vecOrigin).Length();
			if(flBest > dist && FVisible(vecOrigin, pTarget) && FInViewCone2(pTarget, pLookerEdict, flCone)
			   && !pTarget->v.deadflag)
				candidate = waterOK;
		}
		if(candidate)
		{
			flBest = (int)(pFind->pev->origin - vecOrigin).Length();
			pBest = pFind;
		}
	}
	if(pBest && (float)flBest < flRange)
		return pBest;
	return NULL;
}

// GetClosestFriendly @ 00113480 -- nearest visible in-cone friendly (IFF 1, or 2 if bAllies).
CBaseEntity *GetClosestFriendly(CBaseEntity *pLooker, const Vector &vecOrigin, float flRange, float flCone, bool bWater, bool bAllies)
{
	edict_t *pLookerEdict = pLooker->pev->pContainingEntity;
	if(!pLookerEdict) return NULL;
	CBaseEntity *pBest = NULL;
	int flBest = 8192;
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
	{
		if(FStrEq(STRING(pLookerEdict->v.classname), "player"))
			UTIL_MakeVectors(pLookerEdict->v.v_angle);
		else
			UTIL_MakeVectors(pLookerEdict->v.angles);
		edict_t *pTarget = pFind->pev->pContainingEntity;
		TraceResult tr;
		UTIL_TraceLine(vecOrigin, pFind->pev->origin, dont_ignore_monsters, pLookerEdict, &tr);
		bool waterOK = bWater ? UTIL_FVisibleWater(pTarget, pLookerEdict) : true;
		bool candidate = false;
		if(tr.pHit == pTarget)
		{
			int dist = (int)(pFind->pev->origin - vecOrigin).Length();
			if(flBest > dist && FVisible(vecOrigin, pTarget) && FInViewCone2(pTarget, pLookerEdict, flCone)
			   && !pTarget->v.deadflag && waterOK
			   && (NeoTFGetIFF(pLookerEdict, pTarget) == 1
			       || (NeoTFGetIFF(pLookerEdict, pTarget) == 2 && bAllies)))
				candidate = true;
		}
		if(candidate)
		{
			flBest = (int)(pFind->pev->origin - vecOrigin).Length();
			pBest = pFind;
		}
	}
	if(pBest && (float)flBest < flRange)
		return pBest;
	return NULL;
}

// NTF_DmgTFCBuilding @ 000c61f4 -- damage a TFC building via a temporary trigger_hurt.
void NTF_DmgTFCBuilding(edict_t *pEntity, float flDamage, int bGibs)
{
	if(!pEntity || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pEntity) || pEntity->free)
		return;
	const char *cn = STRING(pEntity->v.classname);
	if(!FStrEq(cn,"building_sentrygun") && !FStrEq(cn,"building_sentrygun_base")
	   && !FStrEq(cn,"building_dispenser") && !FStrEq(cn,"building_teleporter"))
		return;

	edict_t *pTarget = NULL;
	float flHealth = 0.0;
	switch(GetTFCBuildingType(pEntity))
	{
	case 1: case 3: case 4:
		pTarget = pEntity;
		flHealth = pEntity->v.health;
		break;
	case 2:
		pTarget = UTIL_GetSentryGunFromBase(pEntity);
		if(pTarget) flHealth = pEntity->v.health;
		break;
	default:
		break;
	}

	float flCap = 5.0;
	if(flHealth > 5.0) flCap = flHealth;
	if(!pTarget) return;

	if(flDamage < flCap)
	{
		pTarget->v.health -= flDamage;
	}
	else
	{
		Vector vecOrigin = VecBModelOrigin(pTarget);
		edict_t *pHurt = CREATE_NAMED_ENTITY(MAKE_STRING("trigger_hurt"));
		pHurt->v.dmg = flCap;
		pHurt->v.origin = vecOrigin;
		UTIL_SetOrigin(&pHurt->v, pHurt->v.origin);
		UTIL_SetSize(&pHurt->v, Vector(-2,-2,-1), Vector(2,2,1));
		pHurt->v.spawnflags |= (1<<30);
		NeoTFSetEntKeyValue(pHurt, "deathtype", "worldspawn");
		DispatchSpawn(pHurt);
		UTIL_SetOrigin(&pHurt->v, pHurt->v.origin);
		UTIL_SetSize(&pHurt->v, Vector(2,2,1), Vector(-2,-2,-1));
		DispatchTouch(pHurt, pTarget);
		DispatchUse(pHurt, pTarget);
		pHurt->v.flags |= FL_KILLME;
	}

	if(bGibs)
	{
		Vector vecOrigin = VecBModelOrigin(pTarget);
		UTIL_ComputerGibs(vecOrigin, 352.0, 3, 10.0);
	}
}

// ComW @ 000b0eec -- command word equals argv(0). (Global; ntf_admin.cpp has its own static.)
bool ComW(const char *s1)
{
	return strcmp(s1, CMD_ARGV(0)) == 0;
}

// NTF_GetPlayerAuthID / NTF_GetPlayerAuthId @ (helper) -- engine auth id string.
const char *NTF_GetPlayerAuthId(edict_t *pEntity)
{
	return (*g_engfuncs.pfnGetPlayerAuthId)(pEntity);
}

const char *NTF_GetPlayerAuthID(edict_t *pEntity)
{
	return NTF_GetPlayerAuthId(pEntity);
}

// UTIL_WeaponStrip @ 00116900 -- spawn a player_weaponstrip that use-strips the player.
bool UTIL_WeaponStrip(edict_t *pEntity)
{
	if(!UTIL_IsValidEntity(pEntity) || !NeoTFIsPlayer(pEntity))
		return false;
	edict_t *pStrip = CREATE_NAMED_ENTITY(MAKE_STRING("player_weaponstrip"));
	pStrip->v.origin = pEntity->v.origin;
	UTIL_SetSize(&pStrip->v, pEntity->v.mins, pEntity->v.maxs);
	pStrip->v.spawnflags |= (1<<30);
	DispatchSpawn(pStrip);
	DispatchUse(pStrip, pEntity);
	pStrip->v.flags |= FL_KILLME;
	return true;
}

// NeoTFKillThisPlayer @ 000c5914 -- trigger_hurt kill with a themed deathtype by iType.
void NeoTFKillThisPlayer(edict_t *pEntity, int iType)
{
	if(!NeoTFIsPlayer(pEntity)) return;
	if(!IsAlive(pEntity)) return;
	edict_t *pHurt = CREATE_NAMED_ENTITY(MAKE_STRING("trigger_hurt"));
	pHurt->v.dmg = 500.0;
	pHurt->v.origin = Vector(8000.0, 8000.0, (float)RANDOM_LONG(8000, 9999));
	pHurt->v.spawnflags |= (1<<30);
	char dest[128];
	dest[0] = 0;
	switch(iType)
	{
	case 0:   strncpy(dest, "pissing_off_admin", 127); break;
	case 1:   strncpy(dest, "suicide_by_stupidity", 127); break;
	case 2:   strncpy(dest, "explosive_diarrhea", 127); break;
	case 3:   strncpy(dest, "ruptured_hemorrhoid", 127); break;
	case 4:   strncpy(dest, "chronic_masturbation", 127); break;
	case 5:   strncpy(dest, "autoerotic_asphyxiation", 127); break;
	case 6:   strncpy(dest, "neotf", 127); break;
	case 7:   strncpy(dest, "ntf_llamacage_parole", 127); break;
	case 8:   strncpy(dest, "building_teleporter", 127); break;
	case 9:   strncpy(dest, "ntf_barnacle", 127); break;
	case 10:  strncpy(dest, "ntf_tentacle", 127); break;
	case 11:  strncpy(dest, "ntf_tank", 127); break;
	case 12:  strncpy(dest, "ntf_forcetouch_mg", 127); break;
	case 187: strncpy(dest, "worldspawn", 127); break;
	default:  strncpy(dest, "teledeath", 127); break;
	}
	NeoTFSetEntKeyValue(pHurt, "deathtype", dest);
	DispatchSpawn(pHurt);
	DispatchTouch(pHurt, pEntity);
	pHurt->v.flags |= FL_KILLME;
}

// UTIL_IsInRespawn @ 0012c9a4 -- in a nobuild area with a visible nearby turret.
bool UTIL_IsInRespawn(edict_t *pEntity, int iMaxDist)
{
	if(iMaxDist <= 0) iMaxDist = 1;
	bool bNoBuild = false, bTurret = false, bVisible = false;
	Vector vecOrigin = pEntity->v.origin;

	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityInSphere(pFind, vecOrigin, 1.0)) != NULL)
	{
		const char *cn = STRING(pFind->pev->classname);
		if(FStrEq(cn, "func_nobuild") || FStrEq(cn, "func_nogrenades"))
			bNoBuild = true;
	}

	CBaseEntity *pNearest = NULL;
	int iDist = 8192;
	pFind = NULL;
	while((pFind = UTIL_FindEntityInSphere(pFind, vecOrigin, (float)iDist)) != NULL)
	{
		const char *cn = STRING(pFind->pev->classname);
		if(FStrEq(cn, "monster_turret") || FStrEq(cn, "monster_sentry") || FStrEq(cn, "monster_miniturret"))
		{
			iDist = (int)(pFind->pev->origin - vecOrigin).Length();
			pNearest = pFind;
			bTurret = true;
		}
	}

	if(pNearest && iDist <= iMaxDist && FVisible(vecOrigin, pNearest->pev->pContainingEntity))
		bVisible = true;

	if(bTurret)
	{
		if(!bNoBuild || !bVisible) return false;
	}
	else if(!bNoBuild)
	{
		return false;
	}
	return true;
}

// FBoxVisible @ 0012db80 -- trace to up to 5 random points in the target box; first clear one wins.
bool FBoxVisible(edict_t *pLooker, edict_t *pTarget, Vector &vecTargetOrigin, float flSize)
{
	if(pLooker->v.groupinfo == 3)
	{
		if(pTarget->v.groupinfo == 0) return false;
	}
	else if(pTarget->v.groupinfo == 3)
	{
		return false;
	}

	Vector vecEye = pLooker->v.origin + pLooker->v.view_ofs;
	int tries = 0;
	while(1)
	{
		Vector vecPoint;
		vecPoint.x = pTarget->v.origin.x + RANDOM_FLOAT(flSize + pTarget->v.mins.x, pTarget->v.maxs.x - flSize);
		vecPoint.y = pTarget->v.origin.y + RANDOM_FLOAT(flSize + pTarget->v.mins.y, pTarget->v.maxs.y - flSize);
		vecPoint.z = pTarget->v.origin.z + RANDOM_FLOAT(flSize + pTarget->v.mins.z, pTarget->v.maxs.z - flSize);
		TraceResult tr;
		UTIL_TraceLine(vecEye, vecPoint, ignore_monsters, ignore_glass, pLooker, &tr);
		if(tr.flFraction == 1.0)
		{
			vecTargetOrigin = vecPoint;
			return true;
		}
		if(++tries > 4)
			return false;
	}
}

// NeoTFGetPlayerDamage @ 00112490 -- damage after armour; optionally apply, pain, blood.
// Returns the damage dealt, or -1.0 if it would be lethal.
float NeoTFGetPlayerDamage(edict_t *pEntity, float flDamage, bool bApply, bool bPain, bool bBlood)
{
	float flAsk = flDamage;
	float flHealth = pEntity->v.health;
	if(flDamage < 0.0)
		flAsk = 0.0;
	if(!NeoTFIsPlayer(pEntity))
		return 0.0;
	if(pEntity->v.takedamage == 0 || NeoTFIsInvulnerable(pEntity) || pEntity->v.health < 1.0
	   || (pEntity->v.deadflag && !NeoTFIsFeignedSpy(pEntity)))
		return 0.0;

	if(pEntity->v.armorvalue > 0.0)
	{
		float flToArmorSide = flAsk * 0.34999999f;
		float flArmorDmg = (flAsk - flToArmorSide) * 0.85000002f;
		if(flArmorDmg <= pEntity->v.armorvalue)
		{
			pEntity->v.armorvalue = pEntity->v.armorvalue - flArmorDmg;
			flAsk = flToArmorSide;
		}
		else
		{
			pEntity->v.armorvalue = 0.0;
			flAsk = flAsk - pEntity->v.armorvalue * (1.0f / 0.85000002f);
		}
	}

	pEntity->v.punchangle.x = -2.0;

	if(flHealth > flAsk)
	{
		if(bApply)
			pEntity->v.health = pEntity->v.health - (float)(int)flAsk;
		if(bPain)
			UTIL_EmitPlayerPainSound(pEntity);
		if(bBlood)
		{
			Vector vecBlood;
			vecBlood.x = pEntity->v.origin.x;
			vecBlood.y = pEntity->v.origin.y;
			vecBlood.z = pEntity->v.origin.z + (float)RANDOM_LONG(0, 24);
			if(NeoTFIsFeignedSpy(pEntity))
				vecBlood.z -= 34.0;
			UTIL_BloodDrips(vecBlood, g_vecZero, 247, 40);
		}
		return flAsk;
	}
	else
	{
		if(pEntity->v.armorvalue > 0.0)
			pEntity->v.armorvalue = 0.0;
		return -1.0;
	}
}

// NTF_SpawnRocket @ 000caf60 -- spawn a tf_gl_grenade rocket aimed along vecDir.
edict_t *NTF_SpawnRocket(const Vector &vecOrigin, const Vector &vecDir, int iDamage, edict_t *pOwner)
{
	edict_t *pRocket = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	if(!pRocket || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pRocket))
		return NULL;
	DispatchSpawn(pRocket);
	pRocket->v.origin = vecOrigin;
	pRocket->v.owner = pOwner;
	pRocket->v.dmg = (float)iDamage;
	pRocket->v.angles = UTIL_VecToAngles(vecDir);
	UTIL_MakeVectors(pRocket->v.angles);
	pRocket->v.velocity = gpGlobals->v_forward;
	pRocket->v.effects &= ~0x40;
	SET_MODEL(pRocket, "models/rpgrocket.mdl");
	pRocket->v.gravity = 0.1;
	pRocket->v.movetype = 5;   // MOVETYPE_FLY
	pRocket->v.avelocity = Vector(0, 0, 0);
	return pRocket;
}

// NTF_DeployViewEnt @ 000e83d0 -- spawn an ntf_view_ent and point the player camera at it.
edict_t *NTF_DeployViewEnt(edict_t *pPlayer, edict_t *pTank, const Vector &vecOrigin, const Vector &vecView)
{
	if(!FStrEq(STRING(pPlayer->v.classname), "player"))
		return NULL;
	edict_t *pView = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	DispatchSpawn(pView);
	pView->v.view_ofs = vecView;
	pView->v.angles = pPlayer->v.angles;
	pView->v.angles.z = 0;
	pView->v.velocity = g_vecZero;
	pView->v.avelocity = g_vecZero;
	pView->v.takedamage = DAMAGE_NO;
	pView->v.health = 1000000.0;
	pView->v.solid = SOLID_NOT;
	pView->v.origin = vecOrigin;
	pView->v.owner = pPlayer;
	pView->v.euser1 = pTank ? pTank : pPlayer;
	pView->v.vuser1 = vecView;
	pView->v.iuser1 = 0;
	pView->v.iuser2 = 0;
	pView->v.iuser3 = 0;
	pView->v.movetype = MOVETYPE_NOCLIP;
	pView->v.classname = MAKE_STRING("ntf_view_ent");
	SET_MODEL(pView, "models/nail.mdl");
	pView->v.renderamt = 0;
	pView->v.rendermode = kRenderTransTexture;
	pView->v.renderfx = kRenderFxNone;
	NEOFLAG(pView, 5);
	pView->v.nextthink = gpGlobals->time;
	SET_VIEW(pPlayer, pView);
	return pView;
}

// UTIL_FindPlayer @ 0012c3e4 -- find a player by "#slot", exact authid/userid, or unique name substring.
edict_t *UTIL_FindPlayer(const char *s1)
{
	edict_t *pMatch = NULL;
	if(s1[0] == '#' && strtol(s1 + 1, NULL, 10) > 0)
	{
		int idx = strtol(s1 + 1, NULL, 10);
		if(idx > gpGlobals->maxClients) return NULL;
		pMatch = INDEXENT(idx);
		if(GETPLAYERUSERID(pMatch) <= 0) return NULL;
	}
	else
	{
		CBaseEntity *pFind = NULL;
		while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
		{
			edict_t *pE = pFind->pev->pContainingEntity;
			if(!strcmp(s1, (*g_engfuncs.pfnGetPlayerAuthId)(pE)))
				return pE;
			char s[128];
			snprintf(s, 128, "%d", GETPLAYERUSERID(pE));
			if(!strcmp(s1, s))
				return pE;
			if(UTIL_IsSubstring(STRING(pE->v.netname), s1, 1))
			{
				if(pMatch) return NULL;
				pMatch = pE;
			}
		}
	}
	return pMatch;
}

// NTF_AdjustPlayerCellAmmo @ 000d958c -- give the player cell ammo via a use-ITG.
void NTF_AdjustPlayerCellAmmo(edict_t *pEntity, int iCells)
{
	if(!pEntity || !OFFSET(pEntity) || pEntity->free || !NeoTFIsPlayer(pEntity))
		return;
	infotfgoal_t itg;
	NTF_Init_ITG(&itg);
	itg.wait = 10.0;
	itg.ammo_cells = iCells;
	itg.goal_activation = 0;
	itg.goal_effects = 1;
	itg.goal_result = 1;
	strcpy(itg.noise, "common/null.wav");
	NTF_SetUseITG(pEntity, itg, true);
}

// NeoTFUndisguiseSpy @ 00111900 -- drop a spy disguise: spawn an ntf_view_ent style marker.
void NeoTFUndisguiseSpy(edict_t *pEntity)
{
	if(!pEntity || !OFFSET(pEntity)) return;
	if(pEntity->v.playerclass != 8 || !IsAlive(pEntity)) return;
	NeoTFLogTriggerCommand(pEntity, "undisguised_spy", pEntity);

	edict_t *pMarker = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	infotfgoal_t itg;
	NTF_Init_ITG(&itg);
	itg.wait = 30.0;
	strcpy(itg.message, "#Disguise_Lost");
	itg.goal_activation = 0;
	itg.goal_effects = 1;
	itg.goal_result = 17;
	NTF_Set_ITG_KeyVal(pMarker, itg);

	DispatchSpawn(pMarker);
	DispatchUse(pMarker, pEntity);
	pMarker->v.euser1 = pEntity;
	pMarker->v.angles = g_vecZero;
	pMarker->v.origin = pEntity->v.origin;
	UTIL_SetSize(&pMarker->v, Vector(-8, -8, 0), Vector(8, 8, 16));
	pMarker->v.spawnflags |= (1<<30);
	NEOFLAG(pMarker, 3);
	SET_MODEL(pMarker, "models/nail.mdl");
	pMarker->v.renderamt = 0;
	pMarker->v.rendermode = kRenderTransColor;
	pMarker->v.renderfx = kRenderFxNone;
	pMarker->v.flags |= FL_KILLME;
}

// ---------------------------------------------------------------------------
// HL SDK boilerplate that NeoTF_i486.so carries no symbol for -- referenced by
// the port's copied cbase/util code but never reached by NeoTF itself. Standard
// self-contained definitions; UpdateOnRemove is a no-op because this plugin has
// no WorldGraph / global-state to unlink from.
// ---------------------------------------------------------------------------

EHANDLE::operator CBaseEntity *()
{
	edict_t *pent = m_pent;
	if(pent && pent->serialnumber == m_serialnumber)
		return (CBaseEntity *)GET_PRIVATE(pent);
	return NULL;
}

CBaseEntity *EHANDLE::operator = (CBaseEntity *pEntity)
{
	if(pEntity)
	{
		m_pent = ENT(pEntity->pev);
		if(m_pent)
			m_serialnumber = m_pent->serialnumber;
	}
	else
	{
		m_pent = NULL;
		m_serialnumber = 0;
	}
	return pEntity;
}

void CBaseEntity::UpdateOnRemove(void)
{
}

int SENTENCEG_Lookup(const char *sample, char *sentencenum)
{
	return -1;   // NeoTF ships no sentence table; callers treat -1 as "not found".
}

// dword_602474 @0x602474 -- per-team "hunt" flag array (set to -1 to hunt a team).
int g_iTeamHunt[4];

// NeoTFIsHunted @ 00110984 -- a named player who is a llama (class 11, LlamaTime 0) or on a hunted team.
bool NeoTFIsHunted(edict_t *pEntity)
{
	if(!pEntity || !OFFSET(pEntity)) return false;
	if(!FStrEq(STRING(pEntity->v.netname), "") && FStrEq(STRING(pEntity->v.classname), "player"))
	{
		if(pEntity->v.playerclass == 11)
		{
			if(EntTimes[ENTINDEX(pEntity)].LlamaTime == 0.0)
				return true;
		}
		if(g_iTeamHunt[pEntity->v.team - 1] == -1)
			return true;
	}
	return false;
}

// ===== beam subsystem (CBeam-style, driven through pev fields) =====

// NTF_BeamCreate @ 000c7654 -- spawn a white "beam" custom entity for the given sprite.
edict_t *NTF_BeamCreate(const char *pszSprite, int iWidth)
{
	edict_t *pBeam = CREATE_NAMED_ENTITY(MAKE_STRING("beam"));
	if(!pBeam) return NULL;
	pBeam->v.flags |= FL_CUSTOMENTITY;
	pBeam->v.rendercolor = Vector(255, 255, 255);
	pBeam->v.renderamt = 255;
	pBeam->v.animtime = 0;
	pBeam->v.frame = 0;
	pBeam->v.rendermode = 0;
	pBeam->v.sequence = 0;
	pBeam->v.skin = 0;
	pBeam->v.body = 0;
	pBeam->v.model = MAKE_STRING(pszSprite);
	pBeam->v.modelindex = PRECACHE_MODEL((char *)pszSprite);
	pBeam->v.scale = (float)iWidth;
	DispatchSpawn(pBeam);
	NEOFLAG(pBeam, 3);
	return pBeam;
}

// NTF_BeamSetEndEntity @ 000c782c -- point the beam end at an entity index (packed into skin).
void NTF_BeamSetEndEntity(edict_t *pBeam, int iEndEnt)
{
	const char *cn = STRING(pBeam->v.classname);
	if(!FStrEq(cn,"beam") && !FStrEq(cn,"env_beam") && !FStrEq(cn,"env_laser"))
		return;
	pBeam->v.skin = ((pBeam->v.skin & 0xF000) << 12) | (iEndEnt & 0xFFF);
	pBeam->v.aiment = INDEXENT(iEndEnt);
}

// NTF_RelinkBeam @ 000c7900 -- recompute the beam bbox from its two endpoints.
void NTF_RelinkBeam(edict_t *pBeam)
{
	const char *cn = STRING(pBeam->v.classname);
	if(!FStrEq(cn,"beam") && !FStrEq(cn,"env_beam") && !FStrEq(cn,"env_laser"))
		return;

	int type = pBeam->v.rendermode & 0xF;

	Vector vecA, vecB;
	bool haveA = false, haveB = false;

	if(type == 2)
	{
		edict_t *pE = INDEXENT(pBeam->v.sequence & 0xFFF);
		if(pE) { vecA = pE->v.origin; haveA = true; }
	}
	if(!haveA)
		vecA = pBeam->v.origin;

	if(type == 0 || type == 3)
	{
		vecB = pBeam->v.angles;
		haveB = true;
	}
	if(!haveB)
	{
		edict_t *pE = INDEXENT(pBeam->v.skin & 0xFFF);
		if(pE)
			vecB = pE->v.origin;
		else
			vecB = pBeam->v.angles;
	}

	Vector mins, maxs;
	mins.x = (vecA.x < vecB.x) ? vecA.x : vecB.x;
	mins.y = (vecB.y > vecA.y) ? vecA.y : vecB.y;
	mins.z = (vecA.z < vecB.z) ? vecA.z : vecB.z;
	maxs.x = (vecA.x > vecB.x) ? vecA.x : vecB.x;
	maxs.y = (vecB.y < vecA.y) ? vecB.y : vecA.y;
	maxs.z = (vecA.z > vecB.z) ? vecA.z : vecB.z;

	mins = mins - pBeam->v.origin;
	maxs = maxs - pBeam->v.origin;
	UTIL_SetSize(&pBeam->v, mins, maxs);
	UTIL_SetOrigin(&pBeam->v, pBeam->v.origin);
}

// NTF_BeamPointEntInit @ 000c7cfc -- anchor beam start at a point, end at an entity.
void NTF_BeamPointEntInit(edict_t *pBeam, const Vector &vecStart, int iEndEnt)
{
	const char *cn = STRING(pBeam->v.classname);
	if(!FStrEq(cn,"beam") && !FStrEq(cn,"env_beam") && !FStrEq(cn,"env_laser"))
		return;
	pBeam->v.rendermode = (pBeam->v.rendermode & 0xF0) | 1;
	pBeam->v.origin = vecStart;
	NTF_BeamSetEndEntity(pBeam, iEndEnt);
	pBeam->v.sequence &= 0xFFF;
	pBeam->v.skin &= 0xFFF;
	NTF_RelinkBeam(pBeam);
}

// NTF_Tripbeam @ 000cc64c -- a team-coloured laser tripbeam from the player to vecEnd.
void NTF_Tripbeam(edict_t *pEntity, Vector vecEnd)
{
	edict_t *pBeam = NTF_BeamCreate("sprites/laserbeam.spr", 10);
	if(!pBeam) return;
	NTF_BeamPointEntInit(pBeam, vecEnd, ENTINDEX(pEntity));
	pBeam->v.euser1 = pEntity;
	pEntity->v.euser3 = pBeam;
	pBeam->v.euser2 = pEntity->v.euser1;

	float r, g, b;
	switch(pEntity->v.team)
	{
	case 1:  r = 0;   g = 0;   b = 255; break;
	case 2:  r = 255; g = 0;   b = 0;   break;
	case 3:  r = 255; g = 255; b = 0;   break;
	case 4:  r = 0;   g = 255; b = 0;   break;
	default: r = 255; g = 255; b = 255; break;
	}
	pBeam->v.rendercolor = Vector(r, g, b);
	pBeam->v.renderamt = 64;
	pBeam->v.animtime = 255;
	pBeam->v.nextthink = gpGlobals->time + 1.0;
}

// NeoTFPlayerView @ 0011172c -- the entity a player's camera is currently slaved to.
edict_t *NeoTFPlayerView(edict_t *pEntity)
{
	edict_t *pView;
	if(CVAR_GET_FLOAT("ntf_old_remotes"))
	{
		pView = UTIL_GetEntityByOwner(pEntity, 0, "ntf_remote");
		if(pView) return pView;
	}
	else
	{
		pView = UTIL_GetEntityByOwner(pEntity, 0, "ntf_reconremote");
		if(pView)
		{
			if(pView->v.iuser2) pView = NULL;
			if(pView) return pView;
		}
	}

	pView = UTIL_GetEntityByOwner(pEntity, 0, "ntf_admincam");
	if(!pView)
	{
		int idx = ENTINDEX(pEntity);
		if(EntInfo[idx].SGCamFlags)
			pView = INDEXENT(EntInfo[idx].SelectedSG);
		if(!pView)
		{
			if(EntBool[idx].SnarkCamOn)
				pView = UTIL_GetEntityByOwner(pEntity, 2, "ntf_squeak");
			if(!pView)
			{
				pView = UTIL_GetEntityByOwner(pEntity, 0, "ntf_elvis");
				if(!pView)
				{
					pView = UTIL_GetEntityByOwner(pEntity, 0, "massive_anal_enlargement");
					if(!pView) return pEntity;
				}
			}
		}
	}
	return pView;
}

// NTF_SetPlayerVars @ 00117470 -- the "ntf_impulse <var> <value>" per-player settings handler.
void NTF_SetPlayerVars(edict_t *pEntity)
{
	if(!NeoTFIsPlayer(pEntity))
		return;
	int v1 = ENTINDEX(pEntity) - 1;
	char s[256];
	s[0] = 0;

	const char *arg1 = CMD_ARGV(1);
	if(!strcmp(arg1, "help"))
	{
		sprintf(s, "Usage: ntf_impulse <cvar name> <setting>,\n Input \"help\" as <setting> to display cvar options.\n");
		NeoTFNoSpamTalkEntity(pEntity, s);
		return;
	}
	if(!strcmp(arg1, "list"))
	{
		if(EntTimes[ENTINDEX(pEntity)].NextTalk <= gpGlobals->time)
		{
			NTF_PrintConEntity(pEntity, "Player VAR List: <name> | <setting type>\n");
			NTF_PrintConEntity(pEntity, "landminetype | interger \n");
			NTF_PrintConEntity(pEntity, "medscanoff | boolean>\n");
			NTF_PrintConEntity(pEntity, "medscandelay | float \n");
			NTF_PrintConEntity(pEntity, "radarmode | bitmask\n");
			NTF_PrintConEntity(pEntity, "hudprintfix | boolean\n");
			NTF_PrintConEntity(pEntity, "nohudhelp | boolean\n");
			EntTimes[ENTINDEX(pEntity)].NextTalk = gpGlobals->time + 1.0;
		}
		return;
	}

	if(!strcmp(arg1, "landminetype"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"landminetype\" = %d.\n", PlayerVar[v1].landminetype);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() != 3) return;
		const char *arg2 = CMD_ARGV(2);
		if(!strcmp(arg2, "help"))
		{
			sprintf(s, "Land Mine settings:  0=NORMAL, 1=STICKY+USE, 2=STICKY-ONLY .\n");
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(UTIL_IsInputNumber(arg2))
		{
			int v = (int)NTF_SetInputLimits((float)atoi(arg2), 0.0, 2.0);
			if(PlayerVar[v1].landminetype != v)
			{
				PlayerVar[v1].landminetype = v;
				sprintf(s, "Setting \"landminetype\" to %d.\n", v);
				NeoTFNoSpamTalkEntity(pEntity, s);
			}
		}
	}
	else if(!strcmp(arg1, "medscanoff"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"medscanoff\" = %d.\n", PlayerVar[v1].medscanoff);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() != 3) return;
		const char *arg2 = CMD_ARGV(2);
		if(!strcmp(arg2, "help"))
		{
			sprintf(s, "Med Scanner settings:  0 = ENABLED, 1 = DISABLED.\n");
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(UTIL_IsInputNumber(arg2))
		{
			int v = (int)NTF_SetInputLimits((float)atoi(arg2), 0.0, 1.0);
			if(PlayerVar[v1].medscanoff != v)
			{
				PlayerVar[v1].medscanoff = v;
				sprintf(s, "Setting \"medscanoff\" to %d.\n", v);
				NeoTFNoSpamTalkEntity(pEntity, s);
			}
		}
	}
	else if(!strcmp(arg1, "medscandelay"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"medscandelay\" = %0.2f.\n", PlayerVar[v1].medscandelay);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() != 3) return;
		const char *arg2 = CMD_ARGV(2);
		if(!strcmp(arg2, "help"))
		{
			sprintf(s, "Settings: 1.0 to 10.0 second min/max scan delay.\n");
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(UTIL_IsInputNumber(arg2))
		{
			float v = NTF_SetInputLimits((float)atof(arg2), 1.0, 10.0);
			if(PlayerVar[v1].medscandelay != v)
			{
				PlayerVar[v1].medscandelay = v;
				sprintf(s, "Setting \"medscandelay\" to %0.2f.\n", (double)v);
				NeoTFNoSpamTalkEntity(pEntity, s);
			}
		}
	}
	else if(!strcmp(arg1, "radarmode"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"radarmode\" = %d.\n", PlayerVar[v1].radarmode);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() != 3) return;
		const char *arg2 = CMD_ARGV(2);
		if(!strcmp(arg2, "help"))
		{
			sprintf(s, "Radar Modes:  0 = SCAN ALL, 1 = SCAN PLAYER,\n 2 = SCAN TFCMECH, 4 = SCAN NEOTFMECH.\n");
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(UTIL_IsInputNumber(arg2))
		{
			int v = (int)NTF_SetInputLimits((float)atoi(arg2), 0.0, 7.0);
			if(PlayerVar[v1].radarmode != v)
			{
				PlayerVar[v1].radarmode = v;
				sprintf(s, "Setting \"radarmode\" to %d.\n", v);
				NeoTFNoSpamTalkEntity(pEntity, s);
			}
		}
	}
	else if(!strcmp(arg1, "hudprintfix"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"hudprintfix\" = %d.\n", PlayerVar[v1].hudprintfix);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() != 3) return;
		const char *arg2 = CMD_ARGV(2);
		if(!strcmp(arg2, "help"))
		{
			sprintf(s, "Hud Print settings:  0 = OFF, 1 = PRINT TALK.\n");
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(UTIL_IsInputNumber(arg2))
		{
			int v = (int)NTF_SetInputLimits((float)atoi(arg2), 0.0, 1.0);
			if(PlayerVar[v1].hudprintfix != v)
			{
				PlayerVar[v1].hudprintfix = v;
				sprintf(s, "Setting \"hudprintfix\" to %d.\n", v);
				NeoTFNoSpamTalkEntity(pEntity, s);
			}
		}
	}
	else if(!strcmp(arg1, "nohudhelp"))
	{
		if(CMD_ARGC() == 2)
		{
			sprintf(s, "\"nohudhelp\" = %d.\n", PlayerVar[v1].nohudhelp);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}
		if(CMD_ARGC() == 3)
		{
			const char *arg2 = CMD_ARGV(2);
			if(!strcmp(arg2, "help"))
			{
				sprintf(s, "Hud Help Msg settings:  0 = RECEIVE, 1 = IGNORE.\n");
				NeoTFNoSpamTalkEntity(pEntity, s);
				return;
			}
			if(UTIL_IsInputNumber(arg2))
			{
				int v = (int)NTF_SetInputLimits((float)atoi(arg2), 0.0, 1.0);
				if(PlayerVar[v1].nohudhelp != v)
				{
					PlayerVar[v1].nohudhelp = v;
					sprintf(s, "Setting \"nohudhelp\" to %d.\n", v);
					NeoTFNoSpamTalkEntity(pEntity, s);
				}
			}
		}
	}
}

// byte_3404E0 @0x3404E0 -- per-player 546-byte status-bar text buffer.
static char g_StatusBarText[NTF_MAX_ENTS][546];

// NeoTFSendStatusBarText @ 0010f42c -- push status-bar text to a player (mode 0/1/2 by class/flag).
void NeoTFSendStatusBarText(edict_t *pEntity, char *pszText, int a3, int a4)
{
	int idx = ENTINDEX(pEntity);
	if(NeoTFIsPlayerBot(pEntity))
	{
		EntTimes[idx].StatusBarB = 1000000000.0;
	}
	else
	{
		if(CVAR_GET_FLOAT("ntf_feature_devmode") > 2.0)
			UTIL_LogPrintf("[NEOTF] Sending StatusBar text to <%s> #%d: '%s'\n",
			               STRING(pEntity->v.netname), a4, pszText);
		strncpy(g_StatusBarText[idx], pszText, 127);
		int cls = pEntity->v.playerclass;
		int mode = a4;
		if(cls == 9) mode = 2;   // engineer always mode 2
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusText, NULL, pEntity);
		if(mode == 2)
		{
			WRITE_BYTE(2);
			EntTimes[idx].StatusBarB = gpGlobals->time;
		}
		else
		{
			if((cls != 8 || mode == 1) && mode)
				WRITE_BYTE(1);
			else
				WRITE_BYTE(0);
			EntTimes[idx].StatusBarB = 1000000000.0;
		}
		WRITE_STRING(pszText);
		MESSAGE_END();
		if(a3)
		{
			((unsigned char *)&EntInfo[idx].MGFlags)[1] = 1;
			EntTimes[idx].LastStatusBar = (float)a3 + gpGlobals->time;
			return;
		}
	}
	((unsigned char *)&EntInfo[idx].MGFlags)[1] = 0;
}

// ===== help subsystem (ntf_help), reversed from NeoTF_i486.so 1.9 =====

// ntfHelpFiles @0x6cf4c0 -- 18 "name.txt,checksum" entries, 80 bytes each.
static char ntfHelpFiles[18][80];
// ntfHelpCache @0x6c8440 -- 18 files x 20 lines x 80 bytes.
static char ntfHelpCache[18][20][80];

// NeoTFDisplayHelp @000b9364 -- show a cached help file to a player (MOTD/ClientPrint) or console.
void NeoTFDisplayHelp(edict_t *pEntity, int iFile)
{
	int iType = (int)CVAR_GET_FLOAT("ntf_helptype");
	if(pEntity)
	{
		char tmp[80], s[128];
		strncpy(tmp, ntfHelpFiles[iFile], 79);
		tmp[79] = 0;
		char *pName = strtok(tmp, ".");
		sprintf(s, "ntf_help_system_%s", pName ? pName : "");
		NeoTFLogCommand(pEntity, s);
	}
	char header[128];
	sprintf(header, "NeoTF Version %s - Help System\n\n", "1.9.0");

	if(pEntity)
	{
		if(iType == 0 || iType > 1)
		{
			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdMOTD, NULL, pEntity);
				WRITE_BYTE(0);
				WRITE_STRING(header);
			MESSAGE_END();
			if(ntfHelpCache[iFile][0][0])
			{
				int line = 0;
				do
				{
					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdMOTD, NULL, pEntity);
						WRITE_BYTE(0);
						WRITE_STRING(ntfHelpCache[iFile][line]);
					MESSAGE_END();
					++line;
				}
				while(line <= 19 && ntfHelpCache[iFile][line][0]);
			}
			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdMOTD, NULL, pEntity);
				WRITE_BYTE(1);
				WRITE_STRING("\n");
			MESSAGE_END();
			NeoTFReloadMOTD(pEntity);
		}
		if(iType > 0)
		{
			ClientPrint(pEntity, 2, header);
			if(ntfHelpCache[iFile][0][0])
			{
				int line = 0;
				do
				{
					ClientPrint(pEntity, 2, ntfHelpCache[iFile][line]);
					++line;
				}
				while(line <= 19 && ntfHelpCache[iFile][line][0]);
			}
		}
	}
	else
	{
		if(ntfHelpCache[iFile][0][0])
		{
			int line = 0;
			do
			{
				UTIL_LogPrintf(ntfHelpCache[iFile][line]);
				++line;
			}
			while(line <= 19 && ntfHelpCache[iFile][line][0]);
		}
	}
}

// NeoTFLoadHelp @000b9654 -- load the 18 help files, checksum them, cache 20 lines each.
void NeoTFLoadHelp(void)
{
	memset(ntfHelpCache, 0, sizeof(ntfHelpCache));
	memset(ntfHelpFiles, 0, sizeof(ntfHelpFiles));
	strcpy(ntfHelpFiles[0],  "menu.txt,65");
	strcpy(ntfHelpFiles[1],  "general.txt,85");
	strcpy(ntfHelpFiles[2],  "multigun.txt,116");
	strcpy(ntfHelpFiles[3],  "scout.txt,60");
	strcpy(ntfHelpFiles[4],  "sniper.txt,26");
	strcpy(ntfHelpFiles[5],  "soldier.txt,48");
	strcpy(ntfHelpFiles[6],  "demoman.txt,72");
	strcpy(ntfHelpFiles[7],  "medic.txt,78");
	strcpy(ntfHelpFiles[8],  "hwguy.txt,6");
	strcpy(ntfHelpFiles[9],  "pyro.txt,93");
	strcpy(ntfHelpFiles[10], "spy.txt,26");
	strcpy(ntfHelpFiles[11], "engineer.txt,20");
	strcpy(ntfHelpFiles[12], "server.txt,-1");
	strcpy(ntfHelpFiles[13], "newremote.txt,17");
	strcpy(ntfHelpFiles[14], "oldremote.txt,53");
	strcpy(ntfHelpFiles[15], "mortar.txt,36");
	strcpy(ntfHelpFiles[16], "entity.txt,97");
	strcpy(ntfHelpFiles[17], "playervars.txt,109");

	for(int f = 0; f <= 17; ++f)
	{
		char *pName = strtok(ntfHelpFiles[f], ",");
		char *pCS = strtok(NULL, ",");
		int iExpected = pCS ? atoi(pCS) : -1;

		char path[80];
		sprintf(path, "%s%s", "tfc/addons/NeoTF/help/", pName);
		FILE *fp = fopen(path, "r");
		if(fp)
		{
			int lineCount = 0;
			int byteCount = 0;
			int checksum = 34;
			bool skipFirst = (strcmp(pName, "server.txt") != 0);
			char src[80];
			while(fgets(src, (int)sizeof(src), fp))
			{
				if(!skipFirst)
					byteCount += (int)strlen(src);
				if(byteCount > 1023)
				{
					UTIL_LogPrintf("[NEOTF] Help files are limited to %d bytes.\n", 1024);
					UTIL_LogPrintf("[NEOTF] Only loaded part of file '%s'.\n", pName);
					break;
				}
				if(lineCount == 20)
				{
					UTIL_LogPrintf("[NEOTF] Help files are limited to %d lines.\n", 20);
					UTIL_LogPrintf("[NEOTF] Only loaded part of file '%s'.\n", pName);
					break;
				}
				int len = (int)strlen(src);
				for(int i = 0; i < len; ++i)
					checksum ^= src[i];
				if(skipFirst)
					skipFirst = false;
				else
					strcpy(ntfHelpCache[f][lineCount++], src);
			}
			fclose(fp);

			if(CVAR_GET_FLOAT("ntf_feature_devmode") > 0.0)
				UTIL_LogPrintf("[NEOTF] Loaded %d lines / %d bytes from file: %s\n", lineCount, byteCount, path);
			if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
			{
				NeoTFDisplayHelp(NULL, f);
				UTIL_LogPrintf("--------------------------------------------\n");
			}
			if(iExpected != checksum && iExpected != -1)
			{
				UTIL_LogPrintf("[NEOTF] ERROR: Help file <%s> is corrupted!\n", path);
				UTIL_LogPrintf("[NEOTF] ERROR: Refusing to load file - please reinstall this file!\n");
				snprintf(ntfHelpCache[f][0], 80, "Help file %s is corrupted!\n", path);
				snprintf(ntfHelpCache[f][1], 80, "Please inform the server administrator.\n");
				ntfHelpCache[f][2][0] = 0;
			}
		}
		else
		{
			UTIL_LogPrintf("[NEOTF] Unable to open help file: %s\n", path);
			snprintf(ntfHelpCache[f][0], 80, "Help file %s is missing!\n", path);
			snprintf(ntfHelpCache[f][1], 80, "Please inform the server administrator.\n");
		}
	}
}

// NeoTFReload @00100090 -- reload areas, auth list, welcome/help/message data.
void NeoTFReload(void)
{
	UTIL_LogPrintf("[NEOTF] Reloading data...\n");
	AreaDefInit();
	AreaDefLoad(0);
	NeoTFReadAuthList();
	NeoTFReadWelcomeMsg();
	NeoTFLoadHelp();
	NeoTFReadMsg();
}

// NTF_KillPlayer @ 000c5b74 -- kill a live, damageable, non-godmode player via a
// hidden tf_gl_grenade whose dmg (health+10) finishes them off on the next touch.
void NTF_KillPlayer(edict_t *pVictim, edict_t *pAttacker, const char *pszWeapon)
{
	if(!NeoTFIsPlayer(pVictim) || pVictim->v.health < 1.0
	   || (pVictim->v.deadflag && !NeoTFIsFeignedSpy(pVictim)))
		return;
	if(NeoTFIsInvulnerable(pVictim))
		return;
	if(pVictim->v.flags & FL_GODMODE)
		return;
	if(pVictim->v.takedamage == 0)
		return;

	edict_t *pInflictor = pAttacker ? pAttacker : pVictim;
	if(!pInflictor || !OFFSET(pInflictor) || pInflictor->free)
		pInflictor = INDEXENT(0);
	const char *pszDeath = pszWeapon ? pszWeapon : "worldspawn";

	edict_t *pHurt = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	DispatchSpawn(pHurt);
	pHurt->v.dmg = pVictim->v.health + 10.0;

	float flViewOfs = 36.0;
	if(pVictim->v.flags & FL_DUCKING)
		flViewOfs = 0.0;
	else if(NeoTFIsFeignedSpy(pVictim))
		flViewOfs = -32.0;

	if(pVictim->v.armorvalue > 0.0)
		pVictim->v.armorvalue = 0.0;

	pHurt->v.origin = Vector(pVictim->v.origin.x, pVictim->v.origin.y, pVictim->v.origin.z + flViewOfs);
	pHurt->v.velocity = g_vecZero;
	pVictim->v.velocity = g_vecZero;
	pHurt->v.owner = pInflictor;
	pHurt->v.effects |= EF_NODRAW;
	pHurt->v.aiment = pVictim;
	pHurt->v.movetype = 12;   // binary literal (non-standard MOVETYPE)
	pHurt->v.nextthink = gpGlobals->time;
	pHurt->v.classname = MAKE_STRING(pszDeath);
}

extern int NTF_Classify(edict_t *pEntity);   // ntf_monsters.cpp
static int tracerCount = 0;   // tracerCount_1511 -- global tracer cadence counter

// UTIL_TraceBleed @ 00129208 -- scatter blood decals behind a hit, count/spread by damage.
void UTIL_TraceBleed(edict_t *pEntity, float flDamage, const Vector &vecDir, TraceResult *ptr, int bloodColor)
{
	int count;
	float spread;
	if(flDamage < 10.0)      { spread = 0.1f;        count = 1; }
	else if(flDamage < 25.0) { spread = 0.2f;        count = 2; }
	else                     { spread = 0.30000001f; count = 4; }

	for(int i = 0; i < count; ++i)
	{
		Vector vecTraceDir;
		vecTraceDir.x = -vecDir.x + RANDOM_FLOAT(-spread, spread);
		vecTraceDir.y = -vecDir.y + RANDOM_FLOAT(-spread, spread);
		vecTraceDir.z = -vecDir.z + RANDOM_FLOAT(-spread, spread);
		Vector vecEnd;
		vecEnd.x = -172.0f * vecTraceDir.x + ptr->vecEndPos.x;
		vecEnd.y = -172.0f * vecTraceDir.y + ptr->vecEndPos.y;
		vecEnd.z = -172.0f * vecTraceDir.z + ptr->vecEndPos.z;
		TraceResult tr;
		UTIL_TraceLine(ptr->vecEndPos, vecEnd, ignore_monsters, pEntity, &tr);
		if(tr.flFraction != 1.0)
			UTIL_BloodDecalTrace(&tr, bloodColor);
	}
}

// NTF_DmgTFCBuilding @ 000c5f3c -- 5-arg form: damage a building crediting an attacker/weapon.
void NTF_DmgTFCBuilding(edict_t *pEntity, float flDamage, int bGibs, edict_t *pAttacker, const char *pszWeapon)
{
	if(!pEntity || !OFFSET(pEntity) || pEntity->free)
		return;
	if(!pAttacker || pAttacker == pEntity)
	{
		NTF_DmgTFCBuilding(pEntity, flDamage, bGibs);
		return;
	}
	const char *cn = STRING(pEntity->v.classname);
	if(!FStrEq(cn,"building_sentrygun") && !FStrEq(cn,"building_sentrygun_base")
	   && !FStrEq(cn,"building_dispenser") && !FStrEq(cn,"building_teleporter"))
		return;
	const char *pszDeath = pszWeapon ? pszWeapon : "grenade";

	edict_t *pTarget = NULL;
	float flHealth = 0.0;
	switch(GetTFCBuildingType(pEntity))
	{
	case 1: case 3: case 4:
		pTarget = pEntity;
		flHealth = pEntity->v.health;
		break;
	case 2:
		pTarget = UTIL_GetSentryGunFromBase(pEntity);
		if(pTarget) flHealth = pEntity->v.health;
		break;
	default:
		break;
	}
	float flCap = 5.0;
	if(flHealth > 5.0) flCap = flHealth;
	if(pTarget)
	{
		if(flDamage < flCap)
		{
			pTarget->v.health -= flDamage;
		}
		else
		{
			edict_t *pHurt = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			DispatchSpawn(pHurt);
			pHurt->v.dmg = flDamage;
			pHurt->v.origin = VecBModelOrigin(pTarget);
			pHurt->v.velocity = g_vecZero;
			pHurt->v.owner = pAttacker;
			pHurt->v.effects |= EF_NODRAW;
			pHurt->v.nextthink = gpGlobals->time;
			pHurt->v.classname = MAKE_STRING(pszDeath);
			DispatchTouch(pHurt, pTarget);
		}
		if(bGibs)
			UTIL_ComputerGibs(VecBModelOrigin(pTarget), 352.0, 3, 10.0);
	}
}

// NTF_FireBullets @ 000c66b4 -- fire cShots bullets in a spread cone, applying NeoTF
// damage/IFF rules to players and buildings, with tracers, decals and impact sounds.
void NTF_FireBullets(edict_t *pEntity, int cShots, const Vector &vecSrc, const Vector &vecDirShooting,
                     const Vector &vecSpread, float flDistance, int iBulletType, int iTracerFreq,
                     int iDamage, edict_t *pAttacker, const char *pszWeapon)
{
	Vector vecUp    = gpGlobals->v_up;
	Vector vecRight = gpGlobals->v_right;
	int   iSndPitch = RANDOM_LONG(0, 15);
	float flSndVol  = RANDOM_FLOAT(0.5, 0.89999998);
	edict_t *pWorld = INDEXENT(0);
	edict_t *pInflictor = pAttacker ? pAttacker : pEntity;

	for(int i = 1; i <= cShots; ++i)
	{
		float x, y, z;
		do
		{
			x = RANDOM_FLOAT(-0.5, 0.5) + RANDOM_FLOAT(-0.5, 0.5);
			y = RANDOM_FLOAT(-0.5, 0.5) + RANDOM_FLOAT(-0.5, 0.5);
			z = x * x + y * y;
		}
		while(z > 1.0);

		float fx = x * vecSpread.x;
		float fy = y * vecSpread.y;
		Vector vecDir;
		vecDir.x = vecDirShooting.x + fx * vecUp.x + fy * vecRight.x;
		vecDir.y = vecDirShooting.y + fx * vecUp.y + fy * vecRight.y;
		vecDir.z = vecDirShooting.z + fx * vecUp.z + fy * vecRight.z;
		Vector vecEnd = vecSrc + vecDir * flDistance;

		TraceResult tr;
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(iTracerFreq)
		{
			bool bTracer = (tracerCount % iTracerFreq) == 0;
			++tracerCount;
			if(bTracer)
			{
				Vector vecTracerSrc;
				if(NeoTFIsPlayer(pEntity))
					vecTracerSrc = vecSrc + Vector(vecUp.x + vecUp.x, vecUp.y + vecUp.y, vecUp.z + vecUp.z - 4.0)
					             + vecRight * 16.0;
				else
					vecTracerSrc = vecSrc;

				if(iBulletType == 4)
				{
					if(NeoTFIsPlayer(pEntity))
						EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/shotgn2.wav", 1.0, 0.80000001, 0, 100);
					else
						UTIL_EmitAmbientSound(pWorld, pEntity->v.origin, "weapons/shotgn2.wav", 0.5, 0.80000001, 0, iSndPitch + 96);

					int iCol = (int)CVAR_GET_FLOAT("ntf_test_value1");
					Vector vecDelta = tr.vecEndPos - vecTracerSrc;
					float flLen = sqrt(vecDelta.x*vecDelta.x + vecDelta.y*vecDelta.y + vecDelta.z*vecDelta.z);
					float flWidth = flLen + flLen;
					if(flWidth > 2000.0) flWidth = 2000.0;
					if(flWidth < 16.0)   flWidth = 16.0;
					Vector vecN(0, 0, 1);
					if(flLen != 0.0)
						vecN = Vector(vecDelta.x/flLen, vecDelta.y/flLen, vecDelta.z/flLen);
					Vector vecEndT = vecN * flWidth;
					MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, vecTracerSrc);
						WRITE_BYTE(127);
						WRITE_COORD(vecTracerSrc.x);
						WRITE_COORD(vecTracerSrc.y);
						WRITE_COORD(vecTracerSrc.z);
						WRITE_COORD(vecEndT.x);
						WRITE_COORD(vecEndT.y);
						WRITE_COORD(vecEndT.z);
						WRITE_BYTE(1);
						WRITE_BYTE(iCol);
						WRITE_BYTE(flLen > 10.0 ? (int)(flLen / 10.0) : 1);
					MESSAGE_END();
				}
				else
				{
					MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, vecTracerSrc);
						WRITE_BYTE(6);
						WRITE_COORD(vecTracerSrc.x);
						WRITE_COORD(vecTracerSrc.y);
						WRITE_COORD(vecTracerSrc.z);
						WRITE_COORD(tr.vecEndPos.x);
						WRITE_COORD(tr.vecEndPos.y);
						WRITE_COORD(tr.vecEndPos.z);
					MESSAGE_END();
				}
			}
		}

		int iImpact = 0;
		if(tr.flFraction != 1.0)
		{
			if(iDamage && tr.pHit)
			{
				edict_t *pHit = tr.pHit;
				if(pHit->v.takedamage != 0)
				{
					if(NeoTFIsPlayer(pHit))
					{
						int iff = NeoTFGetIFF(pHit, pInflictor);
						if(iff == 1 && ENTINDEX(pHit) != ENTINDEX(pInflictor))
							return;   // teammate (not self)
						if(iff == 2)
							return;   // ally
						bool bBlood = RANDOM_LONG(0, 1) != 0;
						float dmg = NeoTFGetPlayerDamage(pHit, (float)iDamage, true, true, bBlood);
						if(dmg == -1.0)
						{
							NTF_KillPlayer(pHit, pInflictor, pszWeapon);
							return;
						}
						else if(dmg > 0.0)
						{
							pHit->v.dmg_inflictor = pEntity;
							Vector vd = vecDir;
							float dl = sqrt(vd.x*vd.x + vd.y*vd.y + vd.z*vd.z);
							Vector vn(0, 0, 1);
							if(dl != 0.0) vn = Vector(vd.x/dl, vd.y/dl, vd.z/dl);
							float kb = pHit->v.maxspeed * 0.125f;
							pHit->v.velocity = pHit->v.velocity + vn * kb;
							if(bBlood)
							{
								iImpact = 1;
								pHit->v.dmg_take = dmg;
								pHit->v.dmg_save = dmg;
								MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, ntfMsgIdDamage, NULL, pHit);
									WRITE_BYTE((int)pHit->v.dmg_save);
									WRITE_BYTE((int)pHit->v.dmg_take);
									WRITE_LONG(2);
									WRITE_COORD(-vecDir.x);
									WRITE_COORD(-vecDir.y);
									WRITE_COORD(-vecDir.z);
								MESSAGE_END();
								UTIL_TraceBleed(pHit, dmg, vecDir, &tr, 247);
								pHit->v.dmg_take = 0;
								pHit->v.dmg_save = 0;
							}
						}
					}
					else
					{
						const char *hcn = STRING(pHit->v.classname);
						if(FStrEq(hcn, "building_sentrygun") || FStrEq(hcn, "building_teleporter"))
						{
							if(pInflictor->v.team)
							{
								int sgTeam = NeoTFGetSGTeam(pHit);
								if(sgTeam != pInflictor->v.team && !NeoTFIsAlly(pHit, pInflictor))
									NTF_DmgTFCBuilding(pHit, (float)iDamage, 1, pInflictor, pszWeapon);
							}
							else
							{
								NTF_DmgTFCBuilding(pHit, (float)iDamage, 1);
							}
						}
						else
						{
							int cls = NTF_Classify(pHit);
							if(cls > 0 && cls <= 25)
							{
								if(pInflictor->v.team == 0
								   || (pHit->v.team != pInflictor->v.team && !NeoTFIsAlly(pHit, pInflictor)))
									pHit->v.health -= (float)iDamage;
							}
						}
					}
				}
			}
			else
			{
				DecalGunshot(&tr, iBulletType);
				iImpact = 2;
			}
		}

		UTIL_BubbleTrail(vecSrc, tr.vecEndPos, (int)(flDistance * tr.flFraction * 0.015625f));

		if(iImpact)
		{
			if(iImpact == 1)
			{
				int r = RANDOM_LONG(0, 3);
				if(r == 1)
					UTIL_EmitAmbientSound(pWorld, tr.vecEndPos, "weapons/bullet_hit1.wav", flSndVol, 0.80000001, 0, iSndPitch + 96);
				else if(r == 3)
					UTIL_EmitAmbientSound(pWorld, tr.vecEndPos, "weapons/bullet_hit2.wav", flSndVol, 0.80000001, 0, iSndPitch + 96);
			}
			bool bSparks = false;
			int r2 = RANDOM_LONG(0, 3);
			if(r2 == 1)
				UTIL_EmitAmbientSound(pWorld, tr.vecEndPos, "weapons/ric3.wav", flSndVol, 0.80000001, 0, iSndPitch + 96);
			else if(r2 == 2)
				bSparks = true;
			else if(r2 == 3)
			{
				UTIL_EmitAmbientSound(pWorld, tr.vecEndPos, "weapons/ric4.wav", flSndVol, 0.80000001, 0, iSndPitch + 96);
				bSparks = true;
			}
			if(bSparks)
				UTIL_Sparks(tr.vecEndPos);
		}
	}
}

// DecalGunshot @ 00129640 -- apply a random gunshot decal, but only to BSP/world surfaces.
void DecalGunshot(TraceResult *pTrace, int iBulletType)
{
	if(!UTIL_IsValidEntity(pTrace->pHit))
		return;
	edict_t *pHit = pTrace->pHit;
	if(pHit->v.solid == SOLID_BSP || pHit->v.movetype == MOVETYPE_PUSHSTEP)
		UTIL_GunshotDecalTrace(pTrace, RANDOM_LONG(0, 4));
}

// ===========================================================================
// 1.9 initialisation / registration layer, reversed from NeoTF_i486.so.
// The 1.1 tree inlined cvar registration into NeoTFGameDLLInit; 1.9 splits it
// into NeoTFStartupMessages / NeoTFRegisterCvars / NeoTFRegisterCommands /
// NeoTFRegisterUserMessages and drives features from NeoTFSetFeatures.
// ===========================================================================

int   ntfDidRegister = 0;            // 1 once user messages are registered
char  g_szMapWad[1024];              // worldspawn "wad" key (NeoTFDispatchKeyValue)
// info_tfdetect per-map ammo caps (0x602464..0x602480 in the binary)
int   g_iAmmoMedikit = 0,  g_iAmmoDetpack = 0;
int   g_iMaxAmmoMedikit = 0, g_iMaxAmmoDetpack = 0;
int   g_iMaxAmmoShells = 0, g_iMaxAmmoNails = 0;
int   g_iMaxAmmoRockets = 0, g_iMaxAmmoCells = 0;
bool  g_bMapIsTFCWad = false;        // wad list contains tfc.wad
cvar_t *g_psv_gravity = NULL;        // CVAR_GET_POINTER("sv_gravity")
float NextEntityCheck = 0;           // 0.1 s entity sweep gate
float NextMsgCheck    = 0;           // 300 s stored-message gate
int   g_sprNukeExplosion = 0;        // apachenuke TE_EXPLOSION sprite index (precache)

// The binary keeps these as consecutive .bss ints/floats in one block starting
// at 0x602474 (the same block whose first four entries are g_iTeamHunt).
float g_flNextGravityCheck   = 0;    // [266] trigger_gravity sweep, +600 s
float g_flConfigReloadTime   = 0;    // [267] ncf config exec time
float g_flBodyQueueDetectTime= 0;    // [268] bodyque detect time
float g_flNextBodyQueueFix   = 0;    // [269] bodyque bit fix, +60 s
float g_flNextSpeedballCheck = 0;    // [270] speedball colormap refresh
float g_flNextHudHelp        = 0;    // [271] hud help interval
int   g_iHudHelpIndex        = 0;    // [272] hud help rotation 0..4
int   g_iMaxMultiguns        = 0;    // [273] cached ntf_max_multiguns


// NeoTFStartupMessages @ 000ee810 -- five banner lines through UTIL_LogPrintf.
void NeoTFStartupMessages(void)
{
	char s[1024];
	memset(s, 0, sizeof(s));
	sprintf(&s[0],   "[NEOTF] Copyright (c) 2001-2004 NeoTF Development Team\n");
	sprintf(&s[128], "[NEOTF] Version: %s compiled on %s\n", "1.9.0", "Dec 27 2004");
	sprintf(&s[256], "[NEOTF] This product contains contributions from other sources.\n");
	sprintf(&s[384], "[NEOTF] Please read 'ntf_help.txt' file for a list of credits and contributors.\n");
	sprintf(&s[512], "[NEOTF] Visit %s for latest updates and information.\n", "http://www.planetneotf.com");
	int i = 0;
	while(s[128 * i])
	{
		UTIL_LogPrintf(&s[128 * i]);
		++i;
	}
}

// NeoTFRegisterCommands @ 000865c0 -- the 15 server console commands.
void NeoTFRegisterCommands(void)
{
	(*g_engfuncs.pfnAddServerCommand)("ntf_reload",        NeoTFReload);
	(*g_engfuncs.pfnAddServerCommand)("ntf_msg",           NeoTFMsgConsole);
	(*g_engfuncs.pfnAddServerCommand)("ntf_dumpmsg",       NeoTFDumpMsgConsole);
	(*g_engfuncs.pfnAddServerCommand)("ntf_deletemsg",     NeoTFDeleteMsgConsole);
	(*g_engfuncs.pfnAddServerCommand)("ntf_getmsg",        NeoTFGetMsgConsole);
	(*g_engfuncs.pfnAddServerCommand)("ntf_build",         NeoTFBuildTimeConsole);
	(*g_engfuncs.pfnAddServerCommand)("ntf_reload_config", NTF_SVReloadConfig);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_teamlist",    NTF_SVConTeamList);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_exec",        NTF_SVConExecPlayer);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_execall",     NTF_SVConExecAll);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_execteam",    NTF_SVConExecTeam);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_create",      NTF_SVConCreate);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_removeent",   NTF_SVConRemoveEnt);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_csay",        NTF_SVConCsay);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_command",     NTF_SVConCommand);
}

// NeoTFRegisterUserMessages @ 00088a28 -- once per run, guarded by ntfDidRegister.
void NeoTFRegisterUserMessages(void)
{
	if(ntfDidRegister)
		return;
	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Registering user messages...\n");
	ntfMsgIdConcuss     = REG_USER_MSG("Concuss", 1);
	ntfMsgIdDeathMsg    = REG_USER_MSG("DeathMsg", -1);
	ntfMsgIdStatusIcon  = REG_USER_MSG("StatusIcon", -1);
	ntfMsgIdItemPickup  = REG_USER_MSG("ItemPickup", -1);
	ntfMsgIdDamage      = REG_USER_MSG("Damage", 12);
	ntfMsgIdMOTD        = REG_USER_MSG("MOTD", -1);
	ntfMsgIdStatusText  = REG_USER_MSG("StatusText", -1);
	ntfMsgIdStatusVal   = REG_USER_MSG("StatusValue", 3);
	ntfMsgIdSecAmmoVal  = REG_USER_MSG("SecAmmoVal", 2);
	ntfMsgIdAmmoX       = REG_USER_MSG("AmmoX", 2);
	ntfMsgIdTextMsg     = REG_USER_MSG("TextMsg", -1);
	ntfMsgIdAmmoPickup  = REG_USER_MSG("AmmoPickup", 2);
	ntfMsgIdShowMenu    = REG_USER_MSG("ShowMenu", -1);
	ntfMsgIdCurWeapon   = REG_USER_MSG("CurWeapon", 3);
	ntfMsgIdWeaponList  = REG_USER_MSG("WeaponList", -1);
	ntfMsgIdHideWeapon  = REG_USER_MSG("HideWeapon", 1);
	ntfMsgIdTeamNames   = REG_USER_MSG("TeamNames", -1);
	ntfMsgIdHudText     = REG_USER_MSG("HudText", -1);
	ntfMsgIdServerName  = REG_USER_MSG("ServerName", -1);
	ntfMsgIdHudTextPro  = REG_USER_MSG("HudTextPro", -1);
	ntfMsgIdSecAmmoIcon = REG_USER_MSG("SecAmmoIcon", -1);
	ntfDidRegister = 1;
}

// NeoTFSetFeatures @ 0008670c -- rebuild both feature bitmasks from cvars.
// Rebuilt every 10 s by NeoTFStartFrame; map-change-only bits are re-OR'd
// afterwards by NeoTFSetFeaturesAtMapChange.
void NeoTFSetFeatures(void)
{
	Features = FEAT_NONE;
	if(CVAR_GET_FLOAT("ntf_feature_flare"))          Features |= FEAT_FLARE;
	if(CVAR_GET_FLOAT("ntf_feature_spychat"))        Features |= FEAT_SPYCHAT;
	if(CVAR_GET_FLOAT("ntf_feature_radar"))          Features |= FEAT_RADAR;
	if(CVAR_GET_FLOAT("ntf_feature_flashgren"))      Features |= FEAT_FLASHGREN;
	if(CVAR_GET_FLOAT("ntf_feature_noplayerscores")) Features |= FEAT_NOPLAYERSCORES;
	if(CVAR_GET_FLOAT("ntf_feature_sgcamera"))       Features |= FEAT_SGCAMERA;
	if(CVAR_GET_FLOAT("ntf_feature_laserrocket"))    Features |= FEAT_LASERROCKET;
	if(CVAR_GET_FLOAT("ntf_feature_aquaspy"))        Features |= FEAT_AQUASPY;
	if(CVAR_GET_FLOAT("ntf_feature_antimissile"))    Features |= FEAT_ANTIMISSILE;
	if(CVAR_GET_FLOAT("ntf_feature_devmode"))        Features |= FEAT_DEVMODE;
	if(CVAR_GET_FLOAT("ntf_feature_multigun"))       Features |= FEAT_MULTIGUN;
	if(CVAR_GET_FLOAT("ntf_feature_location"))       Features |= FEAT_LOCATION;
	if(CVAR_GET_FLOAT("ntf_feature_meddisp"))        Features |= FEAT_MEDDISP;
	if(CVAR_GET_FLOAT("ntf_feature_airstrike"))      Features |= FEAT_AIRSTRIKE;
	if(CVAR_GET_FLOAT("ntf_feature_share_spy"))      Features |= FEAT_SHARE_SPY;
	if(CVAR_GET_FLOAT("ntf_feature_share_hwguy"))    Features |= FEAT_SHARE_HWGUY;
	if(CVAR_GET_FLOAT("ntf_feature_funkytrails"))    Features |= FEAT_FUNKYTRAILS;
	if(CVAR_GET_FLOAT("ntf_feature_exclusive"))      Features |= FEAT_EXCLUSIVE;
	if(CVAR_GET_FLOAT("ntf_feature_landmine"))       Features |= FEAT_LANDMINE;
	if(CVAR_GET_FLOAT("ntf_feature_antigren"))       Features |= FEAT_ANTIGREN;
	if(CVAR_GET_FLOAT("ntf_feature_undisguise"))     Features |= FEAT_UNDISGUISE;
	if(CVAR_GET_FLOAT("ntf_feature_sensormines"))    Features |= FEAT_SENSORMINES;
	if(CVAR_GET_FLOAT("ntf_feature_jetpack"))        Features |= FEAT_JETPACK;
	if(CVAR_GET_FLOAT("ntf_feature_teledisk"))       Features |= FEAT_TELEDISK;
	if(CVAR_GET_FLOAT("ntf_feature_freezethrower"))  Features |= FEAT_FREEZETHROWER;
	if(CVAR_GET_FLOAT("ntf_feature_statusbar"))      Features |= FEAT_STATUSBAR;
	if(CVAR_GET_FLOAT("ntf_feature_shadowring"))     Features |= FEAT_SHADOWRING;
	if(CVAR_GET_FLOAT("ntf_feature_admin"))          Features |= FEAT_ADMIN;

	Features2 = 0;
	if(CVAR_GET_FLOAT("ntf_feature_samlauncher"))    Features2 |= FEAT2_SAMLAUNCHER;
	if(CVAR_GET_FLOAT("ntf_feature_hoverboard"))     Features2 |= FEAT2_HOVERBOARD;
	if(CVAR_GET_FLOAT("ntf_feature_mortar"))         Features2 |= FEAT2_MORTAR;
	if(CVAR_GET_FLOAT("ntf_feature_admintools"))     Features2 |= FEAT2_ADMINTOOLS;
	if(CVAR_GET_FLOAT("ntf_feature_snarks"))         Features2 |= FEAT2_SNARKS;
	if(CVAR_GET_FLOAT("ntf_feature_saberdisc"))      Features2 |= FEAT2_SABERDISC;
	if(CVAR_GET_FLOAT("ntf_feature_beamladder"))     Features2 |= FEAT2_BEAMLADDER;
	if(CVAR_GET_FLOAT("ntf_feature_airpod"))         Features2 |= FEAT2_AIRPOD;
	if(CVAR_GET_FLOAT("ntf_feature_tripmine"))       Features2 |= FEAT2_TRIPMINE;
	if(CVAR_GET_FLOAT("ntf_feature_hudtarget"))      Features2 |= FEAT2_HUDTARGET;
	if(CVAR_GET_FLOAT("ntf_feature_powerup"))        Features2 |= FEAT2_POWERUP;
	if(CVAR_GET_FLOAT("ntf_feature_mappowerup"))     Features2 |= FEAT2_MAPPOWERUP;
	if(CVAR_GET_FLOAT("ntf_feature_mapweapon"))      Features2 |= FEAT2_MAPWEAPON;
}

// NeoTFSetFeaturesAtMapChange @ 00086fe4 -- the map-change-only bits.
// Called with the PREVIOUS masks: non-zero means carry the sticky bits over,
// zero means sample the cvars fresh (i.e. this is a real map change).
void NeoTFSetFeaturesAtMapChange(int iOldFeatures, int iOldFeatures2)
{
	if(iOldFeatures)
	{
		if(iOldFeatures & FEAT_CUSTOMMODELS) Features |= FEAT_CUSTOMMODELS;
		if(iOldFeatures & FEAT_GLYPHS)       Features |= FEAT_GLYPHS;
		if(iOldFeatures & FEAT_DISABLED)     Features |= FEAT_DISABLED;
	}
	else
	{
		if(CVAR_GET_FLOAT("ntf_feature_glyphs"))       Features |= FEAT_GLYPHS;
		if(CVAR_GET_FLOAT("ntf_feature_custommodels")) Features |= FEAT_CUSTOMMODELS;
		if(CVAR_GET_FLOAT("ntf_disabled"))             Features |= FEAT_DISABLED;
	}

	if(iOldFeatures2)
	{
		if(iOldFeatures2 & FEAT2_LLAMASOUNDS) Features2 |= FEAT2_LLAMASOUNDS;
		if(iOldFeatures2 & FEAT2_DEVTEST)     Features2 |= FEAT2_DEVTEST;
		if(iOldFeatures2 & FEAT2_TOGGLEMENU)  Features2 |= FEAT2_TOGGLEMENU;
		if(iOldFeatures2 & FEAT2_TENTACLE)    Features2 |= FEAT2_TENTACLE;
		if(iOldFeatures2 & FEAT2_BARNACLE)    Features2 |= FEAT2_BARNACLE;
		if(iOldFeatures2 & FEAT2_XENTREE)     Features2 |= FEAT2_XENTREE;
	}
	else
	{
		if(CVAR_GET_FLOAT("ntf_llamasounds"))        Features2 |= FEAT2_LLAMASOUNDS;
		if(CVAR_GET_FLOAT("ntf_feature_devtest"))    Features2 |= FEAT2_DEVTEST;
		if(CVAR_GET_FLOAT("ntf_feature_togglemenu")) Features2 |= FEAT2_TOGGLEMENU;
		if(CVAR_GET_FLOAT("ntf_feature_tentacle"))   Features2 |= FEAT2_TENTACLE;
		if(CVAR_GET_FLOAT("ntf_feature_barnacle"))   Features2 |= FEAT2_BARNACLE;
		if(CVAR_GET_FLOAT("ntf_feature_xentree"))    Features2 |= FEAT2_XENTREE;
	}
}

// Console wrappers @ 000896c4 / 00089c00 / 00089b38 / 00089de0 -- console form
// of the stored-message commands (NULL player == server console).
void NeoTFMsgConsole(void)       { NeoTFMsg(NULL); }
void NeoTFDumpMsgConsole(void)   { NeoTFDumpMsg(NULL); }
void NeoTFGetMsgConsole(void)    { NeoTFGetMsg(NULL); }
void NeoTFDeleteMsgConsole(void) { NeoTFDeleteMsg(NULL, 0); }

// NTF_SVReloadConfig @ 0007988c -- schedule the per-map ncf config exec.
void NTF_SVReloadConfig(void)
{
	if((int)CVAR_GET_FLOAT("ntf_feature_loadconfig") <= 0)
	{
		UTIL_LogPrintf("[NEOTF] ERROR: Can't reload ncf config file, feature NOT enabled.\n");
		UTIL_LogPrintf("[NEOTF] Set \"ntf_feature_loadconfig\" to \"1\" to enable.\n");
		return;
	}
	g_flConfigReloadTime = gpGlobals->time + 2.0;
	UTIL_LogPrintf("[NEOTF] Reloading ncf config file for this map in 2.0 seconds.\n");
}

// NTF_SVExecConfigFile @ 00079904 -- exec tfc/maps/neotf/<map>_ncf.cfg.
// loadconfig==2 additionally creates the directory and the file if absent.
void NTF_SVExecConfigFile(void)
{
	int iMode = (int)CVAR_GET_FLOAT("ntf_feature_loadconfig");
	if(iMode <= 0)
		return;

	char s[256], dest[256], cmd[3840];
	sprintf(s, "tfc/maps/neotf/%s_ncf.cfg", STRING(gpGlobals->mapname));

	FILE *fp;
	if(iMode == 1)
	{
		fp = fopen(s, "rt");
	}
	else
	{
		(*g_engfuncs.pfnGetGameDir)(dest);
		strcat(dest, "/maps/neotf");
		_mkdir(dest);   // <direct.h>
		fp = fopen(s, "a+t");
	}

	if(!fp)
	{
		UTIL_LogPrintf("[NEOTF] Unable to open %s.\n", s);
		UTIL_LogPrintf("[NEOTF] Set \"ntf_feature_loadconfig\" to \"2\" to\n");
		UTIL_LogPrintf("[NEOTF] auto-generate config files for each map.\n");
		return;
	}

	// One token is enough to call the file non-blank.
	int iTokens = 0;
	if(fscanf(fp, "%s", dest) != -1)
		iTokens = 1;

	if(iTokens)
	{
		snprintf(cmd, 0x12B, "exec /maps/neotf/%s_ncf.cfg\n", STRING(gpGlobals->mapname));
		SERVER_COMMAND(cmd);
		UTIL_LogPrintf("[NEOTF] Executing config file: \"%s\".\n", s);
	}
	else
	{
		UTIL_LogPrintf("[NEOTF] Skipping blank config file: \"%s\".\n", s);
	}
	fclose(fp);
}

// NTF_GetBodyQueueHead @ 0012e60c -- first valid "bodyque" edict, else NULL.
edict_t *NTF_GetBodyQueueHead(void)
{
	CBaseEntity *pFind = NULL;
	edict_t *pHead = NULL;
	do
	{
		pFind = UTIL_FindEntityByClassname(pFind, "bodyque");
		if(!pFind) break;
		edict_t *pE = pFind->pev->pContainingEntity;
		if(!pE || !OFFSET(pE)) break;
		pHead = pE;
	}
	while(!pHead);
	return pHead;
}

// NTF_BodyQueueFix @ 0012e67c -- clear FL_FLY/FL_CONVEYOR/FL_CLIENT bits the
// engine leaves on bodyque entities. Returns how many were fixed.
int NTF_BodyQueueFix(void)
{
	CBaseEntity *pFind = NULL;
	int iFixed = 0;
	while(1)
	{
		pFind = UTIL_FindEntityByClassname(pFind, "bodyque");
		if(!pFind) break;
		edict_t *pE = pFind->pev->pContainingEntity;
		if(!pE || !OFFSET(pE)) break;

		int flags = pFind->pev->flags;
		int bad = 0;
		if(flags & 1) bad  = 1;
		if(flags & 4) bad |= 4;
		if(flags & 8) bad |= 8;
		if(bad)
		{
			pFind->pev->flags = flags & ~bad;
			char s[128];
			sprintf(s, "Bodyque index %d: Clearing bits: %d.\n", ENTINDEX(pE), bad);
			UTIL_LogPrintf(s);
			++iFixed;
		}
	}
	return iFixed;
}

// NTF_HudHelpMsgAll @ 00118e50 -- rotating help hint to every classed player
// who has not set the "nohudhelp" player var.
void NTF_HudHelpMsgAll(const char *pszText, int iChannel)
{
	hudtextparms_t tp;
	memset(&tp, 0, sizeof(tp));
	tp.x = 0.050000001f;
	tp.y = 0.15000001f;
	tp.effect = 1;
	tp.r1 = 0;   tp.g1 = 255; tp.b1 = 0;   tp.a1 = 50;
	tp.r2 = 255; tp.g2 = 255; tp.b2 = 255; tp.a2 = 50;
	tp.fadeinTime  = 0.15000001f;
	tp.fadeoutTime = 0.15000001f;
	tp.holdTime    = 4.0;
	tp.fxTime      = 0;
	tp.channel     = iChannel;

	for(int i = 1; i <= gpGlobals->maxClients; ++i)
	{
		edict_t *pClient = INDEXENT(i);
		if(!pClient) continue;
		if(!pClient->v.netname || !pClient->v.team || !pClient->v.playerclass) continue;
		if(NeoTFIsPlayerBot(pClient)) continue;
		if(PlayerVar[ENTINDEX(pClient) - 1].nohudhelp > 0) continue;

		NTF_PrintConEntity(pClient, (char *)pszText);
		CBaseEntity *pEnt = (CBaseEntity *)GET_PRIVATE(pClient);
		if(pEnt)
			UTIL_HudMessage(pEnt, tp, pszText);
	}
}

// NeoTFRegisterCvars @ 00085d94 -- all 125 cvars, in binary order.
void NeoTFRegisterCvars(void)
{
	CVAR_REGISTER(&ntf_logengmsg);
	CVAR_REGISTER(&ntf_feature_spychat);
	CVAR_REGISTER(&ntf_feature_radar);
	CVAR_REGISTER(&ntf_feature_glyphs);
	CVAR_REGISTER(&ntf_feature_flashgren);
	CVAR_REGISTER(&ntf_feature_noplayerscores);
	CVAR_REGISTER(&ntf_feature_sgcamera);
	CVAR_REGISTER(&ntf_feature_laserrocket);
	CVAR_REGISTER(&ntf_feature_aquaspy);
	CVAR_REGISTER(&ntf_feature_antimissile);
	CVAR_REGISTER(&ntf_feature_devmode);
	CVAR_REGISTER(&ntf_feature_multigun);
	CVAR_REGISTER(&ntf_feature_flamegun);
	CVAR_REGISTER(&ntf_feature_teslacoil);
	CVAR_REGISTER(&ntf_feature_location);
	CVAR_REGISTER(&ntf_feature_meddisp);
	CVAR_REGISTER(&ntf_feature_airstrike);
	CVAR_REGISTER(&ntf_feature_grenlaunch);
	CVAR_REGISTER(&ntf_feature_rocklaunch);
	CVAR_REGISTER(&ntf_feature_lrlaunch);
	CVAR_REGISTER(&ntf_feature_share_spy);
	CVAR_REGISTER(&ntf_feature_share_hwguy);
	CVAR_REGISTER(&ntf_feature_funkytrails);
	CVAR_REGISTER(&ntf_feature_exclusive);
	CVAR_REGISTER(&ntf_feature_custommodels);
	CVAR_REGISTER(&ntf_feature_landmine);
	CVAR_REGISTER(&ntf_feature_antigren);
	CVAR_REGISTER(&ntf_feature_crowbarmg);
	CVAR_REGISTER(&ntf_flashgren_hurt_team);
	CVAR_REGISTER(&ntf_feature_undisguise);
	CVAR_REGISTER(&ntf_feature_sensormines);
	CVAR_REGISTER(&ntf_auth_default);
	CVAR_REGISTER(&ntf_max_remotes);
	CVAR_REGISTER(&ntf_max_multiguns);
	CVAR_REGISTER(&ntf_max_antimissile);
	CVAR_REGISTER(&ntf_max_landmines);
	CVAR_REGISTER(&ntf_max_sensormines);
	CVAR_REGISTER(&ntf_airstrike_interval);
	CVAR_REGISTER(&ntf_mg_armor);
	CVAR_REGISTER(&ntf_landmine_armor);
	CVAR_REGISTER(&ntf_cage_armor);
	CVAR_REGISTER(&ntf_antigren_armor);
	CVAR_REGISTER(&ntf_antimissile_armor);
	CVAR_REGISTER(&ntf_sensormine_armor);
	CVAR_REGISTER(&ntf_jetpack_armor);
	CVAR_REGISTER(&ntf_flashgren_ammo);
	CVAR_REGISTER(&ntf_ag_destroys_ng);
	CVAR_REGISTER(&ntf_ag_destroys_missile);
	CVAR_REGISTER(&ntf_ag_destroys_misc);
	CVAR_REGISTER(&ntf_old_remotes);
	CVAR_REGISTER(&ntf_apache_ammo);
	CVAR_REGISTER(&ntf_feature_jetpack);
	CVAR_REGISTER(&ntf_disable_nobuild);
	CVAR_REGISTER(&ntf_feature_tripmine);
	CVAR_REGISTER(&ntf_max_tripmines);
	CVAR_REGISTER(&ntf_tripmine_armor);
	CVAR_REGISTER(&ntf_capture_mg);
	CVAR_REGISTER(&ntf_feature_admin);
	CVAR_REGISTER(&ntf_version);
	CVAR_REGISTER(&ntf_max_cages);
	CVAR_REGISTER(&ntf_cage_recage);
	CVAR_REGISTER(&ntf_cage_torture1);
	CVAR_REGISTER(&ntf_cage_torture2);
	CVAR_REGISTER(&ntf_cage_torture3);
	CVAR_REGISTER(&ntf_cage_cmdkill);
	CVAR_REGISTER(&ntf_feature_teledisk);
	CVAR_REGISTER(&ntf_disk_malfunction);
	CVAR_REGISTER(&ntf_disk_telefrag);
	CVAR_REGISTER(&ntf_disk_charges);
	CVAR_REGISTER(&ntf_feature_statusbar);
	CVAR_REGISTER(&ntf_feature_freezethrower);
	CVAR_REGISTER(&ntf_max_cryogen);
	CVAR_REGISTER(&neotf);
	CVAR_REGISTER(&ntf_feature_shadowring);
	CVAR_REGISTER(&ntf_shadowring_time);
	CVAR_REGISTER(&ntf_shadowring_noflag);
	CVAR_REGISTER(&ntf_feature_bouncepad);
	CVAR_REGISTER(&ntf_bouncepad_armor);
	CVAR_REGISTER(&ntf_usebounce_armor);
	CVAR_REGISTER(&ntf_feature_displacer);
	CVAR_REGISTER(&ntf_feature_biocannon);
	CVAR_REGISTER(&ntf_feature_samlauncher);
	CVAR_REGISTER(&ntf_samlauncher_armor);
	CVAR_REGISTER(&ntf_feature_hoverboard);
	CVAR_REGISTER(&ntf_hoverboard_speed);
	CVAR_REGISTER(&ntf_hoverboard_armor);
	CVAR_REGISTER(&ntf_hoverboard_armordrain);
	CVAR_REGISTER(&ntf_feature_mortar);
	CVAR_REGISTER(&ntf_mortar_interval);
	CVAR_REGISTER(&ntf_mortar_armor);
	CVAR_REGISTER(&ntf_helptype);
	CVAR_REGISTER(&ntf_llamasounds);
	CVAR_REGISTER(&ntf_feature_togglemenu);
	CVAR_REGISTER(&ntf_feature_hudtarget);
	CVAR_REGISTER(&ntf_feature_admintools);
	CVAR_REGISTER(&ntf_feature_snarks);
	CVAR_REGISTER(&ntf_snark_armor);
	CVAR_REGISTER(&ntf_max_snarks);
	CVAR_REGISTER(&ntf_feature_saberdisc);
	CVAR_REGISTER(&ntf_saberdisc_charge);
	CVAR_REGISTER(&ntf_saberdisc_range);
	CVAR_REGISTER(&ntf_feature_beamladder);
	CVAR_REGISTER(&ntf_beamladder_autodisable);
	CVAR_REGISTER(&ntf_beamladder_armor);
	CVAR_REGISTER(&ntf_feature_voxtime);
	CVAR_REGISTER(&ntf_vox_interval);
	CVAR_REGISTER(&ntf_feature_airpod);
	CVAR_REGISTER(&ntf_airpod_armor);
	CVAR_REGISTER(&ntf_feature_powerup);
	CVAR_REGISTER(&ntf_nailgren_fix);
	CVAR_REGISTER(&ntf_hudtextpro_fix);
	CVAR_REGISTER(&ntf_feature_flare);
	CVAR_REGISTER(&ntf_feature_hlmp3);
	CVAR_REGISTER(&ntf_feature_tentacle);
	CVAR_REGISTER(&ntf_feature_barnacle);
	CVAR_REGISTER(&ntf_feature_mappowerup);
	CVAR_REGISTER(&ntf_feature_mapweapon);
	CVAR_REGISTER(&ntf_feature_xentree);
	CVAR_REGISTER(&ntf_feature_loadconfig);
	CVAR_REGISTER(&ntf_hudhelp_interval);
	CVAR_REGISTER(&ntf_test_value1);
	CVAR_REGISTER(&ntf_test_value2);
	CVAR_REGISTER(&ntf_test_value3);
	CVAR_REGISTER(&ntf_feature_devtest);
	CVAR_REGISTER(&ntf_disabled);	g_psv_gravity = CVAR_GET_POINTER("sv_gravity");
}

// ===========================================================================
// Per-map / per-player init leaves used by NeoTFDispatchSpawn and
// NeoTFClientPutInServer, reversed from NeoTF_i486.so.
// ===========================================================================

// WayPoint @0x1bca40 -- 32 x 80 bytes: the player "last known location" table
// (FoxBot-style). +0 vec3 origin, +12 name[64], +76 a trailing int.
struct waypoint_t
{
	float x, y, z;
	char  name[64];
	int   flags;
};
waypoint_t WayPoint[32];

// NeoTFSetTeamName @0010e5a4 -- team 0 seeds the defaults; teams 1..4 override
// the display name unless it is one of the stock #Team_* localisation tokens.
void NeoTFSetTeamName(char *pszName, unsigned int iTeam)
{
	if(iTeam > 4)
	{
		UTIL_LogPrintf("[NEOTF] Warning: Unknown Team ID %d (name '%s')\n", iTeam, pszName);
		return;
	}
	if(iTeam == 0)
	{
		strcpy(ntfTeamNames[0], "SPECTATOR");
		strcpy(ntfTeamNames[1], "Blue");
		strcpy(ntfTeamNames[2], "Red");
		strcpy(ntfTeamNames[3], "Yellow");
		strcpy(ntfTeamNames[4], "Green");
		ntfDidSetTeam = 0;
		return;
	}
	if(ntfDidSetTeam <= 3)
	{
		if(strcmp(pszName, "#Team_Blue") && strcmp(pszName, "#Team_Red")
		   && strcmp(pszName, "#Team_Yellow") && strcmp(pszName, "#Team_Green"))
		{
			strncpy(ntfTeamNames[iTeam], pszName, 64);
			ntfTeamNames[iTeam][63] = 0;
		}
		if(Features & FEAT_DEVMODE)
			UTIL_LogPrintf("[NEOTF] Team %d is '%s'\n", iTeam, pszName);
		++ntfDidSetTeam;
	}
}

// NTF_InitPlayerWaypoints @001171d4 -- reset all 32 waypoint slots to "unknown".
void NTF_InitPlayerWaypoints(void)
{
	for(int i = 0; i < 32; ++i)
	{
		WayPoint[i].x = 9999.0;
		WayPoint[i].y = 9999.0;
		WayPoint[i].z = 9999.0;
		strcpy(WayPoint[i].name, "unknown location");
		WayPoint[i].flags = 0;
	}
}

// NTF_InitPlayerWaypoints @00117244 -- one slot (by player index).
void NTF_InitPlayerWaypoints(edict_t *pEntity)
{
	int slot = ENTINDEX(pEntity) - 1;
	if(slot < 0 || slot > 31)
	{
		UTIL_LogPrintf(UTIL_VarArgs("DEBUG: INIT_WAYPOINT: Error locating Player index %d.\n", ENTINDEX(pEntity)));
		return;
	}
	WayPoint[slot].x = 9999.0;
	WayPoint[slot].y = 9999.0;
	WayPoint[slot].z = 9999.0;
	strcpy(WayPoint[slot].name, "unknown location");
	WayPoint[slot].flags = 0;
}

// NTF_InitPlayerVars @0011731c -- reset all 32 PlayerVar records (medscandelay 2.0).
void NTF_InitPlayerVars(void)
{
	for(int i = 0; i < 32; ++i)
	{
		PlayerVar[i].medscanoff   = 0;
		PlayerVar[i].medscandelay = 2.0;
		PlayerVar[i].radarmode    = 0;
		PlayerVar[i].reserved1    = 0;
		PlayerVar[i].reserved2    = 0;
		PlayerVar[i].reserved3    = 0;
		PlayerVar[i].hudprintfix  = 0;
		PlayerVar[i].landminetype = 0;
		PlayerVar[i].nohudhelp    = 0;
	}
}

// NTF_InitPlayerVars @0011739c -- one slot (by player index).
void NTF_InitPlayerVars(edict_t *pEntity)
{
	int slot = ENTINDEX(pEntity) - 1;
	if(slot < 0 || slot > 31)
	{
		UTIL_LogPrintf(UTIL_VarArgs("DEBUG: INIT_PLAYERVARS: Error locating Player index %d.\n", ENTINDEX(pEntity)));
		return;
	}
	PlayerVar[slot].medscanoff   = 0;
	PlayerVar[slot].medscandelay = 2.0;
	PlayerVar[slot].radarmode    = 0;
	PlayerVar[slot].reserved1    = 0;
	PlayerVar[slot].reserved2    = 0;
	PlayerVar[slot].reserved3    = 0;
	PlayerVar[slot].hudprintfix  = 0;
	PlayerVar[slot].landminetype = 0;
	PlayerVar[slot].nohudhelp    = 0;
}

// NeoTFPrecacheModels @ 00089df8 -- fills precached_models[] in this exact order.
void NeoTFPrecacheModels(void)
{
	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Precaching models...\n");

	precached_models[PMDL_LASERBEAM] = PRECACHE_MODEL("sprites/laserbeam.spr");
	precached_models[PMDL_LGTNING]   = PRECACHE_MODEL("sprites/lgtning.spr");
	precached_models[PMDL_SENTRY]    = PRECACHE_MODEL("models/sentry.mdl");
	if(Features & FEAT_CUSTOMMODELS)
	{
		precached_models[PMDL_MEDDISP]    = PRECACHE_MODEL("models/neotf/med-disp.mdl");
		precached_models[PMDL_TESLA]      = PRECACHE_MODEL("models/neotf/neo_tesla.mdl");
		precached_models[PMDL_ROCKLAUNCH] = PRECACHE_MODEL("models/neotf/neo_rocklaunch.mdl");
	}
	precached_models[PMDL_WHGUN]      = PRECACHE_MODEL("models/w_hgun.mdl");
	precached_models[PMDL_WCROWBAR]   = PRECACHE_MODEL("models/w_crowbar.mdl");
	precached_models[PMDL_GWAVE1]     = PRECACHE_MODEL("sprites/gwave1.spr");
	precached_models[PMDL_APACHE]     = PRECACHE_MODEL("models/neotf/neo_apache.mdl");
	precached_models[PMDL_OSPREY]     = PRECACHE_MODEL("models/neotf/neo_osprey.mdl");
	precached_models[PMDL_LANDMINE]   = PRECACHE_MODEL("models/neotf/neo_landmine.mdl");
	precached_models[PMDL_CAGE]       = PRECACHE_MODEL("models/neotf/neo_cage.mdl");
	precached_models[PMDL_GARG]       = PRECACHE_MODEL("models/garg.mdl");
	precached_models[PMDL_BLAST]      = PRECACHE_MODEL("sprites/blast.spr");
	precached_models[PMDL_XSPARK4]    = PRECACHE_MODEL("sprites/xspark4.spr");
	precached_models[PMDL_FLARE6]     = PRECACHE_MODEL("sprites/flare6.spr");
	precached_models[PMDL_XENOBEAM]   = PRECACHE_MODEL("sprites/xenobeam.spr");
	precached_models[PMDL_EXIT1]      = PRECACHE_MODEL("sprites/exit1.spr");
	precached_models[PMDL_HOVERBOARD] = PRECACHE_MODEL("models/neotf/neo_hoverboard.mdl");
	precached_models[PMDL_WSQUEAK]    = PRECACHE_MODEL("models/w_squeak.mdl");
	precached_models[PMDL_DISCHARD]   = PRECACHE_MODEL("models/neotf/disc_hard.mdl");
	precached_models[PMDL_GASBAG]     = PRECACHE_MODEL("models/gasbag.mdl");
	precached_models[PMDL_VTRIPMINE]  = PRECACHE_MODEL("models/v_tripmine.mdl");
	if(Features2 & FEAT2_TENTACLE)
		precached_models[PMDL_TENTACLE2] = PRECACHE_MODEL("models/tentacle2.mdl");
	if(Features2 & FEAT2_BARNACLE)
		precached_models[PMDL_BARNACLE]  = PRECACHE_MODEL("models/barnacle.mdl");
	if(Features2 & FEAT2_XENTREE)
		precached_models[PMDL_TREE]      = PRECACHE_MODEL("models/tree.mdl");

	// Port-side extension slots -- 1.9 precaches these outside this function,
	// but ported tree code SET_MODELs them / needs their index.
	precached_models[PMDL_BUBBLE]  = PRECACHE_MODEL("sprites/bubble.spr");
	precached_models[PMDL_PMEDKIT] = PRECACHE_MODEL("models/p_medkit.mdl");
	precached_models[PMDL_FTHROW]  = PRECACHE_MODEL("sprites/fthrow.spr");

	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Done precaching models\n");
}

// NeoTFPrecacheSounds @ 0008a0a4 -- fills precached_sounds[] in this exact order.
// The 27..38 block is skipped when the map's wad list contains "tfc.wad"
// (g_bMapIsTFCWad, set from the worldspawn "wad" key by NeoTFDispatchKeyValue).
void NeoTFPrecacheSounds(void)
{
	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Precaching sounds...\n");

	precached_sounds[PSND_BELL1]         = PRECACHE_SOUND("buttons/bell1.wav");
	precached_sounds[PSND_BEAMSTART15]   = PRECACHE_SOUND("debris/beamstart15.wav");
	precached_sounds[PSND_DOORMOVE2]     = PRECACHE_SOUND("doors/doormove2.wav");
	precached_sounds[PSND_ELECTRO5]      = PRECACHE_SOUND("weapons/electro5.wav");
	precached_sounds[PSND_BUILDING]      = PRECACHE_SOUND("weapons/building.wav");
	precached_sounds[PSND_PARTICLESUCK1] = PRECACHE_SOUND("ambience/particle_suck1.wav");
	precached_sounds[PSND_BEAMSTART9]    = PRECACHE_SOUND("debris/beamstart9.wav");
	precached_sounds[PSND_BEAMSTART10]   = PRECACHE_SOUND("debris/beamstart10.wav");
	precached_sounds[PSND_BEAMSTART11]   = PRECACHE_SOUND("debris/beamstart11.wav");
	precached_sounds[PSND_MORTAR]        = PRECACHE_SOUND("weapons/mortar.wav");
	precached_sounds[PSND_MINEDEPLOY]    = PRECACHE_SOUND("weapons/mine_deploy.wav");
	precached_sounds[PSND_BEAMSTART2]    = PRECACHE_SOUND("debris/beamstart2.wav");
	precached_sounds[PSND_AGFIRE1]       = PRECACHE_SOUND("agrunt/ag_fire1.wav");
	precached_sounds[PSND_GARATTACK1]    = PRECACHE_SOUND("garg/gar_attack1.wav");
	precached_sounds[PSND_APROTOR4]      = PRECACHE_SOUND("apache/ap_rotor4.wav");
	precached_sounds[PSND_ALIENDOOR3]    = PRECACHE_SOUND("doors/aliendoor3.wav");
	precached_sounds[PSND_HEARTBEAT1]    = PRECACHE_SOUND("player/heartbeat1.wav");
	precached_sounds[PSND_BREATHE2]      = PRECACHE_SOUND("player/breathe2.wav");
	if(Features2 & FEAT2_LLAMASOUNDS)
	{
		precached_sounds[PSND_BLEEEAT] = PRECACHE_SOUND("neotf/bleeeat.wav");
		precached_sounds[PSND_OOORGLE] = PRECACHE_SOUND("neotf/ooorgle.wav");
		precached_sounds[PSND_BRAWWRR] = PRECACHE_SOUND("neotf/brawwrr.wav");
	}
	precached_sounds[PSND_SCREAM7]    = PRECACHE_SOUND("scientist/scream7.wav");
	precached_sounds[PSND_TUPING]     = PRECACHE_SOUND("turret/tu_ping.wav");
	precached_sounds[PSND_SQKDEPLOY1] = PRECACHE_SOUND("squeek/sqk_deploy1.wav");
	precached_sounds[PSND_SQKHUNT2]   = PRECACHE_SOUND("squeek/sqk_hunt2.wav");
	precached_sounds[PSND_SQKDIE1]    = PRECACHE_SOUND("squeek/sqk_die1.wav");
	precached_sounds[PSND_AIRTANK1]   = PRECACHE_SOUND("items/airtank1.wav");

	if(!g_bMapIsTFCWad)
	{
		precached_sounds[PSND_ITEMBK2]     = PRECACHE_SOUND("items/itembk2.wav");
		precached_sounds[PSND_DAMAGE2]     = PRECACHE_SOUND("items/damage2.wav");
		precached_sounds[PSND_PROTECT]     = PRECACHE_SOUND("items/protect.wav");
		precached_sounds[PSND_PROTECT2]    = PRECACHE_SOUND("items/protect2.wav");
		precached_sounds[PSND_PROTECT3]    = PRECACHE_SOUND("items/protect3.wav");
		precached_sounds[PSND_HEVLOGON]    = PRECACHE_SOUND("fvox/hev_logon.wav");
		precached_sounds[PSND_HEVSHUTDOWN] = PRECACHE_SOUND("fvox/hev_shutdown.wav");
		precached_sounds[PSND_INV1]        = PRECACHE_SOUND("items/inv1.wav");
		precached_sounds[PSND_INV2]        = PRECACHE_SOUND("items/inv2.wav");
		precached_sounds[PSND_INV3]        = PRECACHE_SOUND("items/inv3.wav");
		precached_sounds[PSND_DAMAGE]      = PRECACHE_SOUND("items/damage.wav");
		precached_sounds[PSND_DAMAGE3]     = PRECACHE_SOUND("items/damage3.wav");
	}
	if(Features2 & FEAT2_TENTACLE)
	{
		precached_sounds[PSND_TESING1] = PRECACHE_SOUND("tentacle/te_sing1.wav");
		precached_sounds[PSND_TESING2] = PRECACHE_SOUND("tentacle/te_sing2.wav");
	}
	if(Features2 & FEAT2_XENTREE)
	{
		precached_sounds[PSND_CLAWSTRIKE1] = PRECACHE_SOUND("zombie/claw_strike1.wav");
		precached_sounds[PSND_CLAWSTRIKE2] = PRECACHE_SOUND("zombie/claw_strike2.wav");
		precached_sounds[PSND_CLAWSTRIKE3] = PRECACHE_SOUND("zombie/claw_strike3.wav");
		precached_sounds[PSND_CLAWMISS1]   = PRECACHE_SOUND("zombie/claw_miss1.wav");
		precached_sounds[PSND_CLAWMISS2]   = PRECACHE_SOUND("zombie/claw_miss2.wav");
	}

	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Done precaching sounds\n");
}

// NTF_InitPlayerList @ 00118dd4 -- clear one player's PlayerList record.
void NTF_InitPlayerList(edict_t *pEntity)
{
	int slot = ENTINDEX(pEntity) - 1;
	if(slot < 0 || slot > 31)
	{
		UTIL_LogPrintf(UTIL_VarArgs("DEBUG: INIT_PlayerList: Error locating Player index %d.\n", ENTINDEX(pEntity)));
		return;
	}
	unsigned char *pRec = &PlayerList[164 * slot];
	*(edict_t **)pRec = NULL;
	pRec[4]  = 0;
	pRec[36] = 0;
}

// NeoTFClientDisConnect @ 00101f14 -- mirror of ClientPutInServer: wipe the
// whole per-slot state block as the client leaves, then clear the player's
// waypoint / playervar / playerlist records.
int NeoTFClientDisConnect(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);
	if(idx <= 0)
		return 0;

	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] NeoTFClientDisConnect: 0x%x (%s) .\n", pEntity,
		               (idx < NTF_MAX_ENTS) ? EntChar[idx] : "");

	EntTimes[idx].LastGlyph       = gpGlobals->time;
	EntTimes[idx].LastRadar       = gpGlobals->time;
	EntTimes[idx].SpawnTime       = gpGlobals->time;
	EntTimes[idx].LastSayEnemy    = gpGlobals->time;
	EntTimes[idx].LastAquaJet     = gpGlobals->time;
	EntTimes[idx].LastLaserRocket = 0;
	EntTimes[idx].DieTime         = 0;
	EntTimes[idx].EventTime       = 0;

	EntInfo[idx].DoneRespawnReset  = 0;
	EntInfo[idx].SelectedSG        = NULL;
	EntInfo[idx].SGCamFlags        = 0;
	EntInfo[idx].AquaJetOn         = 0;
	EntInfo[idx].UsedFlashGren     = 0;
	EntInfo[idx].UsedLaserRocket   = 0;
	EntInfo[idx].UsedAntiMissile   = 0;
	EntInfo[idx].UsedMultigun      = 0;
	EntInfo[idx].UsedRemotes       = 0;
	EntInfo[idx].RemoteAmmo        = 0;
	EntInfo[idx].UsedLandMines     = 0;
	EntInfo[idx].UsedCages         = 0;
	EntInfo[idx].UsedAntiGren      = 0;
	EntInfo[idx].UsedSensorMines   = 0;
	EntInfo[idx].JetpackOn         = 0;
	EntInfo[idx].UsedTeleDisks     = 0;
	EntInfo[idx].UsedTeleCharges   = 0;
	EntInfo[idx].UsedFreezeThrower = 0;

	EntInfo2[idx].Gagged         = 0;
	EntInfo2[idx].Llama          = 0;
	EntInfo2[idx].CurWeapon      = 0;
	EntInfo2[idx].unk_12         = 0;
	EntInfo2[idx].UsedShadowRing = 0;
	EntInfo2[idx].UsedBouncePad  = 0;
	EntInfo2[idx].SamLevel       = 0;
	EntInfo2[idx].UsedSAM        = 0;

	if(idx < NTF_MAX_ENTS)
	{
		EntChar[idx][0]   = 0;   // player IP
		EntChar[idx][64]  = 0;
		EntChar[idx][96]  = 0;
		EntChar[idx][128] = 0;   // status-bar text
	}

	if(FStrEq(STRING(pEntity->v.classname), "player"))
	{
		NTF_InitPlayerWaypoints(pEntity);
		NTF_InitPlayerVars(pEntity);
		NTF_InitPlayerList(pEntity);
	}
	return 0;
}

// UTIL_GetArmorClass @ 0012d15c -- TFC armour class by playerclass.
// 1 = light, 2 = medium, 3 = heavy; -1 for a non-player / classless slot.
int UTIL_GetArmorClass(edict_t *pEntity)
{
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return -1;
	int iClass = pEntity->v.playerclass;
	if(!iClass)
		return -1;
	switch(iClass)
	{
	case 1: case 2:            return 1;   // scout, sniper
	case 3: case 6: case 7:    return 3;   // soldier, hwguy, pyro
	case 4: case 5: case 8:    return 2;   // demoman, medic, spy
	case 9:                    return 1;   // engineer
	default:                   return 0;
	}
}

// NeoTFPyroHudTarget @ 0009ac90 -- true when a pyro holding the freezethrower
// is aiming at a live, targetable enemy within 288u and 272u of clear trace.
// Drives the hud target indicator from NeoTFPlayerPreThink.
int NeoTFPyroHudTarget(edict_t *pEntity)
{
	if(!(Features & FEAT_FREEZETHROWER))
		return 0;
	if(pEntity->v.playerclass != 7)              // pyro
		return 0;
	if(pEntity->v.deadflag)
		return 0;
	if(!UTIL_FindEntityByOwner(pEntity, 0, "ntf_freezethrower"))
		return 0;
	if(CVAR_GET_FLOAT("ntf_feature_hudtarget") <= 0.0)
		return 0;
	if(NeoTFIsPlayerBot(pEntity))
		return 0;

	int idx = ENTINDEX(pEntity);
	int iMaxCryo = (int)NTF_SetCvarLimits("ntf_max_cryogen", 1.0, 255.0);
	if(iMaxCryo - EntInfo[idx].UsedFreezeThrower <= 0)
		return 0;

	Vector vecEye = pEntity->v.origin + pEntity->v.view_ofs;

	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
	{
		edict_t *pTarget = pFind->pev->pContainingEntity;
		if(!pTarget)
			continue;
		if((pFind->pev->origin - vecEye).Length() > 288.0)
			continue;
		if(NeoTFIsInvulnerable(pTarget))
			continue;
		if(UTIL_FindEntityByOwner(pTarget, 2, "ntf_freezethrower"))
			continue;
		if(pFind->pev->flags & FL_INWATER)
			continue;
		if(pFind->pev->deadflag)
			continue;
		if(!FInViewCone2(pTarget, pEntity, 0.69999999f))
			continue;

		UTIL_MakeVectors(pEntity->v.v_angle + pEntity->v.punchangle);
		Vector vecEnd = vecEye + gpGlobals->v_forward * 272.0;
		TraceResult tr;
		UTIL_TraceLine(vecEye, vecEnd, dont_ignore_monsters, pEntity, &tr);
		if(!tr.pHit)
			continue;
		if(tr.pHit == pTarget
		   && !NeoTFNoBuildAreas(pTarget, 64)
		   && NeoTFGetIFF(pEntity, pTarget) == 3)
			return 1;
	}
	return 0;
}

// NeoTFMedicHeal @ 00111ce8 -- called from NeoTFPlayerPreThink for the player
// being looked AT. Scans for a friendly medic within 80u who is aiming at this
// player with the medikit out and firing, and if so cures the NeoTF status
// effects (cryogen freeze, biocannon plague) attached to this player.
void NeoTFMedicHeal(edict_t *pEntity)
{
	CBaseEntity *pFind = NULL;
	while((pFind = UTIL_FindEntityByClassname(pFind, "player")) != NULL)
	{
		edict_t *pMedic = pFind->pev->pContainingEntity;
		if(!pMedic)
			continue;

		// Candidate must be a different, live medic within 80u of a live target.
		bool bCandidate = false;
		if((pFind->pev->origin - pEntity->v.origin).Length() < 80.0)
		{
			if(ENTINDEX(pMedic) != ENTINDEX(pEntity)
			   && pFind->pev->playerclass == 5      // medic
			   && !pFind->pev->deadflag)
				bCandidate = (pEntity->v.deadflag == 0);
		}
		if(!bCandidate)
			continue;

		UTIL_MakeVectors(pFind->pev->v_angle);
		if(!FInViewCone2(pMedic, pEntity, -0.69999999f))
			continue;

		// The medic must actually be aiming at this player.
		UTIL_MakeVectors(pFind->pev->v_angle);
		Vector vecSrc = pFind->pev->origin + pFind->pev->view_ofs;
		Vector vecEnd = vecSrc + gpGlobals->v_forward * 80.0;
		TraceResult tr;
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pMedic, &tr);
		if(tr.pHit != pEntity)
			continue;

		// ...with the medikit selected, firing, and inside 48u.
		if((pEntity->v.origin - pFind->pev->origin).Length() > 48.0)
			continue;
		if(EntInfo2[ENTINDEX(pMedic)].CurWeapon != 3)
			continue;
		if(!(pFind->pev->button & 1))           // IN_ATTACK
			continue;

		// Cure any NeoTF effect entity parented to this player.
		CBaseEntity *pEffect = NULL;
		while((pEffect = UTIL_FindEntityInSphere(pEffect, pEntity->v.origin, 54.0)) != NULL)
		{
			const char *cn = STRING(pEffect->pev->classname);

			if(FStrEq(cn, "ntf_freezethrower")
			   && pFind->pev->team == pEntity->v.team
			   && pEffect->pev->euser2 == pEntity
			   && pEffect->pev->health > 1.0)
			{
				pEffect->pev->health = -1.0;
				EntTimes[ENTINDEX(pEntity)].InfectImmune = gpGlobals->time + 4.0;
				ClientPrint(pMedic, 3, "You cured this player of his cryogen effect");
				pFind->pev->frags = pFind->pev->frags + 1.0;
				NeoTFLogTriggerCommand(pMedic, "Medic_Healed_FreezeTBD", pEntity);
				for(int i = 1; i <= gpGlobals->maxClients; ++i)
				{
					edict_t *pClient = INDEXENT(i);
					if(!pClient) continue;
					if(FStrEq(STRING(pClient->v.netname), "")) continue;
					if(pClient->v.team != pEntity->v.team) continue;
					char s[256];
					sprintf(s, "%s cured %s's Cryogen Freeze effect.\n",
					        STRING(pFind->pev->netname), STRING(pEntity->v.netname));
					ClientPrint(pClient, 1, s);
				}
			}
			else if(FStrEq(cn, "ntf_biocannon_infection")
			        && pFind->pev->team == pEntity->v.team
			        && pEffect->pev->euser2 == pEntity
			        && pEffect->pev->health > 1.0
			        && pEntity->v.playerclass != 5)
			{
				pEffect->pev->health = -1.0;
				ClientPrint(pMedic, 3, "You cured this player of his Plague infection.");
				pFind->pev->frags = pFind->pev->frags + 1.0;
				NeoTFLogTriggerCommand(pMedic, "Medic_Healed_BioCannon_Plague", pEntity);
				for(int j = 1; j <= gpGlobals->maxClients; ++j)
				{
					edict_t *pClient = INDEXENT(j);
					if(!pClient) continue;
					if(FStrEq(STRING(pClient->v.netname), "")) continue;
					if(pClient->v.team != pEntity->v.team) continue;
					char s[256];
					sprintf(s, "%s cured %s's Plague infection.\n",
					        STRING(pFind->pev->netname), STRING(pEntity->v.netname));
					ClientPrint(pClient, 1, s);
				}
			}
		}
	}
}

// NeoTFUpdateStatusBar @ 0010f618 -- drives the status bar for one player:
// the engineer multigun box, then a "<thing> built by: %p" line for whatever
// the player (or the entity he is viewing through) is looking at.
void NeoTFUpdateStatusBar(edict_t *pEntity)
{
	int  idx     = ENTINDEX(pEntity);
	bool bIsSelf = false;
	char s1[256];
	s1[0] = 0;

	if(Features & FEAT_MULTIGUN)
	{
		// A pending MG health request short-circuits everything else.
		if(((unsigned char *)&EntInfo[idx].MGFlags)[0])
		{
			if(NeoTFPrintMGHealth(pEntity, 0) <= 0)
				NeoTFSendStatusBarText(pEntity, "", 0, 0);
			((unsigned char *)&EntInfo[idx].MGFlags)[0] = 0;
			return;
		}

		// Engineers get a bounding box drawn around the multigun they own.
		if(pEntity->v.playerclass == 9 && !NeoTFIsPlayerBot(pEntity))
		{
			if(EntTimes[idx].NextMGBox < gpGlobals->time)
			{
				bool bDrew = false;
				edict_t *pFwd = NeoTFFindEntityForward(pEntity);
				if(pFwd && NeoTFIsMultigun(pFwd) && pFwd->v.euser1 == pEntity)
				{
					if(FStrEq(STRING(pFwd->v.classname), "ntf_multigun"))
						EntInfo2[idx].ForceTouchMG = ENTINDEX(pFwd);
					else
						EntInfo2[idx].ForceTouchMG = 0;

					MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, SVC_TEMPENTITY, NULL, pEntity);
						WRITE_BYTE(31);                                  // TE_BOX
						WRITE_COORD(pFwd->v.origin.x + pFwd->v.mins.x);
						WRITE_COORD(pFwd->v.origin.y + pFwd->v.mins.y);
						WRITE_COORD(pFwd->v.origin.z + pFwd->v.mins.z);
						WRITE_COORD(pFwd->v.origin.x + pFwd->v.maxs.x);
						WRITE_COORD(pFwd->v.origin.y + pFwd->v.maxs.y);
						WRITE_COORD(pFwd->v.origin.z + pFwd->v.maxs.z);
						WRITE_SHORT(20);
						WRITE_BYTE(255); WRITE_BYTE(0); WRITE_BYTE(0);
					MESSAGE_END();
					bDrew = true;
				}
				EntTimes[idx].NextMGBox = gpGlobals->time + (bDrew ? 5.0 : 3.0);
			}
		}
	}

	// Trace 1024u from whatever entity provides this player's view.
	edict_t *pView = NeoTFPlayerView(pEntity);
	if(pView == pEntity)
		bIsSelf = true;

	UTIL_MakeVectors(pView->v.v_angle + pView->v.punchangle);
	Vector vecSrc = pView->v.origin + pView->v.view_ofs;
	Vector vecEnd = vecSrc + gpGlobals->v_forward * 1024.0;
	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pView, &tr);
	if(tr.flFraction == 1.0)
		return;

	edict_t *pHit = tr.pHit;
	if(!pHit || !OFFSET(pHit))
		return;

	// Remember the last player name looked at.
	if(NeoTFIsPlayer(pHit))
	{
		char dest[32];
		strncpy(dest, STRING(pHit->v.netname), 31);
		dest[31] = 0;
		if(strcmp(dest, &EntChar[idx][64]))
			strcpy(&EntChar[idx][64], dest);
	}

	// Only describe entities owned by us or by a hostile (non-ally) team --
	// a spy (8) or medic (5) is exempt from the team test.
	bool bShow = false;
	if(!pHit->v.euser1)
	{
		bShow = true;
	}
	else if(pHit->v.euser1 == pEntity)
	{
		bShow = true;
	}
	else
	{
		int iHitTeam = pHit->v.team;
		int iMyTeam  = pEntity->v.team;
		if(iHitTeam != iMyTeam
		   && pEntity->v.playerclass != 8 && pEntity->v.playerclass != 5
		   && ((TeamAlly[iMyTeam - 1] >> (iHitTeam - 1)) & 1) == 0)
			bShow = true;
	}

	if(bShow || !bIsSelf)
	{
		const char *cn = STRING(pHit->v.classname);
		edict_t *pCredit = pHit->v.euser1;
		bool bMatched = true;

		if(FStrEq(cn, "ntf_mine"))               strcpy(s1, "\007Landmine built by: %p\007\n");
		else if(FStrEq(cn, "ntf_sensormine"))    strcpy(s1, "\007Sensormine built by: %p\007\n");
		else if(FStrEq(cn, "ntf_monster_tripmine")) strcpy(s1, "\007Tripmine built by: %p\007\n");
		else if(FStrEq(cn, "ntf_teleporter"))    strcpy(s1, "\007Teledisk built by: %p\007\n");
		else if(FStrEq(cn, "ntf_shield"))        strcpy(s1, "\007Antigrenade pod spawned by: %p\007\n");
		else if(FStrEq(cn, "ntf_squeak"))        strcpy(s1, "\007Snark spawned by: %p\007\n");
		else if(FStrEq(cn, "ntf_amlauncher"))    strcpy(s1, "\007Antimissile launcher built by: %p\007\n");
		else if(FStrEq(cn, "ntf_bouncepad"))     strcpy(s1, "\007Bounce Pad built by: %p\007\n");
		else if(FStrEq(cn, "ntf_samlauncher"))   strcpy(s1, "\007S.A.M. Launcher built by: %p\007\n");
		else if(FStrEq(cn, "ntf_hoverboard"))    strcpy(s1, "\007HoverBoard built by: %p\007\n");
		else if(FStrEq(cn, "ntf_mortar"))        strcpy(s1, "\007Mortar built by: %p\007\n");
		else if(FStrEq(cn, "ntf_mortarmarker"))  strcpy(s1, "\007Mortar Marker built by: %p\007\n");
		else if(FStrEq(cn, "ntf_shuriken"))      strcpy(s1, "\007SaberDisc launched by by: %p\007\n");
		else if(FStrEq(cn, "ntf_ladder"))        strcpy(s1, "\007Beam Ladder built by: %p\007\n");
		else if(FStrEq(cn, "ntf_airpod"))        strcpy(s1, "\007Airpod built by: %p\007\n");
		else if(FStrEq(cn, "ntf_hw_powerup"))    strcpy(s1, "\007PowerUp deployed by: %p\007\n");
		else if(UTIL_IsSubstring(cn, "ntf_llamacage", 1)) strcpy(s1, "\007Llamacage built by: %p\007\n");
		else if(FStrEq(cn, "ntf_reconremote"))
		{
			strcpy(s1, "\007Aircraft remote launched by: %p\007\n");
			pCredit = pHit->v.owner;
		}
		else
		{
			// Any multigun variant reports its own health instead.
			bMatched = false;
			for(int t = 0; t <= 8; ++t)
			{
				if(FStrEq(cn, NeoTFMGType[t]))
				{
					char s[128];
					strcpy(s1, "\007Multigun built by: %p\007\n");
					sprintf(s, " Health: %.f%%%%",
					        (double)NeoTFGetEntityHealthPercent(pHit->v.health, 400));
					strcat(s1, s);
					bMatched = true;
					break;
				}
			}
			if(!bMatched && !bIsSelf && FStrEq(cn, "player"))
			{
				strcpy(s1, "\007Target: %p\007\n");
				pCredit = pHit;
				bMatched = true;
			}
		}

		if(bMatched && s1[0])
			EntInfo2[idx].unk_12 = pCredit ? ENTINDEX(pCredit) : 0;
	}

	if(s1[0])
	{
		// Unchanged text just refreshes the hold timer.
		if(!strcmp(s1, &EntChar[idx][128]))
		{
			EntTimes[idx].LastStatusBar = gpGlobals->time + 1.0;
		}
		else
		{
			NeoTFSendStatusBarText(pEntity, s1, 1, 2);
			NeoTFSendStatusValue(pEntity, 0, 0, EntInfo2[idx].unk_12);
		}
		return;
	}

	// Nothing under the crosshair: let a held line expire.
	if(EntTimes[idx].StatusBarA > gpGlobals->time - 1.0
	   && EntTimes[idx].StatusBarB < EntTimes[idx].StatusBarA)
	{
		NeoTFSendStatusBarText(pEntity, EntChar[idx], 0, 2);
		EntTimes[idx].StatusBarB = 1000000000.0;
	}
}

// NeoTFIsAlly @ 00112738 -- the (team,team) overload. The edict form above is
// 001126fc; both exist in the binary.
bool NeoTFIsAlly(int iTeamA, int iTeamB)
{
	if(iTeamA < 0 || iTeamB < 0 || iTeamA > 4 || iTeamB > 4)
		return false;
	return ((TeamAlly[iTeamA - 1] >> (iTeamB - 1)) & 1) != 0;
}

// NeoTFLlamaPortUsage @ 000905b0
char *NeoTFLlamaPortUsage(void)
{
	return "usage: llamaport <player> [cage # <0-4> (default 0)]\n";
}

// NeoTFMakeCivilian @ 00090dc4 -- demote a connected, non-spectator player to
// the civilian class and cap him at 50 health / no armour.
void NeoTFMakeCivilian(edict_t *pEntity)
{
	if(NeoTFClientDisconnected(pEntity))
		return;
	if(FStrEq(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))
		return;
	if(!pEntity || !OFFSET(pEntity))
		return;

	if(pEntity->v.playerclass != 11)
		pEntity->v.playerclass = 11;          // civilian
	if(pEntity->v.armorvalue > 0.0)
		pEntity->v.armorvalue = 0.0;
	if(pEntity->v.health > 50.0)
		pEntity->v.health = 50.0;
}

// NeoTFLlamaRestore @ 00090e80 -- undo the llama state: clear the concussion
// overlay and fov, optionally reroll the player's class and kill him.
void NeoTFLlamaRestore(edict_t *pEntity, bool bKill)
{
	if(!pEntity || !OFFSET(pEntity))
		return;

	if(!NeoTFIsPlayerBot(pEntity))
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdConcuss, NULL, pEntity);
			WRITE_BYTE(0);
		MESSAGE_END();
		NeoTFExecClientCommand(pEntity, "fov 0;");
	}
	if(bKill)
	{
		pEntity->v.playerclass = RANDOM_LONG(1, 9);
		NeoTFKillThisPlayer(pEntity, 7);
	}
	EntTimes[ENTINDEX(pEntity)].LlamaTime = 0.0;
}

// NeoTFDisplayRemoteAmmo @ 0008da64 -- status-bar line for remaining remotes
// (iAircraft == 0) or remaining aircraft ammo (iAircraft != 0).
void NeoTFDisplayRemoteAmmo(edict_t *pEntity, int iAircraft)
{
	if(!(Features & FEAT_STATUSBAR))
		return;

	int idx = ENTINDEX(pEntity);
	int iLeft;
	const char *pszFmt;
	if(iAircraft)
	{
		iLeft   = (int)CVAR_GET_FLOAT("ntf_apache_ammo") - EntInfo[idx].RemoteAmmo;
		pszFmt  = "[Aircraft ammo remaining: %d]\n";
	}
	else
	{
		iLeft   = (int)CVAR_GET_FLOAT("ntf_max_remotes") - EntInfo[idx].UsedRemotes;
		pszFmt  = "[Remotes remaining: %d]\n";
	}
	if(iLeft < 0)
		iLeft = 0;

	char s[256];
	sprintf(s, pszFmt, iLeft);
	NeoTFSendStatusBarText(pEntity, s, 0, -1);
}

// UTIL_HostSay @ 0012de20 -- NeoTF's own say / say_team relay. Drops a message
// with no printable character, prefixes "\002<name>: " (or "(TEAM) "), clamps
// the whole line to 127 bytes, sends SayText to the audience then the speaker,
// echoes to the server console and writes the standard log line.
void UTIL_HostSay(edict_t *pEntity, int iTeamOnly, char *pszMessage)
{
	if(!pszMessage)
		return;
	// Require at least one printable character.
	bool bPrintable = false;
	for(char *p = pszMessage; *p; ++p)
	{
		if(isprint((unsigned char)*p))
		{
			bPrintable = true;
			break;
		}
	}
	if(!bPrintable)
		return;

	char s[256];
	if(iTeamOnly)
		sprintf(s, "%c(TEAM) %s: ", 2, STRING(pEntity->v.netname));
	else
		sprintf(s, "%c%s: ", 2, STRING(pEntity->v.netname));

	// 126 total minus the prefix is what is left for the message body.
	int iRoom = 126 - (int)strlen(s);
	if(iRoom < 0)
		iRoom = 0;
	if((int)strlen(pszMessage) > iRoom)
		pszMessage[iRoom] = 0;
	strcat(s, pszMessage);
	strcat(s, "\n");

	if(!gmsgSayText)
		gmsgSayText = REG_USER_MSG("SayText", -1);

	CBaseEntity *pCFind = NULL;
	while((pCFind = UTIL_FindEntityByClassname(pCFind, "player")) != NULL)
	{
		edict_t *pFind = pCFind->pev->pContainingEntity;
		if(!pFind || !OFFSET(pFind))
			break;
		if(pFind == pEntity)
			continue;
		if(iTeamOnly && pFind->v.team != pEntity->v.team)
			continue;
		MESSAGE_BEGIN(MSG_ONE, gmsgSayText, NULL, pFind);
			WRITE_BYTE(ENTINDEX(pEntity));
			WRITE_STRING(s);
		MESSAGE_END();
	}

	MESSAGE_BEGIN(MSG_ONE, gmsgSayText, NULL, pEntity);
		WRITE_BYTE(ENTINDEX(pEntity));
		WRITE_STRING(s);
	MESSAGE_END();

	SERVER_PRINT(s);

	if(gpGlobals->deathmatch != 0.0)
		UTIL_LogPrintf("\"%s<%i><%u><%s>\" %s \"%s\"\n",
		               STRING(pEntity->v.netname),
		               GETPLAYERUSERID(pEntity),
		               (*g_engfuncs.pfnGetPlayerWONId)(pEntity),
		               NeoTFGetTeamName(pEntity->v.team),
		               iTeamOnly ? "say_team" : "say",
		               s);
}
