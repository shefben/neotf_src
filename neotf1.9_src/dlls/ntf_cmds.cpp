//=============================================================================
// ntf_cmds.cpp -- NeoTF 1.9.0 client-command dispatcher and the per-command
//                 handlers that hang off it.
//
// Ported from the shipped NeoTF_i486.so (1.9.0, ELF32, not stripped). Every
// function carries the binary address it was recovered from.
//
// The dispatcher is NeoTFClientCommand @ 000F6648 (0x9A45 == 39493 bytes). It
// is NOT the 1.1 function of the same name: 1.9 rewrote it into a per-class
// switch followed by a long tail of feature-gated arms. This file replaces the
// 1.1 body that used to live in neotf.cpp.
//
// Offsets are derived, never guessed. `edict_t *x; x + N` is edict-relative and
// the entvars offset is N - 128 (edict_t::v sits at +128 with MAX_ENT_LEAFS 48).
// A double deref `*(_DWORD *)pCEnt + N` is already an entvars offset.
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
#include "ntf_specials.h"
#include "ntf_trails.h"
#include "ntf_multigun.h"
#include "ntf_admin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//-----------------------------------------------------------------------------
// Declarations this TU needs that no header in the tree carries yet. Every
// prototype below is taken from the GCC 2.95 mangled symbol in the .so, so the
// argument types are exact; return types are not encoded by the mangling and
// are read from the epilogue.
//
// !!! The handlers marked "NOT PORTED" are called by NeoTFClientCommand and are
// still missing from this source tree. They are declared, not stubbed --
// scratchpad\linkcheck.bat is what names them for whoever picks them up.
//-----------------------------------------------------------------------------

// Llama cage subsystem (owner: llama/cage group).
extern void  NeoTFCageLlama(edict_t *pEntity, CBaseEntity *pCage);      // MISSING CALLEE
extern char *NeoTFLlamaPortUsage(void);                                 // MISSING CALLEE

// The help-page renderer NeoTFHelp dispatches into.
extern void  NeoTFDisplayHelp(edict_t *pEntity, int iPage);             // defined in neotf.cpp

// Handlers this file owns.
int   NTF_IsClassChangeCMD(char *pszCmd);                               // 000B26C4
bool  NeoTFTimeleft(edict_t *pEntity);                                  // 00112B30
bool  NeoTFDate(edict_t *pEntity);                                      // 00112E78
bool  NTF_Llamasound(edict_t *pEntity);                                 // 0011409C
int   NeoTFLlamaPort(edict_t *pEntity);                                 // 000905BC
void  NeoTFRemoteDeployElvis(edict_t *pEntity);                         // 0008DD00
void  NeoTFDiscoBall(edict_t *pEntity);                                 // 0009650C
void  NeoTFDiscoBall2(edict_t *pEntity);                                // 000967B4
void  NeoTFJetpack(edict_t *pEntity);                                   // 00095D04
void  NTF_DeployHWPowerUp(edict_t *pEntity);                            // 000CE34C
void  NTF_FlareDeploy(edict_t *pEntity);                                // 001185F4
int   NeoTFHelp(edict_t *pEntity);                                      // 000B9D98
void  NeoTFMarkerDeploy(edict_t *pEntity);                              // 000B5E40
void  NeoTFMortarBuild(edict_t *pEntity);                               // 000B5774
void  NeoTFAirPodDeploy(edict_t *pEntity);                              // 000C3138
void  NeoTFBouncePadDeploy(edict_t *pEntity);                           // 000B270C

// Handlers NeoTFClientCommand calls that are NOT PORTED yet.
extern void  NeoTFMortarMissileDeploy(edict_t *pEntity);                // 000B64AC
extern void  NeoTFLadderDeploy(edict_t *pEntity);                       // 000C0A78
extern void  NeoTFRemoteDeploy(edict_t *pEntity);                       // 0008A4E8
extern void  NeoTFDeploySAMLauncher(edict_t *pEntity);                  // 000B3AF0
extern bool  NeoTFLLamaCageBuild(edict_t *pEntity);                     // 0008E644

//-----------------------------------------------------------------------------
// Two module-scope floats that live inside the 1116-byte .bss object the symbol
// table calls "MapStart" (0x00602460). NeoTFJetpack is the only reader of
// either; the writers are elsewhere and are not ported yet, so they are defined
// here (non-static, so the writers can extern them once they land).
//
//   0x0060248C  the "no jetpack before this time" stamp. Written by
//               NeoTFDispatchSpawn @00101C8A (and read at 00095DB5).
//   0x00602490  the round-over timestamp. Written by NeoTFRoundOver @0010F251
//               (and read at 00095DCB). Jetpack refuses for 30 s after it.
//
// The tree's `int MapStart` is only the first word of that object.
//-----------------------------------------------------------------------------
float NTF_JetpackNotBefore = 0;     // 0x0060248C
float NTF_RoundOverStamp   = 0;     // 0x00602490

// The command-word test the binary inlines at every arm: FStrEq(Cmd_Argv(0), x).
static bool ComW(const char *pszCmd)
{
	return FStrEq(Cmd_Argv(0), pszCmd) ? true : false;
}


//=============================================================================
//  SMALL HANDLERS
//=============================================================================

//-----------------------------------------------------------------------------
// NTF_IsClassChangeCMD @ 000B26C4  (mangled __FPc -- char *, not const char *)
//
// True when the issued word is one of the twelve TFC class-select commands.
// The loop walks TFC_Classes in 20-byte (5 pointer) steps for indices 0..11 and
// stops at the first match, so it covers "spectate" .. "civilian" inclusive.
//-----------------------------------------------------------------------------
int NTF_IsClassChangeCMD(char *pszCmd)
{
	int i;
	int bFound = 0;

	for(i = 0; i <= 11; i++)
	{
		if(!strcmp(pszCmd, TFC_Classes[5 * i]))
			bFound = 1;
		if(bFound)
			break;
	}

	return bFound;
}

//-----------------------------------------------------------------------------
// NeoTFTimeleft @ 00112B30
//
// "voxtime" / "neotime", either as a console command with no arguments or as a
// single word inside a say / say_team. Both forms require a real playerclass
// (0..11). Throttled through EntTimes[].NextHudMessage (EntTimes+0x4C) by
// ntf_vox_interval, clamped to 30..300 s.
//
// Polarity at 00112CA1: fld [EntTimes+0x4C] / fcomp gpGlobals->time /
// and ah,45h / dec ah / cmp ah,40h / jnb  ==  "jump when stamp > time".
//-----------------------------------------------------------------------------
bool NeoTFTimeleft(edict_t *pEntity)
{
	int  iInterval;
	char tString[132];

	iInterval = (int)NTF_SetCvarLimits("ntf_vox_interval", 30.0, 300.0);

	bool bWanted = false;

	if((FStrEq(Cmd_Argv(0), "say") || FStrEq(Cmd_Argv(0), "say_team"))
	   && Cmd_Argc() == 2
	   && pEntity->v.playerclass >= 0 && pEntity->v.playerclass <= 11)
	{
		if(strstr(Cmd_Args(), "voxtime") || strstr(Cmd_Args(), "neotime"))
			bWanted = true;
	}
	else if(FStrEq(Cmd_Argv(0), "voxtime") || FStrEq(Cmd_Argv(0), "neotime"))
	{
		if(Cmd_Argc() == 1
		   && pEntity->v.playerclass >= 0 && pEntity->v.playerclass <= 11)
			bWanted = true;
	}

	if(!bWanted)
		return false;

	if(EntTimes[ENTINDEX(pEntity)].NextHudMessage > gpGlobals->time)
	{
		sprintf(tString, "> It's been less than %d seconds from the last date/time check\n",
		        iInterval);
		NeoTFNoSpamTalkEntity(pEntity, tString);
	}
	else
	{
		NeoTFLogCommand(pEntity, "Voxtime");
		NTF_ShowTimeleft(pEntity);
		EntTimes[ENTINDEX(pEntity)].NextHudMessage = iInterval + gpGlobals->time;
	}

	return true;
}

//-----------------------------------------------------------------------------
// NeoTFDate @ 00112E78
//
// Byte-for-byte the same shape as NeoTFTimeleft with "serverdate"/"neodate" and
// NTF_ShowDate, and it shares the EntTimes+0x4C throttle slot and the same
// ntf_vox_interval limits.
//-----------------------------------------------------------------------------
bool NeoTFDate(edict_t *pEntity)
{
	int  iInterval;
	char tString[132];

	iInterval = (int)NTF_SetCvarLimits("ntf_vox_interval", 30.0, 300.0);

	bool bWanted = false;

	if((FStrEq(Cmd_Argv(0), "say") || FStrEq(Cmd_Argv(0), "say_team"))
	   && Cmd_Argc() == 2
	   && pEntity->v.playerclass >= 0 && pEntity->v.playerclass <= 11)
	{
		if(strstr(Cmd_Args(), "serverdate") || strstr(Cmd_Args(), "neodate"))
			bWanted = true;
	}
	else if(FStrEq(Cmd_Argv(0), "serverdate") || FStrEq(Cmd_Argv(0), "neodate"))
	{
		if(Cmd_Argc() == 1
		   && pEntity->v.playerclass >= 0 && pEntity->v.playerclass <= 11)
			bWanted = true;
	}

	if(!bWanted)
		return false;

	if(EntTimes[ENTINDEX(pEntity)].NextHudMessage > gpGlobals->time)
	{
		sprintf(tString, "> It's been less than %d seconds from the last date/time check\n",
		        iInterval);
		NeoTFNoSpamTalkEntity(pEntity, tString);
	}
	else
	{
		NeoTFLogCommand(pEntity, "Neodate");
		NTF_ShowDate(pEntity);
		EntTimes[ENTINDEX(pEntity)].NextHudMessage = iInterval + gpGlobals->time;
	}

	return true;
}

