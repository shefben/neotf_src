//=============================================================================
// ntf_svcmd.cpp -- NeoTF 1.9.0 HLDS server-console commands (ntfsv_*).
//
// Ported from the shipped NeoTF_i486.so (1.9.0). Binary addresses are given
// per function. These run with no AUTH check -- console/rcon access is
// already full authority -- but every one of them writes a
// NTF_ServerLogCommand() line so the action is auditable.
//=============================================================================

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
#include "ntf_admin.h"
#include "ntf_svcmd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// EXTERNAL DEPENDENCIES -- see the equivalent block in ntf_admin.h. These are
// owned by other 1.9 subsystems and are declared here only so this TU builds.
// ---------------------------------------------------------------------------
extern void  NTF_FillPlayerList(void);
extern bool  NTF_IsInfected(edict_t *pEntity);
// Spelt exactly as ntf_monsters.h declares it so no second overload appears.
extern bool  FVectorEq(const Vector &a, const Vector &b);                    // 0011439c

// The monster-subsystem spawners ntfsv_create drives. Declared here rather
// than including ntf_monsters.h, which pulls in the whole tank/tentacle
// state block; signatures copied verbatim from ntf_monsters.h.
extern edict_t *NTF_CreateCycler(edict_t *pOwner, const Vector &vecOrigin,
                                 const Vector &vecAngles,
                                 const Vector &vecVelocity, int iModel);     // 000dfc84
extern edict_t *NTF_CreateBarnacle(edict_t *pOwner, const Vector &vecOrigin,
                                   const Vector &vecAngles);                 // 000cc784
extern edict_t *NTF_CreateTentacle(edict_t *pOwner, const Vector &vecOrigin,
                                   const Vector &vecAngles, int iTapSound,
                                   float flSweepArc, bool bInvulnerable);    // 000da784
extern bool   NTF_CreateTankGroup(edict_t *pOwner, const Vector &vecOrigin,
                                  int iTeam, bool bTakeDamage);              // 000e0140
extern bool   NTF_CreateTankLaserGroup(edict_t *pOwner, const Vector &vecOrigin,
                                       int iTeam, bool bTakeDamage);         // 000e0f78
float NTF_AutoTeamDelay = 0;        // unk_60248C: teamlist is refused until now (.bss, 0 at load)

// PlayerList is 5248 bytes == 32 records of 164. Record layout used by
// ntfsv_teamlist: +0 edict_t *, +4 name[32], +36 authid[...]. Declared as a
// byte blob because the owning subsystem has not published the struct yet.
#define NTF_PLAYERLIST_STRIDE   164
#define NTF_PLAYERLIST_MAX      32
unsigned char PlayerList[NTF_PLAYERLIST_MAX * NTF_PLAYERLIST_STRIDE];  // .bss blob, NTF_FillPlayerList fills it


//-----------------------------------------------------------------------------
// ntfsv_execall (command)                                        @ 00079e4c
//-----------------------------------------------------------------------------
void NTF_SVConExecAll(void)
{
	edict_t	*pPlayer;
	char	tString[512];
	int		i;

	if(Cmd_Argc() != 2)
		return;

	if(NTF_IsBadExecCmd((char *)Cmd_Args()))
	{
		SERVER_PRINT("ERROR: Refusing Forbidden EXEC command.\n");
		return;
	}

	NTF_ServerLogCommand(NULL, "ntfsv_execall");

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
			continue;
		if(!UTIL_IsValidEntity(pPlayer))
			continue;

		_snprintf(tString, 511, "%s\n", Cmd_Argv(1));
		tString[511] = 0;
		NeoTFExecClientCommand(pPlayer, tString);
	}

	SERVER_PRINT("Command Executed.\n");
}

//-----------------------------------------------------------------------------
// ntfsv_exec <player> (command)                                  @ 0007a110
//-----------------------------------------------------------------------------
void NTF_SVConExecPlayer(void)
{
	edict_t	*pPlayer;
	char	tString[512];

	if(Cmd_Argc() != 3)
		return;

	if(NTF_IsBadExecCmd((char *)Cmd_Args()))
	{
		SERVER_PRINT("ERROR: Refusing Forbidden EXEC command.\n");
		return;
	}

	pPlayer = UTIL_FindPlayer(Cmd_Argv(1));
	if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), "") || !UTIL_IsValidEntity(pPlayer))
	{
		SERVER_PRINT("ERROR: Could not find Player.\n");
		return;
	}

	_snprintf(tString, 511, "%s\n", Cmd_Argv(2));
	tString[511] = 0;
	NeoTFExecClientCommand(pPlayer, tString);
	NTF_ServerLogCommand(pPlayer, "ntfsv_exec");
	SERVER_PRINT("Command Executed.\n");
}

//-----------------------------------------------------------------------------
// ntfsv_execteam (team) (command)                                @ 00079f48
//-----------------------------------------------------------------------------
void NTF_SVConExecTeam(void)
{
	edict_t	*pPlayer;
	char	tString[512];
	int		iTeam;
	int		i;

	if(Cmd_Argc() != 3)
		return;

	if(NTF_IsBadExecCmd((char *)Cmd_Args()))
	{
		SERVER_PRINT("ERROR: Refusing Forbidden EXEC command.\n");
		return;
	}

	iTeam = strtol(Cmd_Argv(1), NULL, 10);
	if(iTeam < 1 || iTeam > 4)
	{
		SERVER_PRINT("ERROR: Invalid Team number in ExecTeam.\n");
		return;
	}

	NTF_ServerLogCommand(NULL, "ntfsv_execteam");

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
			continue;
		if(!UTIL_IsValidEntity(pPlayer) || pPlayer->v.team != iTeam)
			continue;

		_snprintf(tString, 511, "%s\n", Cmd_Argv(2));
		tString[511] = 0;
		NeoTFExecClientCommand(pPlayer, tString);
		NTF_ServerLogCommand(pPlayer, "ntfsv_execteam");
	}

	SERVER_PRINT("Command Executed.\n");
}

