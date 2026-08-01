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
extern float NTF_AutoTeamDelay;     // unk_60248C: teamlist is refused until now

// PlayerList is 5248 bytes == 32 records of 164. Record layout used by
// ntfsv_teamlist: +0 edict_t *, +4 name[32], +36 authid[...]. Declared as a
// byte blob because the owning subsystem has not published the struct yet.
#define NTF_PLAYERLIST_STRIDE   164
#define NTF_PLAYERLIST_MAX      32
extern unsigned char PlayerList[NTF_PLAYERLIST_MAX * NTF_PLAYERLIST_STRIDE];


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

			if(vecColor == g_vecZero)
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

//-----------------------------------------------------------------------------
// ntfsv_create <entity> <origin xyz> [...]                       @ 0007b6a0
//
// NOT PORTED. This is a ~3000-line second-level dispatcher that spawns 19
// different NeoTF map entities:
//
//   ntf_cycler          ntf_barnacle        ntf_tentacle      ntf_tentacle_maw
//   ntf_xen_tree        ntf_item_weapon     ntf_item_weaponbox
//   ntf_item_quad       ntf_item_invul      ntf_item_invis    ntf_item_airtank
//   ntf_item_antidote   ntf_speedball       ntf_ammopack2 (aka neotf_ammopack2)
//   ntf_tanklaser       ntf_tank            ntf_teleport_pair ntf_restock
//
// The item_tfgoal spawn helpers this needs -- infotfgoal_t, NTF_Init_ITG,
// NTF_Set_ITG_KeyVal, NTF_SetUseITG, NTF_SetTouchITG, NTF_CreateITG -- are now
// ported in ntf_admin.cpp/.h, so that half is no longer a blocker. What is
// still missing is the per-entity caps enforced by UTIL_GetEntityCt* and the
// 19 NTF_Create* entity spawners. Port it alongside those; the per-entity
// argument order is fully documented in docs/ntf_admin_commands.txt.
//-----------------------------------------------------------------------------
void NTF_SVConCreate(void)
{
	SERVER_PRINT("[NEOTF] ntfsv_create is not implemented in this build.\n");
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