//-----------------------------------------------------------------------------
// NTF_Llamasound @ 0011409C
//
// A llama's chat is replaced by one of three grunts. Returns true when the
// command was swallowed -- including the throttled case, which is why the
// dispatcher's "return 1" hides a llama's chat entirely for 3 seconds.
//
// Polarity at 0011414A: fld [EntTimes+0x58] / fcomp time / and ah,45h / jnz
// == "fall through (return true) when stamp > time".
//
// The "play sound/..." console command is pushed to EVERY connected player
// (or to the speaker's team only, for say_team) with NeoTFExecClientCommand.
//-----------------------------------------------------------------------------
bool NTF_Llamasound(edict_t *pEntity)
{
	char szSay[256];
	char szCmd[256];
	int  i;

	if(!FStrEq(Cmd_Argv(0), "say") && !FStrEq(Cmd_Argv(0), "say_team"))
		return false;

	if(Cmd_Argc() <= 1)
		return false;

	if(!EntInfo2[ENTINDEX(pEntity)].Llama)
		return false;

	if(EntTimes[ENTINDEX(pEntity)].LastLlamaSound > gpGlobals->time)
		return true;

	szSay[0] = '\0';
	szCmd[0] = '\0';

	int bTeamOnly = 0;

	switch(RANDOM_LONG(0, 2))
	{
		case 0:
			sprintf(szSay, "Ooorgle!");
			sprintf(szCmd, "play sound/neotf/ooorgle.wav\n");
			break;
		case 1:
			sprintf(szSay, "Bleeeat!");
			sprintf(szCmd, "play sound/neotf/bleeeat.wav\n");
			break;
		case 2:
			sprintf(szSay, "Brawwrr!");
			sprintf(szCmd, "play sound/neotf/brawwrr.wav\n");
			break;
	}

	if(FStrEq(Cmd_Argv(0), "say_team"))
		bTeamOnly = 1;

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		edict_t *pPlayer = INDEXENT(i);

		if(!pPlayer)
			continue;
		if(!pPlayer->v.netname)
			continue;
		if(bTeamOnly && pPlayer->v.team != pEntity->v.team)
			continue;

		NeoTFExecClientCommand(pPlayer, szCmd);
		ALERT(at_console, "Command Executed.\n");
	}

	UTIL_HostSay(pEntity, bTeamOnly, szSay);
	EntTimes[ENTINDEX(pEntity)].LastLlamaSound = gpGlobals->time + 3.0;

	return true;
}

//-----------------------------------------------------------------------------
// NeoTFLlamaPort @ 000905BC
//
// "llamaport <player> [cagetype]". Returns 1 whenever the word matched, which
// is why NeoTFClientCommand early-outs on it.
//
// The cage classname is "ntf_llamacage" for type <= 1 and "ntf_llamacage%d"
// above that. The "already llamafied" test at 000907A2 is
// fldz / fld [EntTimes+0x98] / fucompp / and ah,44h / xor ah,0x40 / jnz, i.e.
// proceed only when EntTimes[].LlamaTime == 0.
//
// The find loop at 000907F1..0009081D is a single-iteration artifact of an
// inlined UTIL_FindEntityByClassname(NULL, ...) -- only the first cage is ever
// considered.
//-----------------------------------------------------------------------------
int NeoTFLlamaPort(edict_t *pEntity)
{
	char         szCage[64];
	char         tString[128];
	CBaseEntity *pCMe;
	CBaseEntity *pCCage;
	edict_t     *pPlayer;
	int          iType;

	if(!FStrEq(Cmd_Argv(0), "llamaport"))
		return 0;

	if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))
		return 1;

	strcpy(szCage, "ntf_llamacage");
	pCMe = CBaseEntity::Instance(pEntity);

	if(Cmd_Argc() <= 1)
	{
		ClientPrint(pCMe->pev, HUD_PRINTCONSOLE, NeoTFLlamaPortUsage());
		return 1;
	}

	pPlayer = UTIL_FindPlayer(Cmd_Argv(1));

	if(Cmd_Argc() > 2)
		iType = atoi(Cmd_Argv(2));
	else
		iType = 0;

	if(iType > 1)
		sprintf(szCage, "ntf_llamacage%d", iType);
	else
		strcpy(szCage, "ntf_llamacage");

	if(!pPlayer)
	{
		ClientPrint(pCMe->pev, HUD_PRINTCONSOLE, "Couldn't find a matching player.\n");
		ClientPrint(pCMe->pev, HUD_PRINTCONSOLE, NeoTFLlamaPortUsage());
		return 1;
	}

	pCCage = UTIL_FindEntityByClassname((CBaseEntity *)NULL, szCage);

	if(!pCCage)
	{
		sprintf(tString, "> Couldn't find any cages of type %s!\n", szCage);
		ClientPrint(pCMe->pev, HUD_PRINTCONSOLE, tString);
		return 1;
	}

	if(EntTimes[ENTINDEX(pPlayer)].LlamaTime != 0)
	{
		sprintf(tString, "> ABORTED: This player already llamafied.\n");
		ClientPrint(pCMe->pev, HUD_PRINTCONSOLE, tString);
		return 1;
	}

	NeoTFLogTriggerCommand(pEntity, "ntf_llamaport", pPlayer);
	NeoTFCageLlama(pPlayer, pCCage);
	sprintf(tString, "> Llama '%s' has been caged!\n", STRING(pPlayer->v.netname));
	ClientPrint(pCMe->pev, HUD_PRINTTALK, tString);

	return 1;
}

//-----------------------------------------------------------------------------
// NeoTFHelp @ 000B9D98
//
// Pure command-word -> help-page table. Every arm tail-calls NeoTFDisplayHelp,
// so the return value is NeoTFDisplayHelp's; NeoTFClientCommand discards it.
//
// Note the two collisions in the table, both present in the binary:
//   * "ntf_help_apache" and "ntf_help_remote_new" both map to page 14
//   * "ntf_help_server" is 13, tested AFTER apache
//-----------------------------------------------------------------------------
int NeoTFHelp(edict_t *pEntity)
{
	if(ComW("ntf_help") || ComW("helpme") || ComW("help"))
		{ NeoTFDisplayHelp(pEntity, 0); return 1; }

	if(ComW("ntf_help_general") || ComW("helpgeneral"))
		{ NeoTFDisplayHelp(pEntity, 1); return 1; }

	if(ComW("ntf_help_mg") || ComW("helpmg"))
		{ NeoTFDisplayHelp(pEntity, 2); return 1; }

	if(ComW("ntf_help_scout") || ComW("helpscout"))
		{ NeoTFDisplayHelp(pEntity, 4); return 1; }

	if(ComW("ntf_help_sniper") || ComW("helpsniper"))
		{ NeoTFDisplayHelp(pEntity, 5); return 1; }

	if(ComW("ntf_help_soldier") || ComW("helpsoldier"))
		{ NeoTFDisplayHelp(pEntity, 6); return 1; }

	if(ComW("ntf_help_demo") || ComW("ntf_help_demoman") || ComW("helpdemo"))
		{ NeoTFDisplayHelp(pEntity, 7); return 1; }

	if(ComW("ntf_help_medic") || ComW("helpmedic"))
		{ NeoTFDisplayHelp(pEntity, 8); return 1; }

	if(ComW("ntf_help_hwguy") || ComW("helphwguy"))
		{ NeoTFDisplayHelp(pEntity, 9); return 1; }

	if(ComW("ntf_help_pyro") || ComW("helppyro"))
		{ NeoTFDisplayHelp(pEntity, 10); return 1; }

	if(ComW("ntf_help_spy") || ComW("helpspy"))
		{ NeoTFDisplayHelp(pEntity, 11); return 1; }

	if(ComW("ntf_help_engineer") || ComW("helpengineer"))
		{ NeoTFDisplayHelp(pEntity, 12); return 1; }

	if(ComW("ntf_help_apache") || ComW("helpapache"))
		{ NeoTFDisplayHelp(pEntity, 14); return 1; }

	if(ComW("ntf_help_server") || ComW("helpserver"))
		{ NeoTFDisplayHelp(pEntity, 13); return 1; }

	if(ComW("ntf_help_remote_new") || ComW("helpremotenew"))
		{ NeoTFDisplayHelp(pEntity, 14); return 1; }

	if(ComW("ntf_help_remote_old") || ComW("helpremoteold"))
		{ NeoTFDisplayHelp(pEntity, 15); return 1; }

	if(ComW("ntf_help_remote") || ComW("helpremote"))
	{
		if((int)CVAR_GET_FLOAT("ntf_old_remotes"))
			{ NeoTFDisplayHelp(pEntity, 15); return 1; }
		{ NeoTFDisplayHelp(pEntity, 14); return 1; }
	}

	if(ComW("ntf_help_mortar") || ComW("helpmortar"))
		{ NeoTFDisplayHelp(pEntity, 16); return 1; }

	if(ComW("ntf_help_entity") || ComW("helpentity"))
		{ NeoTFDisplayHelp(pEntity, 3); return 1; }

	if(ComW("ntf_help_vars") || ComW("helpvars"))
		{ NeoTFDisplayHelp(pEntity, 17); return 1; }

	return 0;
}