//-----------------------------------------------------------------------------
// ntfsv_removeent <classname>                                    @ 0007b5f0
//
// The empty command string is what tells NTF_RemoveEnt this came from the
// console, so it logs "ntfsv_removeent" rather than a neotf_killall_* name.
//-----------------------------------------------------------------------------
void NTF_SVConRemoveEnt(void)
{
	if(Cmd_Argc() != 2)
		return;

	NTF_RemoveEnt(NULL, (char *)Cmd_Argv(1), "");
}

//-----------------------------------------------------------------------------
// ntfsv_csay "<text>" [r g b]                                    @ 0007b364
//
// Same HUD parameters as the neotf_csay admin command; the default colour
// when no r/g/b are given is 0,255,0.
//-----------------------------------------------------------------------------
void NTF_SVConCsay(void)
{
	hudtextparms_t	tHud;
	int				r, g, b;

	if(Cmd_Argc() <= 1 || Cmd_Argc() > 5)
		return;

	r = 0;
	g = -1;
	b = 0;

	if(Cmd_Argc() == 5)
	{
		r = strtol(Cmd_Argv(2), NULL, 10);
		g = strtol(Cmd_Argv(3), NULL, 10);
		b = strtol(Cmd_Argv(4), NULL, 10);
	}

	memset(&tHud, 0, sizeof(tHud));
	tHud.x = -1;
	tHud.y = -1;
	tHud.effect = 0;
	tHud.r1 = tHud.r2 = (byte)r;
	tHud.g1 = tHud.g2 = (byte)g;
	tHud.b1 = tHud.b2 = (byte)b;
	tHud.a1 = tHud.a2 = 50;
	tHud.fadeinTime = 2;
	tHud.fadeoutTime = 2;
	tHud.holdTime = 5;
	tHud.fxTime = 0;
	tHud.channel = 1;

	UTIL_HudMessageAll(tHud, Cmd_Argv(1));
	NTF_ServerLogCommand(NULL, "ntfsv_csay");
}

//-----------------------------------------------------------------------------
// ntfsv_teamlist (0|1|2)                                         @ 00079aa4
//
//   1 -- dump the per-player NAME / AUTH ID / TEAM table
//   0 -- dump the per-team player counts only
//   2 -- both
//
// Refused while the AutoTeam delay is still running.
//-----------------------------------------------------------------------------
void NTF_SVConTeamList(void)
{
	edict_t	*pPlayer;
	char	tString[256];
	int		iCounts[5];
	int		iMode;
	int		iTeam;
	int		i, k;
	float	flLimit;

	if(Cmd_Argc() <= 1)
		return;

	if(gpGlobals->time < NTF_AutoTeamDelay)
	{
		sprintf(tString, "[NEOTF] Teamlist: AutoTeam Delay still in effect for %d seconds\n",
			(int)(NTF_AutoTeamDelay - gpGlobals->time));
		SERVER_PRINT(tString);
		return;
	}

	flLimit = (float)strtol(Cmd_Argv(1), NULL, 10);
	NTF_SetInputLimits(flLimit, 0, 2);
	iMode = (int)flLimit;

	if(iMode > 0)
	{
		NTF_FillPlayerList();

		UTIL_LogPrintf("[NEOTF] Teamlist: \n");
		tString[0] = 0;
		sprintf(tString, " %8s || %8s || %8s\n", "NAME", "AUTH ID", "TEAM");
		UTIL_LogPrintf(tString);

		for(iTeam = 0; iTeam <= 4; iTeam++)
		{
			for(i = 0; i < NTF_PLAYERLIST_MAX; i++)
			{
				unsigned char	*pRec = &PlayerList[i * NTF_PLAYERLIST_STRIDE];
				edict_t			*pRecEdict = *(edict_t **)pRec;

				if(!pRecEdict || pRecEdict->v.team != iTeam)
					continue;

				tString[0] = 0;
				_snprintf(tString, 255, " \"%s\"  \"%s\" \"%s\"\n",
					(const char *)(pRec + 4),		// cached netname
					(const char *)(pRec + 36),		// cached auth id
					NeoTFGetTeamName(iTeam));
				tString[255] = 0;
				UTIL_LogPrintf(tString);
			}
		}
	}

	if(iMode == 0 || iMode == 2)
	{
		memset(iCounts, 0, sizeof(iCounts));

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;
			if(!UTIL_IsValidEntity(pPlayer) || GETPLAYERUSERID(pPlayer) == -1)
				continue;

			// Spectators / classless / dead-flagged players fall in bucket 0.
			if(pPlayer->v.team <= 0 || pPlayer->v.team > 4
				|| !pPlayer->v.playerclass || pPlayer->v.deadflag)
				iCounts[0]++;
			else
				iCounts[pPlayer->v.team]++;
		}

		for(k = 0; k <= 4; k++)
		{
			tString[0] = 0;
			if(k)
				sprintf(tString, "[NEOTF] Teamlist: TEAM (%s) current PlayerCount: %d\n",
					NeoTFGetTeamName(k), iCounts[k]);
			else
				sprintf(tString, "[NEOTF] Teamlist: (%s)  current PlayerCount: %d\n",
					NeoTFGetTeamName(0), iCounts[0]);
			UTIL_LogPrintf(tString);
		}
	}
}