//=============================================================================
//  ADMIN TOYS
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFRemoteDeployElvis @ 0008DD00
//
// "gargantua" / "ntf_elvis" -- an admin-only flying gargantua the caller then
// views through. The entity is created as a tf_gl_grenade and renamed, which is
// what gives it TFC's own grenade think/touch wiring.
//
// EntInfo2 +32 is the use counter here. neotf.h names that slot SamLevel (an
// inferred name from NeoTFUpgradeSAM / NTF_DeployHWPowerUp); this function is a
// third writer of the same slot and treats 0x7FFFFFFF as "refuse".
//-----------------------------------------------------------------------------
void NeoTFRemoteDeployElvis(edict_t *pEntity)
{
	edict_t *pElvis;

	if(!FStrEq(Cmd_Argv(0), "gargantua") && !FStrEq(Cmd_Argv(0), "ntf_elvis"))
		return;

	if(pEntity->v.deadflag)
		return;

	// 0008DD7C: cmp [EntInfo2+0x20], 0x7FFFFFFE / jg  --  refuse at INT_MAX.
	if(EntInfo2[ENTINDEX(pEntity)].SamLevel > 0x7FFFFFFE)
		return;

	if(!NeoTFIsAuthorized(pEntity, AUTH_ELVIS))
		return;

	if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_admincam"))
		return;

	NeoTFLogCommand(pEntity, "ntf_elvis");

	pElvis = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	m_DispatchSpawn(pElvis);
	pElvis->v.classname = MAKE_STRING("ntf_elvis");
	pElvis->v.movetype  = MOVETYPE_FLY;
	pElvis->v.origin    = pEntity->v.origin;
	pElvis->v.v_angle   = pEntity->v.v_angle;
	pElvis->v.angles    = pEntity->v.v_angle;

	UTIL_MakeVectors(pEntity->v.v_angle);
	pElvis->v.velocity  = gpGlobals->v_forward * 250;
	pElvis->v.avelocity = g_vecZero;
	pElvis->v.dmg       = 300;
	pElvis->v.fuser1    = 0;
	pElvis->v.owner     = pEntity;
	pElvis->v.effects  &= EF_LIGHT;             // 0008DF23: and [pev+280], 0x40
	pElvis->v.iuser1    = 0;
	pElvis->v.nextthink = gpGlobals->time + 0.1;

	SET_VIEW(pEntity, pElvis);
	SET_MODEL(pElvis, "models/garg.mdl");
	NEOFLAG(pElvis, 1);

	pElvis->v.frame         = 0;
	pElvis->v.framerate     = 1.0;
	pElvis->v.sequence      = 4;
	pElvis->v.controller[0] = 142;
	pElvis->v.controller[1] = 45;

	EntInfo2[ENTINDEX(pEntity)].SamLevel++;

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(ENTINDEX(pElvis));
		WRITE_SHORT(precached_models[PMDL_XSPARK4]);
		WRITE_BYTE(5000);       // 0008E007: push 1388h into WRITE_BYTE, verbatim
		WRITE_BYTE(4);
		WRITE_BYTE(255);
		WRITE_BYTE(190);
		WRITE_BYTE(0);
		WRITE_BYTE(128);
	MESSAGE_END();
}

//-----------------------------------------------------------------------------
// NeoTFDiscoBall @ 0009650C
//
// "discoball" plus its two teardown words. Capped at 100 live balls.
//
// The angle fiddling at 000965F4..00096642 is reproduced exactly as written:
// pitch and roll are zeroed, yaw gets +180, and when the result reaches 360 the
// binary writes -360 into angles.Z (not into yaw). That is what the code does.
//-----------------------------------------------------------------------------
void NeoTFDiscoBall(edict_t *pEntity)
{
	edict_t *pBall;

	if(FStrEq(Cmd_Argv(0), "discoball"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;

		if((int)UTIL_GetEntityCount("ntf_discoball") > 99)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Max Discoball limit reached.\n");
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_discoball");

		pBall = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pBall);

		pBall->v.origin   = pEntity->v.origin;
		pBall->v.angles.x = pEntity->v.v_angle.x;
		pBall->v.angles.y = pEntity->v.v_angle.y;
		pBall->v.angles.x = 0;
		pBall->v.angles.z = pEntity->v.v_angle.z;
		pBall->v.angles.z = 0;
		pBall->v.angles.y = pBall->v.angles.y + 180;
		if(pBall->v.angles.y >= 360)
			pBall->v.angles.z = -360;

		pBall->v.velocity   = g_vecZero;
		pBall->v.takedamage = DAMAGE_YES;
		pBall->v.max_health = 1000000;
		pBall->v.health     = 1000000;
		pBall->v.euser1     = pEntity;
		pBall->v.movetype   = MOVETYPE_TOSS;
		pBall->v.solid      = SOLID_BBOX;
		pBall->v.team       = pEntity->v.team;
		SET_MODEL(pBall, "models/ngrenade.mdl");
		pBall->v.renderamt  = 128;
		pBall->v.classname  = MAKE_STRING("ntf_discoball");
		pBall->v.rendermode = kRenderNormal;
		pBall->v.renderfx   = kRenderFxNone;
		NEOFLAG(pBall, 7);
		pBall->v.nextthink  = gpGlobals->time + 2.0;
	}

	if(ComW("neotf_kill_discoball") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;
		NTF_RemoveEntByOwner(pEntity, "ntf_discoball", "neotf_kill_discoball",
		                     REMOVE_BY_EUSER1);
	}

	if(ComW("neotf_killall_discoball") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;
		NTF_RemoveEnt(pEntity, "ntf_discoball", "neotf_killall_discoball");
	}
}

//-----------------------------------------------------------------------------
// NeoTFDiscoBall2 @ 000967B4
//
// Same as NeoTFDiscoBall with a 50-ball cap, the four fuser slots cleared, and
// a second invisible "ntf_discoball2_point" entity parked at the origin and
// hung off the ball's euser2.
//-----------------------------------------------------------------------------
void NeoTFDiscoBall2(edict_t *pEntity)
{
	edict_t *pBall;
	edict_t *pPoint;

	if(FStrEq(Cmd_Argv(0), "discoball2"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;

		if((int)UTIL_GetEntityCount("ntf_discoball2") > 49)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Max Discoball2 limit reached.\n");
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_discoball2");

		pBall = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pBall);

		pBall->v.origin   = pEntity->v.origin;
		pBall->v.angles.x = pEntity->v.v_angle.x;
		pBall->v.angles.y = pEntity->v.v_angle.y;
		pBall->v.angles.x = 0;
		pBall->v.angles.z = pEntity->v.v_angle.z;
		pBall->v.angles.z = 0;
		pBall->v.angles.y = pBall->v.angles.y + 180;
		if(pBall->v.angles.y >= 360)
			pBall->v.angles.z = -360;

		pBall->v.velocity   = g_vecZero;
		pBall->v.takedamage = DAMAGE_YES;
		pBall->v.max_health = 1000000;
		pBall->v.health     = 1000000;
		pBall->v.euser1     = pEntity;
		pBall->v.movetype   = MOVETYPE_TOSS;
		pBall->v.solid      = SOLID_BBOX;
		pBall->v.team       = pEntity->v.team;
		SET_MODEL(pBall, "models/ngrenade.mdl");
		pBall->v.renderamt  = 128;
		pBall->v.classname  = MAKE_STRING("ntf_discoball2");
		pBall->v.rendermode = kRenderNormal;
		pBall->v.renderfx   = kRenderFxNone;
		pBall->v.nextthink  = gpGlobals->time + 2.0;
		NEOFLAG(pBall, 7);

		pBall->v.fuser1 = 0;
		pBall->v.fuser2 = 0;
		pBall->v.fuser3 = 0;
		pBall->v.fuser4 = 0;

		pPoint = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pPoint);
		pPoint->v.classname  = MAKE_STRING("ntf_discoball2_point");
		pPoint->v.origin     = g_vecZero;
		pPoint->v.movetype   = MOVETYPE_TOSS;
		pPoint->v.solid      = SOLID_BBOX;
		pPoint->v.renderamt  = 0;
		pPoint->v.team       = pEntity->v.team;
		pPoint->v.rendermode = kRenderTransTexture;
		pPoint->v.renderfx   = kRenderFxNone;
		SET_MODEL(pPoint, "models/ngrenade.mdl");
		NEOFLAG(pPoint, 3);

		pBall->v.euser2 = pPoint;
	}

	if(ComW("neotf_kill_discoball2") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;
		NTF_RemoveEntByOwner(pEntity, "ntf_discoball2", "neotf_kill_discoball2",
		                     REMOVE_BY_EUSER1);
	}

	if(ComW("neotf_killall_discoball2") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return;
		NTF_RemoveEnt(pEntity, "ntf_discoball2", "neotf_killall_discoball2");
	}
}


//=============================================================================
//  CLASS SPECIALS
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFJetpack @ 00095D04  (pyro, gate FEAT_JETPACK)
//
// "jetpack" / "_special2" / "buildspecial". The jetpack is an invisible
// tf_nailgun_nail flying at the aim point; the player is launched after it.
//
// Two global time gates, both read from the .bss block the symbol table calls
// MapStart (see NTF_JetpackNotBefore / NTF_RoundOverStamp above):
//
//   00095DBD  fcom -- refuse while gpGlobals->time < NTF_JetpackNotBefore
//   00095DD3  fucomp/fcom -- and, when NTF_RoundOverStamp != 0, refuse while
//             NTF_RoundOverStamp + 30 > gpGlobals->time
//
// Distance polarity, both read from the listing:
//   00095F71  fcompp / and ah,45h / cmp ah,1 / jnz   -> require dist <  8000
//   00095F92  fcomp  / and ah,45h / jnz              -> require dist >  104
//   00096003  fcom   / and ah,5   / jnz              -> require armor >= cost
//-----------------------------------------------------------------------------
void NeoTFJetpack(edict_t *pEntity)
{
	Vector      vecSrc;
	Vector      vecEnd;
	Vector      vecHit;
	TraceResult tr;
	float       flDist;
	int         iArmor;
	edict_t    *pJet;
	char        szMsg[92];

	if(!FStrEq(Cmd_Argv(0), "jetpack")
	   && !FStrEq(Cmd_Argv(0), "_special2")
	   && !FStrEq(Cmd_Argv(0), "buildspecial"))
		return;

	if(pEntity->v.deadflag)
		return;

	if(EntInfo[ENTINDEX(pEntity)].JetpackOn)
		return;

	if(gpGlobals->time < NTF_JetpackNotBefore)
	{
		sprintf(szMsg, "> You have less than %d second(s) for Jetpack activation.\n",
		        (int)(NTF_JetpackNotBefore - gpGlobals->time) + 1);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	if(NTF_RoundOverStamp != 0 && (NTF_RoundOverStamp + 30.0) > gpGlobals->time)
	{
		sprintf(szMsg, "> You have less than %d second(s) for Jetpack activation.\n",
		        (int)((NTF_RoundOverStamp + 30.0) - gpGlobals->time) + 1);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_jetpack"))
		return;

	UTIL_MakeVectors(pEntity->v.v_angle);
	vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
	vecEnd = vecSrc + gpGlobals->v_forward * 8000;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

	vecHit = tr.vecEndPos;
	flDist = (vecHit - vecSrc).Length();

	if(flDist >= 8000)
		return;
	if(flDist <= 104)
		return;

	iArmor = (int)NTF_SetCvarLimits("ntf_jetpack_armor", 5, 50);
	if(pEntity->v.armorvalue < iArmor)
		return;

	pEntity->v.armorvalue -= iArmor;

	pJet = CREATE_NAMED_ENTITY(MAKE_STRING("tf_nailgun_nail"));
	m_DispatchSpawn(pJet);
	pJet->v.classname = MAKE_STRING("ntf_jetpack");
	pJet->v.movetype  = MOVETYPE_FLY;
	pJet->v.origin    = vecSrc;
	pJet->v.v_angle   = pEntity->v.v_angle;
	pJet->v.angles    = pEntity->v.v_angle;

	UTIL_MakeVectors(pEntity->v.v_angle);
	pJet->v.velocity   = gpGlobals->v_forward * 1984;
	pJet->v.avelocity  = g_vecZero;
	pJet->v.vuser1     = vecHit;
	pJet->v.fuser1     = gpGlobals->time + 1.5;
	pJet->v.owner      = pEntity;
	pJet->v.solid      = SOLID_TRIGGER;
	pJet->v.dmg        = 0;
	pJet->v.renderamt  = 0;
	pJet->v.effects   &= EF_NODRAW;         // 000961xx: and [pev+280], 0x80
	pJet->v.rendermode = kRenderTransColor;
	pJet->v.renderfx   = kRenderFxNone;
	NEOFLAG(pJet, 1);

	if(pEntity->v.flags & FL_ONGROUND)
		pEntity->v.flags &= ~FL_ONGROUND;

	if(NeoTFIsFlagCarrier(pEntity))
	{
		pEntity->v.velocity = gpGlobals->v_forward * 672;
		szMsg[0] = '\0';
		sprintf(szMsg, "..Flags sure are HEAVY...\n");
		ClientPrint(&pEntity->v, HUD_PRINTCENTER, szMsg);
		NeoTFLogCommand(pEntity, "ntf_jetpack_while_carrying_flag");
	}
	else
	{
		pEntity->v.velocity = gpGlobals->v_forward * 896;
	}

	pEntity->v.avelocity = g_vecZero;
	pJet->v.nextthink    = gpGlobals->time + 0.1;

	EntInfo[ENTINDEX(pEntity)].JetpackOn = 1;

	EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "doors/doormove2.wav", 1.0, 0.8, 0, 100);

	MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pEntity);
		WRITE_STRING("item_longjump");
	MESSAGE_END();
}

//-----------------------------------------------------------------------------
// NTF_DeployHWPowerUp @ 000CE34C  (hwguy, gate FEAT2_POWERUP)
//
// "powerup" / "_special2" -- lobs a battery-shaped powerup for 50 cells. Two
// per player (EntInfo2[].UsedPowerUp <= 1 to build, > 1 to be told off).
//
// 000CE3F4  fld time / fcomp [EntTimes+0x94] / and ah,45h / cmp ah,1 / jnz
//           -> the message runs when time < NextBuild.
// 000CE513  fucompp / and ah,44h / xor ah,0x40 / jnz  -> require flFraction==1.
//-----------------------------------------------------------------------------
void NTF_DeployHWPowerUp(edict_t *pEntity)
{
	int         iIndex;
	Vector      vecEnd;
	TraceResult tr;
	edict_t    *pUp;
	char        szMsg[128];

	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "powerup") || FStrEq(Cmd_Argv(0), "_special2"))
	   && !pEntity->v.deadflag
	   && EntInfo2[iIndex].UsedPowerUp <= 1)
	{
		if(gpGlobals->time < EntTimes[iIndex].NextBuild)
		{
			sprintf(szMsg, "> You have less than %d second(s) for next PowerUp deployment.\n",
			        (int)(EntTimes[iIndex].NextBuild - gpGlobals->time) + 1);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		if(NeoTFNoBuild(pEntity))
			return;

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecEnd = pEntity->v.origin
		         + Vector(gpGlobals->v_forward.x * 64, gpGlobals->v_forward.y * 64, 0);
		UTIL_TraceLine(pEntity->v.origin, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)
			return;

		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))
			return;

		if(CurrAmmo[iIndex][NTFA_CELLS] <= 49)
		{
			sprintf(szMsg, "> You need %d Cells to build this.\n", 50);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_powerup");
		NTF_AdjustPlayerCellAmmo(pEntity, -50);

		pUp = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pUp);

		pUp->v.origin   = tr.vecEndPos;
		pUp->v.angles.x = pEntity->v.v_angle.x;
		pUp->v.angles.y = pEntity->v.v_angle.y;
		pUp->v.angles.x = 0;
		pUp->v.angles.z = pEntity->v.v_angle.z;
		pUp->v.angles.z = 0;

		UTIL_MakeVectors(pEntity->v.v_angle);
		pUp->v.velocity   = pEntity->v.velocity * 0.5
		                    + gpGlobals->v_forward * 256
		                    + Vector(0, 0, 128);
		pUp->v.takedamage = DAMAGE_NO;
		pUp->v.health     = 1000000;
		pUp->v.owner      = pEntity;
		pUp->v.euser1     = pEntity;
		pUp->v.euser2     = NULL;
		pUp->v.movetype   = MOVETYPE_BOUNCE;
		pUp->v.solid      = SOLID_TRIGGER;
		pUp->v.team       = pEntity->v.team;
		pUp->v.fuser1     = gpGlobals->time + 120.0;
		pUp->v.fuser2     = 0;
		pUp->v.fuser3     = gpGlobals->time + 4.0;
		pUp->v.iuser1     = 0;
		pUp->v.iuser2     = 0;
		SET_MODEL(pUp, "models/w_battery.mdl");
		NEOFLAG(pUp, 5);
		pUp->v.colormap   = NTF_GetTeamColormap(pEntity->v.team);
		UTIL_SetSize(VARS(pUp), Vector(-8, -8, 0), Vector(8, 8, 16));
		pUp->v.classname  = MAKE_STRING("ntf_hw_powerup");

		EntInfo2[iIndex].UsedPowerUp++;
		EntTimes[iIndex].NextBuild = gpGlobals->time + 3.0;
		EMIT_SOUND_DYN2(pUp, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		pUp->v.nextthink = gpGlobals->time;
		return;
	}

	if(FStrEq(Cmd_Argv(0), "powerup") || FStrEq(Cmd_Argv(0), "_special2"))
	{
		if(EntInfo2[iIndex].UsedPowerUp > 1 && !pEntity->v.deadflag)
		{
			sprintf(szMsg, "> You already have %d PowerUp(s) deployed/active.\n", 2);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
		}
	}
}

//-----------------------------------------------------------------------------
// NTF_FlareDeploy @ 001185F4  (gate FEAT_FLARE)
//
// "flare", no arguments. 32 flares world-wide, 3 per player
// (EntInfo2[].UsedFlare). The launch pitch is TFC's own grenade curve:
//
//   001187E8  fldz / fcomp st(1) / and ah,45h / jnz
//             -> pitch < 0 uses 8/9, pitch >= 0 uses 10/9
//   00118826  fld 500.0 / fcom st(1) / and ah,45h / cmp ah,1 / jnz
//             -> speed is clamped DOWN to 500
//
// A dead player's flare just pops straight up at 32 u/s instead.
//-----------------------------------------------------------------------------
void NTF_FlareDeploy(edict_t *pEntity)
{
	edict_t *pFlare;
	edict_t *pSpr;
	Vector   vecAim;
	float    flSpeed;

	if(!pEntity || !OFFSET(pEntity))
		return;
	if(pEntity->free)
		return;
	if(FStrEq(STRING(pEntity->v.netname), ""))
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return;
	if(!pEntity->v.team)
		return;
	if(!pEntity->v.playerclass)
		return;

	if(!FStrEq(Cmd_Argv(0), "flare") || Cmd_Argc() != 1)
		return;

	if((int)UTIL_GetEntityCount("ntf_flare_gren") > 31)
	{
		NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max World Flare limit reached.\n");
		return;
	}

	if(EntInfo2[ENTINDEX(pEntity)].UsedFlare > 2)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You have enough flares deployed.\n");
		return;
	}

	NeoTFLogCommand(pEntity, "ntf_flare_gren");
	UTIL_MakeVectors(pEntity->v.v_angle);

	pFlare = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pFlare);
	pFlare->v.owner  = pEntity;
	pFlare->v.angles = Vector(0, pEntity->v.v_angle.y, 0);

	vecAim   = pEntity->v.v_angle + pEntity->v.punchangle;
	vecAim.x = vecAim.x * (vecAim.x >= 0 ? (10.0f / 9.0f) : (8.0f / 9.0f)) + -10.0f;

	flSpeed = (90.0f - vecAim.x) * 4.0f;
	if(flSpeed > 500)
		flSpeed = 500;

	UTIL_MakeVectors(vecAim);
	pFlare->v.origin = pEntity->v.origin + gpGlobals->v_forward * 16;

	if(pEntity->v.deadflag)
		pFlare->v.velocity = Vector(0, 0, 32);
	else
		pFlare->v.velocity = pEntity->v.velocity
		                     + gpGlobals->v_forward * flSpeed
		                     + Vector(0, 0, 128);

	pFlare->v.takedamage = DAMAGE_NO;
	pFlare->v.health     = 1000000;
	pFlare->v.gravity    = 0.5;
	pFlare->v.friction   = 0.8;
	pFlare->v.movetype   = MOVETYPE_BOUNCE;
	pFlare->v.solid      = SOLID_TRIGGER;
	SET_MODEL(pFlare, "models/conc_grenade.mdl");
	UTIL_SetSize(VARS(pFlare), g_vecZero, g_vecZero);
	pFlare->v.classname  = MAKE_STRING("ntf_flare_gren");
	pFlare->v.fuser1     = gpGlobals->time + 4.0;
	pFlare->v.fuser2     = pFlare->v.fuser1 + 10.0;
	NEOFLAG(pFlare, 5);

	EntInfo2[ENTINDEX(pEntity)].UsedFlare++;
	pFlare->v.nextthink = gpGlobals->time;

	pSpr = CREATE_NAMED_ENTITY(MAKE_STRING("env_sprite"));
	NeoTFSetEntKeyValue(pSpr, "model", "sprites/xspark4.spr");
	NeoTFSetEntKeyValue(pSpr, "framerate", "12");
	NeoTFSetEntKeyValue(pSpr, "scale", "4");
	NeoTFSetEntKeyValue(pSpr, "rendercolor", "200 200 200");
	NeoTFSetEntKeyValue(pSpr, "renderamt", "200");     // off_140C05
	NeoTFSetEntKeyValue(pSpr, "renderfx", UTIL_dtos1(14));
	NeoTFSetEntKeyValue(pSpr, "rendermode", UTIL_dtos1(3));
	m_DispatchSpawn(pSpr);

	pSpr->v.effects |= EF_NODRAW;           // 00118B73: or [pev+280], 0x80
	pSpr->v.origin   = pFlare->v.origin;
	pSpr->v.skin     = ENTINDEX(pFlare);
	pSpr->v.body     = 0;
	pSpr->v.aiment   = pFlare;
	NEOFLAG(pSpr, 3);

	// 00118C03: or byte ptr [edict+0x223], 0x40 == pev+419, the top byte of
	// spawnflags. Reproduced verbatim; the bit has no SDK name.
	pSpr->v.spawnflags |= 0x40000000;

	pSpr->v.owner    = pEntity;
	pSpr->v.euser1   = pFlare;
	pFlare->v.euser1 = pSpr;
	pSpr->v.solid    = SOLID_NOT;
	pSpr->v.movetype = MOVETYPE_FOLLOW;
	pSpr->v.nextthink = gpGlobals->time;

	UTIL_SetSize(VARS(pSpr), Vector(-8, -8, -4), Vector(8, 8, 4));
	UTIL_SetOrigin(VARS(pSpr), pSpr->v.origin);
}