//-----------------------------------------------------------------------------
// ntfsv_command <sub-command> ...                                @ 0007a1fc
//
// A second-level dispatcher for the server-wide effects that have no
// per-player form. Sub-commands recovered from the binary:
//
//   lightstyle [(string)]           reset / set world illumination
//   glow_all (r g b)                make everyone glow
//   neodate_all                     show the server date to everyone
//   neotime_all                     show time left to everyone
//   cure_all                        cure every medic / plague infection
//   plague_all                      infect everyone
//   mp3_all play|loop <n|random>    HL MP3 playlist control
//   mp3_all stop
//   screenfade_all (r g b) (alpha)
//-----------------------------------------------------------------------------
void NTF_SVConCommand(void)
{
	edict_t	*pPlayer;
	Vector	vecColor;
	char	tString[256];
	char	tArg[64];
	float	flVal;
	int		i;

	if(Cmd_Argc() <= 1)
		return;

	// --- lightstyle ---------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "lightstyle") && Cmd_Argc() > 1 && Cmd_Argc() <= 3)
	{
		if(Cmd_Argc() == 2)
		{
			LIGHT_STYLE(0, "m");
			NTF_ServerLogCommand(NULL, "ntfsv_command <lightstyle>");
		}
		else if(Cmd_Argc() == 3)
		{
			strncpy(tArg, Cmd_Argv(2), 32);
			tArg[32] = 0;
			sprintf(tString, "ntfsv_command <lightstyle> <%s>.", tArg);
			NTF_ServerLogCommand(NULL, tString);
			LIGHT_STYLE(0, tArg);
		}
		return;
	}

	// --- glow_all -----------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "glow_all") && Cmd_Argc() == 5)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <glow_all>");

		flVal = (float)strtol(Cmd_Argv(2), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.x = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(3), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.y = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(4), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.z = (float)(int)flVal;

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;

			pPlayer->v.rendercolor = vecColor;

			// FVectorEq, not Vector::operator== -- the binary calls the helper
			// here, same as the neotf_glow arms in NeoTF_AdminCommands.
			if(FVectorEq(vecColor, g_vecZero))
			{
				pPlayer->v.renderamt = 255;
				pPlayer->v.renderfx = kRenderFxNone;
				if(!NeoTFIsPlayerBot(pPlayer))
					NeoTFTalkEntity(pPlayer, "> You are no longer glowing.\n");
			}
			else
			{
				pPlayer->v.renderamt = 128;
				pPlayer->v.renderfx = kRenderFxGlowShell;
				if(!NeoTFIsPlayerBot(pPlayer))
					NeoTFTalkEntity(pPlayer, "> You are glowing.\n");
			}
		}
		return;
	}

	// --- neodate_all --------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "neodate_all") && Cmd_Argc() == 2)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <neodate_all>");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;
			// The binary throttles per-player on EntTimes[i] float #0; that
			// 1.9 field is not yet named in neotf.h so the throttle is omitted.
			NTF_ShowDate(pPlayer);
		}
		return;
	}

	// --- neotime_all --------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "neotime_all") && Cmd_Argc() == 2)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <neotime_all>");

		if(CVAR_GET_FLOAT("mp_timelimit") <= 0)
		{
			SERVER_PRINT("[NEOTF] ERROR in ntfsv_command <time_all>: Map has no time limit set.\n");
			UTIL_LogPrintf("[NEOTF] ERROR in ntfsv_command <time_all>: Map has no time limit set.\n");
			return;
		}

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;
			NTF_ShowTimeleft(pPlayer);
		}
		return;
	}

	// --- cure_all -----------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "cure_all") && Cmd_Argc() == 2)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <cure_all>");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			bool bCured = false;

			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;

			// The medic-infection cure is three seconds of invulnerability
			// delivered as an info_tfgoal: TFC clears an infection the moment
			// the player becomes invincible. Identical to the neotf_give_cure
			// body in ntf_admin.cpp.
			if(NTF_IsInfected(pPlayer))
			{
				infotfgoal_t itg;

				NTF_Init_ITG(&itg);
				itg.wait = 5;
				itg.invincible_finished = 3;
				itg.goal_activation = 0;
				itg.goal_effects = 1;
				itg.goal_result = 0;
				NTF_SetUseITG(pPlayer, itg, true);
				bCured = true;
			}
			else if(NeoTFHasMgInfection(pPlayer))
			{
				UTIL_KillEntityByOwner(pPlayer, 2, "ntf_biocannon_infection");
				bCured = true;
			}

			if(bCured && !NeoTFIsPlayerBot(pPlayer))
				NeoTFTalkEntity(pPlayer, "> The server has cured you of your infection.\n");
		}
		return;
	}

	// --- plague_all ---------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "plague_all") && Cmd_Argc() == 2)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <plague_all>");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && !NeoTFHasMgInfection(pPlayer) && !NeoTFIsPlayerBot(pPlayer))
				NeoTFBioCannonInfect(pPlayer, pPlayer);
		}
		return;
	}

	// --- mp3_all ------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "mp3_all") && Cmd_Argc() > 2)
	{
		int				iMode = 0;
		unsigned int	iTrack = 0;
		bool			bGo = false;

		NTF_ServerLogCommand(NULL, "ntfsv_command <mp3_all>");

		if(FStrEq(Cmd_Argv(2), "play") && Cmd_Argc() == 4)
		{
			if(FStrEq(Cmd_Argv(3), "random") || FStrEq(Cmd_Argv(3), "RANDOM"))
				iTrack = RANDOM_LONG(1, 27);
			else
				iTrack = strtol(Cmd_Argv(3), NULL, 10);
			iMode = 1;
			bGo = true;
		}
		else if(FStrEq(Cmd_Argv(2), "loop") && Cmd_Argc() == 4)
		{
			if(FStrEq(Cmd_Argv(3), "random") || FStrEq(Cmd_Argv(3), "RANDOM"))
				iTrack = RANDOM_LONG(1, 27);
			else
				iTrack = strtol(Cmd_Argv(3), NULL, 10);
			iMode = 2;
			bGo = true;
		}
		else if(FStrEq(Cmd_Argv(2), "stop"))
		{
			iMode = 0;
			bGo = true;
		}

		if(!bGo)
			return;

		if(iTrack > 27)
		{
			SERVER_PRINT("[NEOTF] ERROR in ntfsv_command() <mp3_all> tracks are 1 to 27 in range.\n");
			UTIL_LogPrintf("[NEOTF] ERROR in ntfsv_command() <mp3_all>: tracks are 1 to 27 in range.\n");
			return;
		}

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
				NTF_PlayHLmp3(pPlayer, iMode, iTrack);
		}
		return;
	}

	// --- screenfade_all -----------------------------------------------
	if(FStrEq(Cmd_Argv(1), "screenfade_all") && Cmd_Argc() == 6)
	{
		NTF_ServerLogCommand(NULL, "ntfsv_command <screenfade_all>");

		flVal = (float)strtol(Cmd_Argv(2), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.x = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(3), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.y = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(4), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.z = (float)(int)flVal;

		flVal = (float)strtol(Cmd_Argv(5), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);

		UTIL_ScreenFadeAll(vecColor, 5, 2, (int)flVal, 0);
		return;
	}
}