//-----------------------------------------------------------------------------
// NeoTFMarkerDeploy @ 000B5E40  (soldier, gate FEAT2_MORTAR, with the mortar)
//
// "mortar" / "marker" plants a mortar target marker; "detmarker" removes it.
// The hwguy (class 6) is excluded because the same words are his mortar build.
//
// 000B60xx  the "another marker in range" test is dist < 64.
// 000B62xx  the detmarker gate is "time < marker->pev->fuser3 -> refuse".
//-----------------------------------------------------------------------------
void NeoTFMarkerDeploy(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	edict_t     *pMarker;
	edict_t     *pBoom;
	bool         bBlocked;
	Vector       vecColor;

	if((FStrEq(Cmd_Argv(0), "mortar") || FStrEq(Cmd_Argv(0), "marker"))
	   && pEntity->v.playerclass != CLASS_HWGUY
	   && !pEntity->v.deadflag)
	{
		if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_mortarmarker"))
		{
			NeoTFExecClientCommand(pEntity, "mortarfire;");
			return;
		}

		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...cancelling Build.\n");
			return;
		}

		// 000B5F09: test byte ptr [edict+0x225], 0x40 -- byte 1 of pev->flags
		// (pev+421), so the mask is 0x4000 == FL_DUCKING, and the jnz skips
		// the whole build. A ducking player cannot plant a marker.
		if(NeoTFNoBuild(pEntity) || (pEntity->v.flags & FL_DUCKING))
			return;

		bBlocked = false;
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_mortarmarker")) != NULL)
		{
			if((pCEntity->pev->origin - pEntity->v.origin).Length() < 64)
				bBlocked = true;
		}

		if(bBlocked)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Another marker in Range...cancelling Build.\n");
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_mortarmarker");

		pMarker = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pMarker);

		pMarker->v.origin   = pEntity->v.origin - Vector(0, 0, 36);
		pMarker->v.angles.x = pEntity->v.v_angle.x;
		pMarker->v.angles.y = pEntity->v.v_angle.y;
		pMarker->v.angles.x = 0;
		pMarker->v.angles.z = pEntity->v.v_angle.z;
		pMarker->v.angles.z = 0;
		pMarker->v.angles.y = pMarker->v.angles.y + 180;
		if(pMarker->v.angles.y >= 360)
			pMarker->v.angles.z = -360;

		pMarker->v.velocity   = g_vecZero;
		pMarker->v.fuser1     = 0;
		pMarker->v.euser1     = pEntity;
		pMarker->v.owner      = pEntity;
		pMarker->v.iuser1     = pEntity->v.playerclass;
		pMarker->v.takedamage = DAMAGE_YES;
		pMarker->v.fuser2     = gpGlobals->time + 300.0;
		pMarker->v.fuser3     = gpGlobals->time + 1.5;
		pMarker->v.movetype   = MOVETYPE_TOSS;
		pMarker->v.solid      = SOLID_BBOX;
		pMarker->v.max_health = 1000000;
		pMarker->v.health     = 1000000;
		pMarker->v.team       = pEntity->v.team;
		SET_MODEL(pMarker, "models/napalm.mdl");
		NEOFLAG(pMarker, 13);
		UTIL_SetSize(VARS(pMarker), Vector(-1, -1, 0), Vector(1, 1, 1));
		pMarker->v.classname  = MAKE_STRING("ntf_mortarmarker");
		EMIT_SOUND_DYN2(pMarker, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		pMarker->v.renderamt  = 36;
		pMarker->v.rendermode = kRenderNormal;
		pMarker->v.renderfx   = 19;
		pMarker->v.colormap   = NTF_GetTeamColormap(pEntity->v.team);

		switch(pEntity->v.team)
		{
			case 1:  vecColor = Vector(0, 0, 255);     break;
			case 2:  vecColor = Vector(255, 0, 0);     break;
			case 3:  vecColor = Vector(255, 255, 0);   break;
			case 4:  vecColor = Vector(0, 255, 0);     break;
			default: vecColor = Vector(255, 255, 255); break;
		}
		pMarker->v.rendercolor = vecColor;

		NeoTFSetEntKeyValue(pMarker, "team_no", UTIL_dtos1(pEntity->v.team));
		EntInfo[ENTINDEX(pEntity)].MortarMarker++;
		pMarker->v.nextthink = gpGlobals->time + 0.25;
	}

	if(FStrEq(Cmd_Argv(0), "detmarker"))
	{
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_mortarmarker")) != NULL)
		{
			if(pCEntity->pev->euser1 != pEntity)
				continue;

			if(gpGlobals->time < pCEntity->pev->fuser3)
				return;

			NeoTFLogCommand(pEntity, "ntf_destroyed_marker");
			EntInfo[ENTINDEX(pEntity)].MortarMarker = 0;

			pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBoom);
			pBoom->v.origin    = pCEntity->pev->origin;
			pBoom->v.velocity  = g_vecZero;
			pBoom->v.fuser4    = -5.0;
			pBoom->v.owner     = pEntity;
			pBoom->v.effects  |= EF_NODRAW;
			pBoom->v.nextthink = gpGlobals->time;
			pBoom->v.classname = MAKE_STRING("ntf_mortarmarker_det");

			pCEntity->pev->flags |= FL_KILLME;
			NeoTFNoSpamTalkEntity(pEntity, "> Your mortar marker was destroyed.\n");
		}
	}
}

//-----------------------------------------------------------------------------
// NeoTFMortarBuild @ 000B5774  (hwguy, gate FEAT2_MORTAR)
//
// "buildspecial" / "buildmortar" builds one mortar; "detspecial" blows it up.
//
// 000B58xx  fucompp / and ah,44h / xor ah,0x40  -> require flFraction == 1.
// 000B59xx  fcom / and ah,45h / dec ah / cmp ah,0x40 / jnb
//           -> the "need armor" message runs when cost > armorvalue.
//
// The yaw fiddle adds 360 (not 180 as the marker does) and then still folds
// >= 360 into angles.Z = -360; both are in the binary.
//-----------------------------------------------------------------------------
void NeoTFMortarBuild(edict_t *pEntity)
{
	int          iIndex;
	int          iArmor;
	Vector       vecEnd;
	TraceResult  tr;
	edict_t     *pMortar;
	CBaseEntity *pCEntity;
	char         szMsg[128];

	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "buildmortar"))
	   && !pEntity->v.deadflag
	   && pEntity->v.playerclass == CLASS_HWGUY
	   && EntInfo[iIndex].UsedMortar <= 0)
	{
		if(NeoTFNoBuild(pEntity))
			return;

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecEnd = pEntity->v.origin
		         + Vector(gpGlobals->v_forward.x * 64, gpGlobals->v_forward.y * 64, 0);
		UTIL_TraceLine(pEntity->v.origin, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)
			return;

		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_mortar_armor", 5, 300);
		if(iArmor > pEntity->v.armorvalue)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_mortar");
		pEntity->v.armorvalue = pEntity->v.armorvalue - iArmor;
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/building.wav", 1.0, 0.8, 0, 100);

		pMortar = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pMortar);

		pMortar->v.origin   = tr.vecEndPos;
		pMortar->v.angles.x = pEntity->v.v_angle.x;
		pMortar->v.angles.y = pEntity->v.v_angle.y;
		pMortar->v.angles.x = 0;
		pMortar->v.angles.z = pEntity->v.v_angle.z;
		pMortar->v.angles.z = 0;
		pMortar->v.angles.y = pMortar->v.angles.y + 360;
		if(pMortar->v.angles.y >= 360)
			pMortar->v.angles.z = -360;

		UTIL_MakeVectors(pEntity->v.v_angle);
		pMortar->v.velocity   = g_vecZero;
		pMortar->v.euser1     = pEntity;
		pMortar->v.fuser2     = gpGlobals->time + 300.0;
		pMortar->v.fuser3     = gpGlobals->time;
		pMortar->v.takedamage = DAMAGE_YES;
		pMortar->v.max_health = 1000000;
		pMortar->v.health     = 1000000;
		pMortar->v.fuser1     = 1000000;
		pMortar->v.iuser2     = 0;
		pMortar->v.movetype   = MOVETYPE_TOSS;
		pMortar->v.solid      = SOLID_TRIGGER;
		pMortar->v.team       = pEntity->v.team;
		SET_MODEL(pMortar, "models/sentry1.mdl");
		NEOFLAG(pMortar, 13);
		UTIL_SetSize(VARS(pMortar), Vector(-16, -16, 0), Vector(16, 16, 32));
		pMortar->v.renderamt  = 255;
		pMortar->v.classname  = MAKE_STRING("ntf_mortar");
		pMortar->v.rendermode = kRenderNormal;
		pMortar->v.renderfx   = kRenderFxNone;
		pMortar->v.colormap   = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pMortar, "team_no", UTIL_dtos1(pEntity->v.team));
		pMortar->v.nextthink  = gpGlobals->time + 0.25;

		EntInfo[iIndex].UsedMortar++;
		return;
	}

	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "buildmortar"))
	   && EntInfo[iIndex].UsedMortar > 0
	   && !pEntity->v.deadflag)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You already have a mortar.\n");
		return;
	}

	if(FStrEq(Cmd_Argv(0), "detspecial"))
	{
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_mortar")) != NULL)
		{
			if(pCEntity->pev->euser1 != pEntity)
				continue;

			NeoTFLogCommand(pEntity, "ntf_destroyed_mortar");
			EntInfo[iIndex].UsedMortar = 0;

			int iSpr = PRECACHE_MODEL("sprites/explode01.spr");

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_EXPLOSION);
				WRITE_COORD(pCEntity->pev->origin.x);
				WRITE_COORD(pCEntity->pev->origin.y);
				WRITE_COORD(pCEntity->pev->origin.z + 48);
				WRITE_SHORT(iSpr);
				WRITE_BYTE(50);
				WRITE_BYTE(15);
				WRITE_BYTE(3);
			MESSAGE_END();

			NeoTFTalkEntity(pEntity, "> Your mortar was destroyed.\n");
			pCEntity->pev->flags |= FL_KILLME;
		}
	}
}

//-----------------------------------------------------------------------------
// NeoTFAirPodDeploy @ 000C3138  (pyro, gate FEAT2_AIRPOD)
//
// "buildspecial2" / "airpod" inflates a gasbag balloon over the player's head
// and launches them onto it; "detspecial2" deflates it by setting the pod's
// iuser2. EntBool[].AirPodOut is the one-per-player latch.
//
// The status icon RGB is TFC's team colour set: blue 0/32/255, red 255/0/0,
// yellow 255/255/0, green 0/255/0, white otherwise.
//-----------------------------------------------------------------------------
void NeoTFAirPodDeploy(edict_t *pEntity)
{
	int          iIndex;
	int          iArmor;
	edict_t     *pPod;
	CBaseEntity *pCEntity;
	char         szMsg[144];

	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "airpod"))
	   && !pEntity->v.deadflag
	   && !EntBool[iIndex].AirPodOut)
	{
		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...AirPod deployment cancelled.\n");
			return;
		}

		if(NeoTFNoBuild(pEntity))
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_airpod_armor", 5, 100);
		if(pEntity->v.armorvalue < iArmor)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		pEntity->v.armorvalue = pEntity->v.armorvalue - iArmor;
		NeoTFLogCommand(pEntity, "ntf_built_airpod");

		pPod = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pPod);
		pPod->v.classname = MAKE_STRING("ntf_airpod");
		pPod->v.origin    = pEntity->v.origin + Vector(0, 0, 40);
		pPod->v.gravity   = 0.1;
		pPod->v.v_angle   = pEntity->v.v_angle;
		pPod->v.angles    = pEntity->v.angles;

		UTIL_MakeVectors(pEntity->v.v_angle);

		pPod->v.owner     = pEntity;
		pPod->v.euser1    = pEntity;
		pPod->v.team      = pEntity->v.team;
		pPod->v.iuser1    = 0;
		pPod->v.iuser2    = 0;
		pPod->v.iuser3    = 30;
		pPod->v.iuser4    = 1;
		pPod->v.vuser1    = pEntity->v.origin + Vector(0, 0, 106);
		pPod->v.takedamage = DAMAGE_YES;
		pPod->v.max_health = 1000000;
		pPod->v.movetype   = MOVETYPE_FLY;
		pPod->v.solid      = SOLID_BBOX;
		pPod->v.health     = 1000000;

		pEntity->v.gravity  = pPod->v.gravity;
		pEntity->v.movetype = MOVETYPE_FLY;
		pEntity->v.velocity = gpGlobals->v_forward * 128;
		pEntity->v.avelocity = g_vecZero;

		EntBool[iIndex].AirPodOut = 1;

		SET_MODEL(pPod, "models/gasbag.mdl");
		NEOFLAG(pPod, 5);
		UTIL_SetSize(VARS(pPod), Vector(-16, -16, 0), Vector(16, 16, 96));
		pPod->v.renderamt  = 0;
		pPod->v.rendermode = kRenderTransTexture;
		pPod->v.renderfx   = kRenderFxNone;
		pPod->v.nextthink  = gpGlobals->time + 0.1;
		pPod->v.fuser1     = gpGlobals->time + 1.0;
		pPod->v.fuser2     = 0;
		pPod->v.fuser3     = 0;
		pPod->v.fuser4     = pPod->v.health;
		pPod->v.colormap   = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pPod, "team_no", UTIL_dtos1(pEntity->v.team));

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
			WRITE_BYTE(1);
			WRITE_STRING("item_longjump");
			switch(pEntity->v.team)
			{
				case 1:  WRITE_BYTE(0);   WRITE_BYTE(32);  WRITE_BYTE(255); break;
				case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
				case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
				case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
				default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
			}
		MESSAGE_END();
		return;
	}

	if(FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "airpod"))
	{
		if(EntBool[iIndex].AirPodOut && !pEntity->v.deadflag)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You have an active Airpod already.\n");
			return;
		}
	}

	if(FStrEq(Cmd_Argv(0), "detspecial2"))
	{
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_airpod")) != NULL)
		{
			if(pCEntity->pev->owner != pEntity)
				continue;

			NeoTFLogCommand(pEntity, "ntf_destroyed_airpod");
			pCEntity->pev->iuser2 = 1;
			NeoTFNoSpamTalkEntity(pEntity, "> You deflated your Airpod.\n");
		}
	}
}


//-----------------------------------------------------------------------------
// NeoTFBouncePadDeploy @ 000B270C  (engineer, gate cvar ntf_feature_bouncepad)
//
// "buildspecial2" / "bouncepad" builds one pad; issuing the word again while
// standing on top of it dismantles it and refunds the armour (capped at 50);
// "detspecial2" blows it up.
//
// 000B2860  fucompp / and ah,44h / xor ah,0x40  -> require flFraction == 1.
// 000B28xx  fcom / and ah,45h / dec ah / cmp ah,0x40 / jb
//           -> build when cost <= armorvalue.
// 000B2Dxx  the dismantle range test is "dist > 72 -> refuse".
// 000B2E03  fcom 50.0 / and ah,45h / jnz  -> the refund is clamped DOWN to 50.
//-----------------------------------------------------------------------------
void NeoTFBouncePadDeploy(edict_t *pEntity)
{
	int          iIndex;
	int          iArmor;
	Vector       vecEnd;
	TraceResult  tr;
	edict_t     *pPad;
	edict_t     *pBoom;
	CBaseEntity *pCEntity;
	char         szMsg[128];

	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "bouncepad"))
	   && !pEntity->v.deadflag
	   && EntInfo2[iIndex].UsedBouncePad <= 0)
	{
		if(NeoTFNoBuild(pEntity))
			return;

		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...cancelling Build.\n");
			return;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecEnd = pEntity->v.origin
		         + Vector(gpGlobals->v_forward.x * 64, gpGlobals->v_forward.y * 64, 0);
		UTIL_TraceLine(pEntity->v.origin, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)
			return;

		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_bouncepad_armor", 5, 50);
		if(iArmor > pEntity->v.armorvalue)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_bouncepad");
		pEntity->v.armorvalue = pEntity->v.armorvalue - iArmor;
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/building.wav", 1.0, 0.8, 0, 100);

		pPad = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pPad);

		pPad->v.origin   = tr.vecEndPos;
		pPad->v.angles.x = pEntity->v.v_angle.x;
		pPad->v.angles.y = pEntity->v.v_angle.y;
		pPad->v.angles.x = 0;
		pPad->v.angles.z = pEntity->v.v_angle.z;
		pPad->v.angles.z = 0;
		pPad->v.angles.y = pPad->v.angles.y + 180;
		if(pPad->v.angles.y >= 360)
			pPad->v.angles.z = -360;

		UTIL_MakeVectors(pEntity->v.v_angle);
		pPad->v.velocity   = g_vecZero;
		pPad->v.takedamage = DAMAGE_YES;
		pPad->v.max_health = 1000000;
		pPad->v.health     = 1000000;
		pPad->v.euser1     = pEntity;
		pPad->v.owner      = pEntity;
		pPad->v.fuser1     = gpGlobals->time;
		pPad->v.fuser2     = gpGlobals->time + 0.5;
		pPad->v.movetype   = MOVETYPE_TOSS;
		pPad->v.solid      = SOLID_BBOX;
		pPad->v.team       = pEntity->v.team;
		SET_MODEL(pPad, "models/dispenser.mdl");
		NEOFLAG(pPad, 13);
		UTIL_SetSize(VARS(pPad), Vector(-16, -16, 0), Vector(16, 16, 2));
		pPad->v.renderamt  = 245;
		pPad->v.classname  = MAKE_STRING("ntf_bouncepad");
		pPad->v.rendermode = kRenderTransAdd;
		pPad->v.renderfx   = 4;
		pPad->v.nextthink  = gpGlobals->time;

		EntInfo2[iIndex].UsedBouncePad++;
		EntTimes[iIndex].NextBouncePad = gpGlobals->time + 120.0;
		EntTimes[iIndex].NextBuild     = gpGlobals->time + 4.0;
		pPad->v.colormap   = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pPad, "team_no", UTIL_dtos1(pEntity->v.team));
		return;
	}

	if(FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "bouncepad"))
	{
		if(EntInfo2[iIndex].UsedBouncePad > 0 && !pEntity->v.deadflag)
		{
			if(gpGlobals->time < EntTimes[iIndex].NextBuild)
			{
				sprintf(szMsg, "> You have less than %d second(s) before you can dismantle this.\n",
				        (int)(EntTimes[iIndex].NextBuild - gpGlobals->time));
				NeoTFNoSpamTalkEntity(pEntity, szMsg);
				return;
			}

			pCEntity = NULL;
			while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_bouncepad")) != NULL)
			{
				if(pCEntity->pev->euser1 != pEntity)
					continue;

				if((pCEntity->pev->origin - pEntity->v.origin).Length() > 72)
				{
					NeoTFNoSpamTalkEntity(pEntity, "> You are not in range to dismantle your Bounce Pad.\n");
					return;
				}

				iArmor = (int)NTF_SetCvarLimits("ntf_bouncepad_armor", 5, 50);
				EntInfo2[iIndex].UsedBouncePad--;

				float flArmor = iArmor + pEntity->v.armorvalue;
				if(flArmor > 50.0)
					flArmor = 50.0;
				pEntity->v.armorvalue = flArmor;

				NeoTFLogCommand(pEntity, "ntf_dismantled_bouncepad");
				NeoTFTalkEntity(pEntity, "> You Dismantled your Bounce Pad.\n");
				pCEntity->pev->flags |= FL_KILLME;
			}
		}
	}

	if(FStrEq(Cmd_Argv(0), "detspecial2"))
	{
		EntInfo2[iIndex].UsedBouncePad = 0;
		EntTimes[iIndex].NextBuild     = 0;

		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_bouncepad")) != NULL)
		{
			if(pCEntity->pev->euser1 != pEntity)
				continue;

			NeoTFLogCommand(pEntity, "ntf_destroyed_bouncepad");
			pCEntity->pev->flags |= FL_KILLME;

			pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBoom);
			pBoom->v.origin    = pCEntity->pev->origin;
			pBoom->v.velocity  = g_vecZero;
			pBoom->v.dmg       = 125;
			pBoom->v.owner     = pEntity;
			pBoom->v.effects  |= EF_NODRAW;
			pBoom->v.nextthink = gpGlobals->time;
			pBoom->v.classname = MAKE_STRING("ntf_bouncepad_detonation");

			NeoTFTalkEntity(pEntity, "> Your Bounce Pad was destroyed.\n");
		}
	}
}