//=============================================================================
//  ntfsv_create <entity> <x> <y> <z> [...]                       @ 0007b624
//
//  The second-level spawn dispatcher, 42,861 bytes in the binary. Every arm
//  has the same shape:
//
//      per-entity population cap
//      origin  <- Cmd_Argv(2..4), refused if it is in solid or sky
//      per-entity placement test (a downward/upward trace, or a bare box
//        check at the origin)
//      per-entity arguments, each clamped through NTF_SetInputLimits
//      NTF_Create* / NTF_ItemCreate / NTF_SpawnAmmoPack
//      NTF_ServerLogCommand(NULL, "ntfsv_create <x> Origin (...)")
//
//  The binary spells the arms out as one deeply nested if/else chain, but
//  every arm re-tests Cmd_Argv(1), so the flat sequence below is equivalent.
//=============================================================================

// The trace-ignore edict every UTIL_TraceLine in this function passes. IDA
// resolves the global at 0x6D0A68 to the HL SDK's g_pBodyQueueHead out of
// .symtab (confirmed: .bss @0x6D0A68, written by NeoTFDispatchSpawn /
// NeoTFGameDLLInit / NeoTFStartFrame). Defined here as the body-queue head;
// NULL at load.
edict_t *g_pBodyQueueHead = NULL;

//-----------------------------------------------------------------------------
// Shared tails. Every failure path in ntfsv_create prints to the console AND
// to the log, in that order.
//-----------------------------------------------------------------------------
static void NTF_SVCreateFail(char *pszText)
{
	SERVER_PRINT(pszText);
	UTIL_LogPrintf(pszText);
}