//=============================================================================
//  THE DISPATCHER
//=============================================================================

//-----------------------------------------------------------------------------
// The "trailme*" family, inline in NeoTFClientCommand at +0x1AE0..+0x4E00.
//
// Every variant reads the same 12 arguments: three RGB triples out of argv 1..9,
// a radius out of argv 10, a glow flag out of argv 11 and a speed out of
// argv 12. The one 14-argument form ("trailme3" with argc 14) inserts a skull
// flag at argv 12 and moves speed to argv 13.
//
// The binary evaluates argv 12, then 11, then 10 -- irrelevant to behaviour,
// but that is why the pseudocode reads them backwards.
//-----------------------------------------------------------------------------
static void NTF_ReadTrailArgs(Vector &vecA, Vector &vecB, Vector &vecC,
                              int &iRadius, bool &bGlow, float &flSpeed)
{
	vecA.x = (float)atoi(Cmd_Argv(1));
	vecA.y = (float)atoi(Cmd_Argv(2));
	vecA.z = (float)atoi(Cmd_Argv(3));
	vecB.x = (float)atoi(Cmd_Argv(4));
	vecB.y = (float)atoi(Cmd_Argv(5));
	vecB.z = (float)atoi(Cmd_Argv(6));
	vecC.x = (float)atoi(Cmd_Argv(7));
	vecC.y = (float)atoi(Cmd_Argv(8));
	vecC.z = (float)atoi(Cmd_Argv(9));

	flSpeed = (float)atoi(Cmd_Argv(12));
	bGlow   = atoi(Cmd_Argv(11)) != 0;
	iRadius = atoi(Cmd_Argv(10));
}

static void NTF_DetrailByClass(edict_t *pEntity, const char *pszClass,
                               char *pszLogAs)
{
	CBaseEntity *pCEntity = NULL;

	while((pCEntity = UTIL_FindEntityByClassname(pCEntity, pszClass)) != NULL)
	{
		if(pCEntity->pev->euser1 == pEntity)
		{
			NeoTFLogCommand(pEntity, pszLogAs);
			pCEntity->pev->flags |= FL_KILLME;
		}
	}
}

//-----------------------------------------------------------------------------
// NeoTFClientCommand @ 000F6648   (0x9A45 bytes)
//
// The 1.9 client-command entry point. Returns 1 when the command has been fully
// consumed and TFC must not see it, 0 otherwise.
//
// Structure, in binary order:
//   +0x0000  hard gates: FEAT_DISABLED, empty netname, non-player
//   +0x0090  "+hook"/"-hook" swallowed outright
//   +0x0130  FEAT_DEVMODE command log
//   +0x0197  "dropitems", "ntf_impulse", dedicated-server dev say hooks
//   +0x0230  class lock (EntInfo2[].ClassLock)
//   +0x02A0  the two menuselect blocks, both under FEAT2_TOGGLEMENU
//   +0x0B85  say/say_team gag check
//   +0x0BA0  the per-class special switch
//   +0x0E90  the class-independent specials
//   +0x1000  hlmp3 / voxtime / togglemenu / FEAT_ADMIN block
//   +0x1900  llama cage + llama port
//   +0x1A00  primed-flashgren, driving and caged command traps
//   +0x1AE0  dev info, help, messaging, trailme, toggleclip, admincam, cvar
//
// The lifted helpers this calls (NeoTF_ClassMenuSelect, NeoTF_SayGagCheck,
// NeoTF_CagedCommandKill, NeoTF_DevInfoCommands, NeoTF_AdminMsgCommand,
// NeoTF_ToggleClipAnglesCommands, NeoTF_AdminCamCommand, NeoTF_AdminCvarCommand)
// are arms of THIS function that were lifted into ntf_admin.cpp earlier; they
// are called here at the offsets they occupy in the binary.
//-----------------------------------------------------------------------------
int NeoTFClientCommand(edict_t *pEntity)
{
	Vector vecA, vecB, vecC;
	int    iRadius;
	bool   bGlow;
	float  flSpeed;

	//--- hard gates @000F6660 -------------------------------------------------
	if(Features & FEAT_DISABLED)
		return 0;
	if(FStrEq(STRING(pEntity->v.netname), ""))
		return 0;
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return 0;

	//--- grappling hook is a client-side word; eat it @000F66C6 ---------------
	if(FStrEq(Cmd_Argv(0), "+hook"))
		return 1;
	if(FStrEq(Cmd_Argv(0), "-hook"))
		return 1;

	if(Features & FEAT_DEVMODE)
		ALERT(at_console, "[NEOTF] <%s><%d>:<%s><%s>\n",
		      STRING(pEntity->v.netname), ENTINDEX(pEntity),
		      Cmd_Argv(0), Cmd_Args());

	//--- "dropitems" hands the hwguy powerup back @000F6785 -------------------
	if(FStrEq(Cmd_Argv(0), "dropitems"))
	{
		edict_t *pUp = UTIL_GetEntityByOwner(pEntity, REMOVE_BY_EUSER2, "ntf_hw_powerup");
		if(pUp)
			pUp->v.iuser2 = 1;
	}

	//--- "ntf_impulse" @000F67DF ---------------------------------------------
	NeoTF_ImpulseCommand(pEntity);

	//--- dev say hooks, dedicated servers only @000F6820 ----------------------
	if(IS_DEDICATED_SERVER())
	{
		NTF_DevSSay(pEntity);
		NTF_DevPSay(pEntity);
	}

	//--- class lock @000F6845 -------------------------------------------------
	if(EntInfo2[ENTINDEX(pEntity)].ClassLock > 0)
	{
		if(NTF_IsClassChangeCMD((char *)Cmd_Argv(0)))
		{
			char tString[348];
			tString[0] = '\0';
			sprintf(tString, "> You are Class Locked to %s.\n",
			        TFC_Classes[5 * EntInfo2[ENTINDEX(pEntity)].ClassLock + 1]);
			NeoTFNoSpamTalkEntity(pEntity, tString);
			return 1;
		}
	}

	//--- the two menuselect blocks, both under FEAT2_TOGGLEMENU @000F68C0 -----
	if(Features2 & FEAT2_TOGGLEMENU)
	{
		if(NeoTF_ClassMenuSelect(pEntity))
			return 1;
		if(NeoTF_AdminCamMenuSelect(pEntity))
			return 1;
	}

	//--- gagged players' chat is swallowed @000F71CD --------------------------
	if(NeoTF_SayGagCheck(pEntity))
		return 1;

	//--- the per-class special switch @000F7245 -------------------------------
	switch(pEntity->v.playerclass)
	{
		case CLASS_SCOUT:
			if(Features & FEAT_RADAR)         NeoTFRadar(pEntity);
			if(Features & FEAT_TELEDISK)      NeoTFTeleporterDeploy(pEntity);
			if(Features & FEAT_SHADOWRING)    NeoTFShadowRing(pEntity);
			if(Features2 & FEAT2_MORTAR)
			{
				NeoTFMortarMissileDeploy(pEntity);
				NeoTFMarkerDeploy(pEntity);
			}
			break;

		case CLASS_SNIPER:
			if(Features & FEAT_FLASHGREN)     NeoTFFlashGren(pEntity);
			if(Features & FEAT_LASERROCKET)   NeoTFLaserRocket(pEntity);
			if(Features & FEAT_ANTIMISSILE)   NeoTFAntiMissile(pEntity);
			if(Features2 & FEAT2_BEAMLADDER)  NeoTFLadderDeploy(pEntity);
			break;

		case CLASS_SOLDIER:
			if(Features & FEAT_EXCLUSIVE)     NeoTFRemoteDeploy(pEntity);
			if(Features2 & FEAT2_SAMLAUNCHER) NeoTFDeploySAMLauncher(pEntity);
			if(Features2 & FEAT2_TRIPMINE)    NeoTFTripmineSpawn(pEntity);
			break;

		case CLASS_DEMOMAN:
			if(Features & FEAT_LANDMINE)      NeoTFLandMineDeploy(pEntity);
			if(Features & FEAT_SENSORMINES)   NeoTFSensorMineDeploy(pEntity);
			if(Features2 & FEAT2_SABERDISC)   NeoTFSaberDiscDeploy(pEntity);
			if(Features2 & FEAT2_MORTAR)
			{
				NeoTFMortarMissileDeploy(pEntity);
				NeoTFMarkerDeploy(pEntity);
			}
			break;

		case CLASS_MEDIC:
			if(Features & FEAT_ANTIGREN)      NeoTFAntiGrenShield(pEntity);
			if(Features2 & FEAT2_SNARKS)      NeoTFSnarkDeploy(pEntity);
			if(Features2 & FEAT2_MORTAR)
			{
				NeoTFMortarMissileDeploy(pEntity);
				NeoTFMarkerDeploy(pEntity);
			}
			break;

		case CLASS_HWGUY:
			if(Features2 & FEAT2_AIRPOD)      NeoTFAirPodDeploy(pEntity);
			if(Features2 & FEAT2_MORTAR)      NeoTFMortarBuild(pEntity);
			if(Features2 & FEAT2_POWERUP)     NTF_DeployHWPowerUp(pEntity);
			break;

		case CLASS_PYRO:
			if(Features & FEAT_JETPACK)       NeoTFJetpack(pEntity);
			if(Features & FEAT_FREEZETHROWER) NeoTFFreezeThrower(pEntity);
			NTF_PyroGascan(pEntity);
			if(Features2 & FEAT2_MORTAR)
			{
				NeoTFMortarMissileDeploy(pEntity);
				NeoTFMarkerDeploy(pEntity);
			}
			break;

		case CLASS_SPY:
			if(Features & FEAT_AQUASPY)       NeoTFAquaSpy(pEntity);
			if(Features & FEAT_AIRSTRIKE)     NeoTFCallAirStrike(pEntity);
			if(Features2 & FEAT2_HOVERBOARD)  NeoTFHoverBoardDeploy(pEntity);
			break;

		case CLASS_ENGINEER:
			if(Features & FEAT_MULTIGUN)
			{
				NeoTFMultigunBuild(pEntity);
				NTF_ForceTouchMG(pEntity);
			}
			// 000F79xx: fcom against 0.0, and ah,0x45 / cmp ah,0x40 -> "!= 0".
			if(CVAR_GET_FLOAT("ntf_feature_bouncepad") != 0)
				NeoTFBouncePadDeploy(pEntity);
			break;
	}

	//--- class-independent specials @000F7480 --------------------------------
	if(Features & FEAT_SPYCHAT)  NeoTFSpyChat(pEntity);
	if(Features & FEAT_GLYPHS)   NeoTFGlyph(pEntity);
	if(Features & FEAT_SGCAMERA) NeoTFSGCamera(pEntity);
	if(Features & FEAT_MULTIGUN) NeoTFMultigunDetspecial(pEntity);

	if((Features & FEAT_LOCATION) && NeoTFLocation(pEntity))
		return 1;

	if(Features & FEAT_FLARE)
		NTF_FlareDeploy(pEntity);

	if((Features2 & FEAT2_LLAMASOUNDS) && NTF_Llamasound(pEntity))
		return 1;

	//--- mp3 @000F765D --------------------------------------------------------
	if((int)CVAR_GET_FLOAT("ntf_feature_hlmp3"))
	{
		NTF_GetHLmp3(pEntity);
		NTF_MP3Playlist(pEntity);
	}

	//--- voxtime / serverdate @000F76A0 --------------------------------------
	if((int)CVAR_GET_FLOAT("ntf_feature_voxtime"))
	{
		if(NeoTFTimeleft(pEntity) || NeoTFDate(pEntity))
			return 1;
	}

	if(Features2 & FEAT2_TOGGLEMENU)
		NeoTFTogglemenu(pEntity);

	//--- admin block @000F76FE. NOTE: the binary DISCARDS the return of
	//    NeoTF_AdminCommands here -- there is no early-out on this path.
	if(Features & FEAT_ADMIN)
	{
		NeoTFRemoteDeployElvis(pEntity);
		NeoTF_AdminCommands(pEntity);
		NeoTFDiscoBall(pEntity);
		NeoTFDiscoBall2(pEntity);
	}

	if(NeoTFLLamaCageBuild(pEntity))
		return 1;

	if(NeoTFLlamaPort(pEntity))
		return 1;

	//--- a primed flash grenade locks out gren slot 1 @000F7860 --------------
	if(EntInfo[ENTINDEX(pEntity)].FlashGrenPrimed != 0)
	{
		if(FStrEq(Cmd_Argv(0), "+gren1"))   return 1;
		if(FStrEq(Cmd_Argv(0), "primeone")) return 1;
		if(FStrEq(Cmd_Argv(0), "-gren1"))   return 1;
	}

	//--- a seated driver cannot prime or throw anything @000F7920 ------------
	if(EntBool[ENTINDEX(pEntity)].DrivingVehicle)
	{
		if(FStrEq(Cmd_Argv(0), "+gren1"))   return 1;
		if(FStrEq(Cmd_Argv(0), "+gren2"))   return 1;
		if(FStrEq(Cmd_Argv(0), "primeone")) return 1;
		if(FStrEq(Cmd_Argv(0), "primetwo")) return 1;
		if(FStrEq(Cmd_Argv(0), "-gren1"))   return 1;
		if(FStrEq(Cmd_Argv(0), "-gren2"))   return 1;
	}

	//--- the caged-llama command trap @000F7A00 (EntTimes[].LlamaTime != 0) ---
	if(NeoTF_CagedCommandKill(pEntity))
		return 1;

	//--- "area" / "entinfo" / "entinfo2" @000F80B0. The lifted helper returns
	//    1 on the unauthorised path, which is where the binary returns 0.
	if(NeoTF_DevInfoCommands(pEntity))
		return 0;

	//--- help pages @000F8B00 ------------------------------------------------
	NeoTFHelp(pEntity);

	//--- ud / dumpme / welcome / build / messaging / version / reload ---------
	if(NeoTF_AdminMsgCommand(pEntity))
		return 1;

	//--- the trailme family @000F8D00 ----------------------------------------
	if(FStrEq(Cmd_Argv(0), "trailme") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "trailme2") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme2");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity2(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "trailme3") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme3");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity3(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	// "trailme33" is a 3-variant alias; the binary calls ...ToEntity3 too.
	if(FStrEq(Cmd_Argv(0), "trailme33") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme33");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity3(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "trailme4") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme4");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity4(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "trailme5") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme5");
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity5(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "trailmeall") && Cmd_Argc() == 13 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailmeall");

		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity2(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity3(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity4(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NTF_ReadTrailArgs(vecA, vecB, vecC, iRadius, bGlow, flSpeed);
		NeoTFAddDHelixTrailToEntity5(pEntity, vecA, vecB, vecC, iRadius, bGlow, flSpeed);
	}

	// The 14-argument "trailme3" is the triple-helix form. argv12 is the skull
	// flag and argv13 is the speed.
	if(FStrEq(Cmd_Argv(0), "trailme3") && Cmd_Argc() == 14 && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "trailme3");

		vecA.x = (float)atoi(Cmd_Argv(1));
		vecA.y = (float)atoi(Cmd_Argv(2));
		vecA.z = (float)atoi(Cmd_Argv(3));
		vecB.x = (float)atoi(Cmd_Argv(4));
		vecB.y = (float)atoi(Cmd_Argv(5));
		vecB.z = (float)atoi(Cmd_Argv(6));
		vecC.x = (float)atoi(Cmd_Argv(7));
		vecC.y = (float)atoi(Cmd_Argv(8));
		vecC.z = (float)atoi(Cmd_Argv(9));

		flSpeed      = (float)atoi(Cmd_Argv(13));
		int iSkull   = atoi(Cmd_Argv(12)) != 0;
		bGlow        = atoi(Cmd_Argv(11)) != 0;
		iRadius      = atoi(Cmd_Argv(10));

		NeoTFAddTHelixTrailToEntity(pEntity, vecA, vecB, vecC, iRadius, bGlow,
		                            iSkull, flSpeed);
	}

	if(FStrEq(Cmd_Argv(0), "detrailme") && (Features & FEAT_DEVMODE))
		NTF_DetrailByClass(pEntity, "ntf_trail", "detrailme");
	if(FStrEq(Cmd_Argv(0), "detrailme2") && (Features & FEAT_DEVMODE))
		NTF_DetrailByClass(pEntity, "ntf_trail2", "detrailme2");
	if(FStrEq(Cmd_Argv(0), "detrailme3") && (Features & FEAT_DEVMODE))
		NTF_DetrailByClass(pEntity, "ntf_trail3", "detrailme3");
	if(FStrEq(Cmd_Argv(0), "detrailme4") && (Features & FEAT_DEVMODE))
		NTF_DetrailByClass(pEntity, "ntf_trail4", "detrailme4");
	if(FStrEq(Cmd_Argv(0), "detrailme5") && (Features & FEAT_DEVMODE))
		NTF_DetrailByClass(pEntity, "ntf_trail5", "detrailme5");

	//--- "toggleclip" / "angles" / "ntf_status" @000FF8xx ---------------------
	if(NeoTF_ToggleClipAnglesCommands(pEntity))
		return 0;

	//--- "neotf_admincam" / "togglecam" / "neotf_admincamoff" @000FF9EE -------
	if(NeoTF_AdminCamCommand(pEntity))
		return 0;

	//--- "neotf_cvar" @000FFF00 ----------------------------------------------
	if(NeoTF_AdminCvarCommand(pEntity))
		return 0;

	return 0;
}