//-----------------------------------------------------------------------------
// Reads the origin out of Cmd_Argv(2..4) and rejects it if it lands in solid
// or sky geometry. LABEL_328/LABEL_329 in the decompiled form.
//-----------------------------------------------------------------------------
static bool NTF_SVCreateOrigin(Vector &vecOrigin)
{
	char	tString[256];
	int		iContents;

	vecOrigin.x = (float)strtol(Cmd_Argv(2), NULL, 10);
	vecOrigin.y = (float)strtol(Cmd_Argv(3), NULL, 10);
	vecOrigin.z = (float)strtol(Cmd_Argv(4), NULL, 10);

	iContents = UTIL_PointContents(vecOrigin);
	if(iContents != CONTENTS_SOLID && iContents != CONTENTS_SKY)
		return true;

	sprintf(tString, "[NEOTF] Co-ord Error in ntfsv_create() : Origin (%d %d %d) is in solid/sky geometry.\n",
		(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
	NTF_SVCreateFail(tString);
	return false;
}

//-----------------------------------------------------------------------------
// The "trace to a world surface, then box-check a lifted spot" test that the
// barnacle / tentacle / maw / xen tree / tank / tanklaser arms share.
//
// flTrace is signed: positive traces UP (the barnacle hangs from a ceiling),
// negative traces DOWN. vecOut receives the surface hit, and vecNormal the
// surface normal, because the barnacle arm offsets along it.
//-----------------------------------------------------------------------------
static bool NTF_SVCreateSurface(const Vector &vecOrigin, float flTrace,
                                float flLift, const Vector &vecBox,
                                Vector &vecOut, Vector &vecNormal)
{
	TraceResult	tr;
	Vector		vecEnd;
	Vector		vecSpot;

	vecEnd = vecOrigin + Vector(0, 0, flTrace);
	UTIL_TraceLine(vecOrigin, vecEnd, dont_ignore_monsters, g_pBodyQueueHead, &tr);

	vecOut = tr.vecEndPos;
	vecNormal = tr.vecPlaneNormal;
	vecSpot = tr.vecEndPos + Vector(0, 0, flLift);

	if(tr.flFraction >= 1.0)
		return false;
	if(!tr.pHit)
		return false;
	if(!FStrEq(STRING(tr.pHit->v.classname), "worldspawn"))
		return false;
	if(UTIL_PointContents(tr.vecEndPos) == CONTENTS_SKY)
		return false;

	return UTIL_CheckBox(vecSpot, vecBox) ? true : false;
}

//-----------------------------------------------------------------------------
// The item family's placement test: optionally drop the spot to the floor
// (never raising it above the requested z), then box-check flLift above it.
//-----------------------------------------------------------------------------
static bool NTF_SVCreateItemSpot(Vector &vecSpot, bool bOnFloor, float flDrop,
                                 float flLift, const Vector &vecBox)
{
	Vector	vecTest;
	float	flFloor;

	if(bOnFloor)
	{
		flFloor = UTIL_FloorZ(vecSpot) + flDrop;
		if(flFloor > vecSpot.z)
			flFloor = vecSpot.z;
		vecSpot.z = flFloor;
	}

	vecTest = vecSpot;
	vecTest.z += flLift;
	return UTIL_CheckBox(vecTest, vecBox) ? true : false;
}

void NTF_SVConCreate(void)
{
	edict_t	*pEnt;
	edict_t	*pMaw;
	edict_t	*pTentacle[3];
	Vector	vecOrigin;
	Vector	vecExit;
	Vector	vecAngles;
	Vector	vecVelocity;
	Vector	vecSurface;
	Vector	vecNormal;
	char	tString[256];
	char	tName[64];
	float	flYaw;
	float	flRespawn;
	int		i;
	int		iTeam;
	int		iValue;
	int		iCount;
	int		iMine;
	bool	bOnFloor;

	if(Cmd_Argc() <= 1)
		return;

	// -------------------------------------------------------------------
	// ntf_cycler <x y z> <yaw> <model>							@ 0007b62c
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_cycler") && Cmd_Argc() == 7)
	{
		if(UTIL_GetEntityCount("cycler") > 11)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Cycler limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 15);
		vecAngles = Vector(0, flYaw, 0);
		UTIL_MakeVectors(vecAngles);

		// Models 1..10 are thrown; everything else is dropped in place.
		if(iValue && iValue <= 10)
			vecVelocity = gpGlobals->v_forward * -1800;
		else
			vecVelocity = g_vecZero;

		pEnt = NTF_CreateCycler(NULL, vecOrigin, vecAngles, vecVelocity, iValue);
		if(!pEnt)
			return;

		sprintf(tString, "ntfsv_create <ntf_cycler> Origin (%d %d %d).",
			(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
		NTF_ServerLogCommand(NULL, tString);

		if(iValue && iValue <= 10)
		{
			pEnt->v.origin.z = pEnt->v.origin.z + 1;
			if(!DROP_TO_FLOOR(pEnt))
			{
				tString[0] = 0;
				sprintf(tString, "[NEOTF] Spawn Error: Removing Cycler stuck in world.\n");
				NTF_SVCreateFail(tString);
				pEnt->v.flags |= FL_KILLME;
			}
		}
		return;
	}

	// -------------------------------------------------------------------
	// ntf_barnacle <x y z>										@ 0007bd10
	//
	// Traces UP 8192 and hangs the barnacle two units off whatever ceiling
	// it hits, refusing spots within 36 units of an existing one.
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_barnacle") && (Features2 & FEAT2_BARNACLE))
	{
		CBaseEntity	*pCEnt;
		bool		bTooClose;

		if(UTIL_GetEntityCount("ntf_monster_barnacle") > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Barnacle limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		vecAngles = Vector(0, (float)RANDOM_LONG(0, 360), 0);
		UTIL_MakeVectors(vecAngles);

		// Done inline rather than through NTF_SVCreateSurface, because the
		// box is checked 24 units along the SURFACE NORMAL, not straight up.
		{
			TraceResult	tr;
			bool		bOK;

			UTIL_TraceLine(vecOrigin, vecOrigin + Vector(0, 0, 8192),
				dont_ignore_monsters, g_pBodyQueueHead, &tr);
			vecSurface = tr.vecEndPos;
			vecNormal = tr.vecPlaneNormal;

			bTooClose = false;
			pCEnt = NULL;
			while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_monster_barnacle")) != NULL)
			{
				if((pCEnt->pev->origin - vecSurface).Length() < 36)
					bTooClose = true;
			}

			bOK = false;
			if(tr.flFraction < 1.0 && tr.pHit
				&& FStrEq(STRING(tr.pHit->v.classname), "worldspawn")
				&& UTIL_PointContents(tr.vecEndPos) != CONTENTS_SKY)
			{
				if(UTIL_CheckBox(vecSurface + vecNormal * 24, Vector(48, 48, 48)))
					bOK = !bTooClose;
			}
			bTooClose = !bOK;
		}

		if(bTooClose)
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place Barnacle from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		vecSurface = vecSurface + vecNormal * 2;
		if(!NTF_CreateBarnacle(NULL, vecSurface, vecAngles))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <barnacle> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_tentacle <x y z> <yaw> <sound> <arc> [invuln]			@ 0007c470
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_tentacle") && (Features2 & FEAT2_TENTACLE)
		&& Cmd_Argc() > 7 && Cmd_Argc() <= 9)
	{
		if(UTIL_GetEntityCount("ntf_monster_tentacle") > 5)
		{
			// The console line says "Tentacle", the log line says
			// "Tentnacle". Both spellings are the binary's.
			SERVER_PRINT("[NEOTF] ERROR in ntfsv_create(): Max Tentacle limit reached.\n");
			UTIL_LogPrintf("[NEOTF] ERROR in ntfsv_create(): Max Tentnacle limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		vecAngles = Vector(0, flYaw, 0);
		UTIL_MakeVectors(vecAngles);

		if(NTF_SVCreateSurface(vecOrigin, -4096, 400, Vector(32, 32, 400), vecSurface, vecNormal))
		{
			iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), -1, 2);

			// VERIFIED: the clamped sweep arc is what reaches the tentacle.
			// 0007CBA9 calls NTF_SetInputLimits, 0007CBAE is `fstp [ebp+var_174]`,
			// and 0007CC70 pushes that same slot as the float argument to
			// NTF_CreateTentacle at 0007CC84.
			flRespawn = NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 30, 360);
			bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;

			if(!NTF_CreateTentacle(NULL, vecSurface, vecAngles, iValue, flRespawn, bOnFloor))
				return;

			sprintf(tString, "ntfsv_create <ntf_tentacle> Origin (%d %d %d).",
				(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
			NTF_ServerLogCommand(NULL, tString);
			return;
		}

		sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place Tentacle from Origin (%d %d %d).\n",
			(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
		NTF_SVCreateFail(tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_tentacle_maw <x y z> <yaw> <sound> [invuln]			@ 0007cde0
	//
	// A hub entity plus three tentacles at 120 degree intervals, 64 units
	// out. If fewer than three come up the whole maw is torn down again.
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_tentacle_maw") && (Features2 & FEAT2_TENTACLE)
		&& Cmd_Argc() > 6 && Cmd_Argc() <= 8)
	{
		int	iMade;

		if(UTIL_GetEntityCount("ntf_monster_tentacle") > 3)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Not enough Tentacles for Maw.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		vecAngles = Vector(0, flYaw, 0);

		if(!NTF_SVCreateSurface(vecOrigin, -4096, 400, Vector(128, 128, 400), vecSurface, vecNormal))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place Tentacle Maw from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		// The hub is an invisible, non-solid tf_nailgun_nail used purely as
		// a rotation anchor for the three tentacles.
		pMaw = CREATE_NAMED_ENTITY(MAKE_STRING("tf_nailgun_nail"));
		m_DispatchSpawn(pMaw);
		pMaw->v.movetype = MOVETYPE_NONE;
		pMaw->v.origin = vecSurface;
		pMaw->v.angles = Vector(0, vecAngles.y, 0);
		pMaw->v.velocity = g_vecZero;
		pMaw->v.avelocity = g_vecZero;
		pMaw->v.weaponanim = 0;
		pMaw->v.solid = SOLID_NOT;
		pMaw->v.effects |= EF_NODRAW;
		pMaw->v.renderamt = 0;
		pMaw->v.rendermode = kRenderTransColor;
		pMaw->v.renderfx = kRenderFxNone;
		NEOFLAG(pMaw, 1);

		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), -1, 2);
		bOnFloor = strtol(Cmd_Argv(7), NULL, 10) > 0;

		iMade = 0;
		for(i = 0; i <= 2; i++)
		{
			pTentacle[i] = NULL;
			if(i)
				pMaw->v.angles.y = pMaw->v.angles.y + 120;

			UTIL_MakeVectors(pMaw->v.angles);
			vecOrigin = vecSurface + gpGlobals->v_forward * 64;
			vecAngles.y = pMaw->v.angles.y;

			pTentacle[i] = NTF_CreateTentacle(NULL, vecOrigin, vecAngles, iValue, 135, bOnFloor);
			if(pTentacle[i])
				iMade++;
		}

		if(iMade > 2)
		{
			sprintf(tString, "[NEOTF] ntfsv_create <ntf_tentacle_maw> Origin (%d %d %d).",
				(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
			NTF_ServerLogCommand(NULL, tString);
		}
		else
		{
			for(i = 0; i <= 2; i++)
			{
				if(pTentacle[i])
					pTentacle[i]->v.health = -1;
			}
			NTF_ServerLogCommand(NULL, "[NEOTF] ERROR spawning Tentacle Maw.\n");
		}

		// The hub is always thrown away -- it only existed for the angles.
		pMaw->v.flags |= FL_KILLME;
		return;
	}

	// -------------------------------------------------------------------
	// ntf_xen_tree <x y z> <yaw>								@ 0007d950
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_xen_tree") && (Features2 & FEAT2_XENTREE) && Cmd_Argc() == 6)
	{
		if(UTIL_GetEntityCount("xen_tree") > 23)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Xen Tree limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		vecAngles = Vector(0, flYaw, 0);
		UTIL_MakeVectors(vecAngles);

		if(!NTF_SVCreateSurface(vecOrigin, -4096, 94, Vector(32, 32, 188), vecSurface, vecNormal))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place Xen Tree from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		// The xen tree has no NTF_Create* helper -- it is spawned inline.
		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("xen_tree"));
		pEnt->v.spawnflags |= 0x40000000;
		pEnt->v.angles = vecAngles;
		pEnt->v.origin = vecSurface;
		m_DispatchSpawn(pEnt);
		NEOFLAG(pEnt, 3);
		if(!pEnt)
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_xen_tree> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_item_weapon <x y z> <team> <weapon> <respawn> <onfloor>
	//															@ 0007e0a0
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_item_weapon") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 9)
	{
		if(UTIL_GetEntityCount("ntf_item_weapon") > 11)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);

		// NOTE: unlike every other item this one does NOT clamp the dropped
		// z back to the requested z, so a floor above the requested spot
		// raises the weapon. Reproduced.
		vecSurface = vecOrigin;
		if(bOnFloor)
			vecSurface.z = UTIL_FloorZ(vecOrigin) + 2;

		if(!UTIL_CheckBox(vecSurface + Vector(0, 0, 32), Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_weapon\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 1, 18);
		flRespawn = NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 10, 300);

		if(!NTF_MapWeapon(NULL, vecSurface, vecAngles, iTeam, iValue, flRespawn))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_weapon> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_item_weaponbox <x y z> <team> <bits> <respawn> <onfloor>
	//															@ 0007e920
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_item_weaponbox") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 9)
	{
		CBaseEntity *pCEnt = NULL;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_weaponbox")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 11)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max WeaponBox limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_weaponbox\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 262143);
		flRespawn = NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 10, 300);

		if(!NTF_WeaponBox(NULL, vecSurface, vecAngles, iTeam, iValue, flRespawn))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_weaponbox> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// The five NTF_ItemCreate pickups, in the order the binary tests them.
	// Each is a full copy of the same arm in the .so -- same population
	// count, same origin handling, same placement test, same two console
	// lines -- differing only in the netname, the NTF_ITEM selector, and
	// the two clamps on <duration> and <respawn>:
	//
	//   ntf_item_quad     <x y z> <team> <5..30>  <30..300> <onfloor>  @ 0007f210
	//   ntf_item_invul    <x y z> <team> <5..30>  <30..300> <onfloor>  @ 0007fb40
	//   ntf_item_invis    <x y z> <team> <5..30>  <30..300> <onfloor>  @ 00080470
	//   ntf_item_airtank  <x y z> <team> <5..30>  <30..300> <onfloor>  @ 00080da0
	//   ntf_item_antidote <x y z> <health 0..100> <5..300>  <onfloor>  @ 000816d0
	//
	// Every one of the five branches to the SAME limit-exceeded tail at
	// 00081752 (`jg loc_81752` at 0007F290 / 0007FBC0 / 000804F0 /
	// 00080E20 / 00081750), so the "Max Map Powerup limit reached" pair is
	// shared -- it is written out per arm here only because the binary's
	// SERVER_PRINT/UTIL_LogPrintf pair at 00081755/00081764 is reached
	// identically from all five.
	//
	// The population loops all `break` on a dead private-data pointer
	// rather than skipping it (0008172E `jnz loc_8174D`, i.e. bail out of
	// the count entirely), so a removed entity earlier in the chain makes
	// the count come out short and the limit effectively unenforceable.
	// That is the binary's behaviour and is reproduced deliberately.
	// -------------------------------------------------------------------

	// ntf_item_quad											@ 0007f210
	if(FStrEq(Cmd_Argv(1), "ntf_item_quad") && (Features2 & FEAT2_MAPPOWERUP)
		&& Cmd_Argc() == 9)
	{
		CBaseEntity	*pCEnt = NULL;
		float		flDuration;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_quad")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;					// 0008172E-style bail-out, not a skip
			iCount++;
		}
		if(iCount > 31)					// 0007F28D `cmp edi, 1Fh`
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		// 0007F5DF UTIL_FloorZ, 0007F5E4 `fadd flt_13434C` (20.0); box is
		// checked 32 above the spot, 32x32x64.
		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_quad\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		flDuration = (float)(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 5, 30);
		flRespawn  = (float)(int)NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 30, 300);

		if(!NTF_ItemCreate(NULL, NTF_ITEM_QUAD, vecSurface, vecAngles, iTeam,
			flDuration, flRespawn, bOnFloor))				// 0007F9E2, selector 0
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_quad> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// ntf_item_invul											@ 0007fb40
	if(FStrEq(Cmd_Argv(1), "ntf_item_invul") && (Features2 & FEAT2_MAPPOWERUP)
		&& Cmd_Argc() == 9)
	{
		CBaseEntity	*pCEnt = NULL;
		float		flDuration;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_invul")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_invul\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		flDuration = (float)(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 5, 30);
		flRespawn  = (float)(int)NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 30, 300);

		if(!NTF_ItemCreate(NULL, NTF_ITEM_INVUL, vecSurface, vecAngles, iTeam,
			flDuration, flRespawn, bOnFloor))				// 00080312, selector 1
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_invul> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// ntf_item_invis											@ 00080470
	if(FStrEq(Cmd_Argv(1), "ntf_item_invis") && (Features2 & FEAT2_MAPPOWERUP)
		&& Cmd_Argc() == 9)
	{
		CBaseEntity	*pCEnt = NULL;
		float		flDuration;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_invis")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_invis\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		flDuration = (float)(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 5, 30);
		flRespawn  = (float)(int)NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 30, 300);

		if(!NTF_ItemCreate(NULL, NTF_ITEM_INVIS, vecSurface, vecAngles, iTeam,
			flDuration, flRespawn, bOnFloor))				// 00080C42, selector 2
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_invis> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// ntf_item_airtank											@ 00080da0
	//
	// NOTE: the CONSOLE side clamps the airtank duration to 5..30
	// (00081351 `fld flt_134320` = 30.0, 0008135A `fld flt_134354` = 5.0,
	// call at 00081413). The admin-command side clamps the same argument to
	// 60; the two paths genuinely disagree and this is the console number.
	if(FStrEq(Cmd_Argv(1), "ntf_item_airtank") && (Features2 & FEAT2_MAPPOWERUP)
		&& Cmd_Argc() == 9)
	{
		CBaseEntity	*pCEnt = NULL;
		float		flDuration;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_airtank")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)					// 00080E1D `cmp edi, 1Fh`
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_airtank\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		flDuration = (float)(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 5, 30);
		flRespawn  = (float)(int)NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 30, 300);

		if(!NTF_ItemCreate(NULL, NTF_ITEM_AIRTANK, vecSurface, vecAngles, iTeam,
			flDuration, flRespawn, bOnFloor))				// 00081572, selector 3
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_airtank> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// ntf_item_antidote										@ 000816d0
	//
	// The only one of the five whose second argument is not a duration:
	// it is the antidote's health, clamped 0..100 (00081CAA pushes the
	// float 0 immediate, 00081CA1 `fld flt_134358` = 100.0, call at
	// 00081D5C), and its respawn floor is 5 rather than 30 (00081D9E
	// `fld flt_134354` = 5.0, call at 00081E62).
	if(FStrEq(Cmd_Argv(1), "ntf_item_antidote") && (Features2 & FEAT2_MAPPOWERUP)
		&& Cmd_Argc() == 9)
	{
		CBaseEntity	*pCEnt = NULL;
		float		flHealth;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_item_antidote")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)					// 0008174D `cmp edi, 1Fh`
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Powerup limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 359), 0);
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_item_antidote\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		flHealth  = (float)(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 100);
		flRespawn = (float)(int)NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 5, 300);

		if(!NTF_ItemCreate(NULL, NTF_ITEM_ANTIDOTE, vecSurface, vecAngles, iTeam,
			flHealth, flRespawn, bOnFloor))					// 00081EC2, selector 4
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_item_antidote> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_speedball <x y z> <yaw> <team> <respawn> <onfloor>	@ 00082220
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_speedball") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 9)
	{
		CBaseEntity *pCEnt = NULL;

		iCount = 0;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_speedball")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Map Speedball limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		vecAngles = Vector(0, flYaw, 0);
		bOnFloor = strtol(Cmd_Argv(8), NULL, 10) != 0;
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 36, 36, Vector(32, 32, 72)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_speedball\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 4);
		flRespawn = NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 10, 300);

		if(!NTF_CreateSpeedBall(NULL, vecSurface, vecAngles, iTeam, flRespawn))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_speedball> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_ammopack2 / neotf_ammopack2 <x y z> <yaw> <health> <armor>
	//     <gren1> <gren2> <detpack> <shells> <cells> <nails> <rockets>
	//     <team> <delay> <onfloor>								@ 00083240
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_ammopack2") || FStrEq(Cmd_Argv(1), "neotf_ammopack2"))
	{
		CBaseEntity *pCEnt;

		if(!(Features2 & FEAT2_MAPWEAPON) || Cmd_Argc() != 18)
			return;

		iCount = 0;
		iMine = 0;
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByString(pCEnt, "netname", "ntf_ammopack")) != NULL)
		{
			if(FNullEnt(pCEnt->pev))
				break;
			iCount++;
		}
		if(iCount > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Ammo Pack limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(5)), 0, 360);
		vecAngles = Vector(0, flYaw, 0);
		bOnFloor = strtol(Cmd_Argv(17), NULL, 10) != 0;
		vecSurface = vecOrigin;

		if(!NTF_SVCreateItemSpot(vecSurface, bOnFloor, 20, 32, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_ammopack\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		if(!NTF_SpawnAmmoPack(NULL, vecSurface, vecAngles,
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6),  NULL, 10), -100, 100),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(7),  NULL, 10), -300, 300),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(8),  NULL, 10), -4, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(9),  NULL, 10), -4, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(10), NULL, 10), 0, 1) != 0,
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(11), NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(12), NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(13), NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(14), NULL, 10), -50, 50),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(15), NULL, 10), 0, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(16), NULL, 10), 10, 3600)))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_ammopack> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_tanklaser <x y z> <team> <takedamage>				@ 00083f60
	// ntf_tank      <x y z> <team> <takedamage>				@ 00084720
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_tanklaser") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 7)
	{
		if(UTIL_GetEntityCount("func_tanklaser") > 7)
			return;
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		if(!NTF_SVCreateSurface(vecOrigin, -4096, 16, Vector(32, 32, 16), vecSurface, vecNormal))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place TankLaser from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam  = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 4);

		if(!NTF_CreateTankLaserGroup(NULL, vecSurface, iTeam, iValue != 0))
		{
			// No log line on this one -- console only. The binary's own
			// message has no "[NEOTF] " prefix either.
			SERVER_PRINT("ERROR spawning TankLaser.\n");
			return;
		}

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_tanklaser> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	if(FStrEq(Cmd_Argv(1), "ntf_tank") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 7)
	{
		if(UTIL_GetEntityCount("func_tank") > 7)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Tank limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		if(!NTF_SVCreateSurface(vecOrigin, -4096, 16, Vector(32, 32, 16), vecSurface, vecNormal))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place Tank from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam  = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 4);

		if(!NTF_CreateTankGroup(NULL, vecSurface, iTeam, iValue != 0))
		{
			SERVER_PRINT("[NEOTF] ERROR spawning Tank.\n");
			return;
		}

		// Unlike the tanklaser arm just above (000841B4, which does carry the
		// prefix), the tank arm's log line has no "[NEOTF] " on it: the
		// literal pushed at 00084974 is aNtfsvCreateNtf_1 @ 00133F40,
		// "ntfsv_create <ntf_tank> Origin (%d %d %d)." exactly.
		sprintf(tString, "ntfsv_create <ntf_tank> Origin (%d %d %d).",
			(int)vecSurface.x, (int)vecSurface.y, (int)vecSurface.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_teleport_pair <ex ey ez> <xx xy xz> <yaw> <team>		@ 00085100
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_teleport_pair") && Cmd_Argc() == 10)
	{
		int iContents;

		if(UTIL_GetEntityCount("info_teleport_destination") > 11)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Teleport pair limit reached.\n");
			return;
		}

		vecOrigin.x = (float)strtol(Cmd_Argv(2), NULL, 10);
		vecOrigin.y = (float)strtol(Cmd_Argv(3), NULL, 10);
		vecOrigin.z = (float)strtol(Cmd_Argv(4), NULL, 10);
		vecExit.x   = (float)strtol(Cmd_Argv(5), NULL, 10);
		vecExit.y   = (float)strtol(Cmd_Argv(6), NULL, 10);
		vecExit.z   = (float)strtol(Cmd_Argv(7), NULL, 10);

		iContents = UTIL_PointContents(vecOrigin);
		if(iContents == CONTENTS_SOLID || iContents == CONTENTS_SKY)
		{
			sprintf(tString, "[NEOTF] Co-ord Error in ntfsv_create() : Tele Entrance (%d %d %d) is in solid/sky geometry.\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iContents = UTIL_PointContents(vecExit);
		if(iContents == CONTENTS_SOLID || iContents == CONTENTS_SKY)
		{
			sprintf(tString, "[NEOTF] Co-ord Error in ntfsv_create() : Tele Exit (%d %d %d) is in solid/sky geometry.\n",
				(int)vecExit.x, (int)vecExit.y, (int)vecExit.z);
			NTF_SVCreateFail(tString);
			return;
		}

		if((vecOrigin - vecExit).Length() < 128)
		{
			// The format string wants six numbers and the binary only ever
			// passes three; the exit co-ords printed are whatever was left
			// in the argument registers. Reproduced by passing the exit.
			sprintf(tString, "[NEOTF] Co-ord Error in ntfsv_create(): Entrance (%d %d %d), Exit (%d %d %d) are too close.\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z,
				(int)vecExit.x, (int)vecExit.y, (int)vecExit.z);
			NTF_SVCreateFail(tString);
			return;
		}

		flYaw = NTF_SetInputLimits((float)atof(Cmd_Argv(8)), 0, 360);
		iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(9), NULL, 10), 0, 4);
		vecAngles = Vector(0, flYaw, 0);

		if(!NTF_CreateTeleportPair(vecOrigin, vecExit, vecAngles, iTeam))
			return;

		sprintf(tString, "ntfsv_create <ntf_teleport> Entrance (%d %d %d), Exit (%d %d %d).",
			(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z,
			(int)vecExit.x, (int)vecExit.y, (int)vecExit.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// -------------------------------------------------------------------
	// ntf_restock <x y z> <team> <kind 0..127> <respawn>		@ 00085930
	// -------------------------------------------------------------------
	if(FStrEq(Cmd_Argv(1), "ntf_restock") && Cmd_Argc() == 8)
	{
		if(UTIL_GetEntityCount("ntf_restock") > 31)
		{
			NTF_SVCreateFail("[NEOTF] ERROR in ntfsv_create(): Max Restock Item limit reached.\n");
			return;
		}
		if(!NTF_SVCreateOrigin(vecOrigin))
			return;

		// No floor drop and no lift: the box is checked at the origin.
		if(!UTIL_CheckBox(vecOrigin, Vector(32, 32, 64)))
		{
			sprintf(tString, "[NEOTF] Spawn Co-ord Error: Can't place \"ntf_restock\" from Origin (%d %d %d).\n",
				(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
			NTF_SVCreateFail(tString);
			return;
		}

		iTeam  = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), 0, 4);
		iValue = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6), NULL, 10), 0, 127);
		flRespawn = NTF_SetInputLimits((float)atof(Cmd_Argv(7)), 10, 300);

		if(!NTF_AmmoRestock(NULL, vecOrigin, iTeam, iValue, flRespawn))
			return;

		sprintf(tString, "[NEOTF] ntfsv_create <ntf_restock> Origin (%d %d %d).",
			(int)vecOrigin.x, (int)vecOrigin.y, (int)vecOrigin.z);
		NTF_ServerLogCommand(NULL, tString);
		return;
	}

	// Silence "set but not used" on the locals only some arms touch.
	(void)pEnt;
	(void)iMine;
	(void)tName;
}

//-----------------------------------------------------------------------------
// Registration. NeoTFRegisterCommands @ 000870e4 does this with
// pfnAddServerCommand; the names come from cmds_server.txt.
//-----------------------------------------------------------------------------
void NTF_SVRegisterConsoleCommands(void)
{
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_command",   NTF_SVConCommand);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_create",    NTF_SVConCreate);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_csay",      NTF_SVConCsay);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_exec",      NTF_SVConExecPlayer);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_execall",   NTF_SVConExecAll);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_execteam",  NTF_SVConExecTeam);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_removeent", NTF_SVConRemoveEnt);
	(*g_engfuncs.pfnAddServerCommand)("ntfsv_teamlist",  NTF_SVConTeamList);
}
