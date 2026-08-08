//=============================================================================
// ntf_specials.cpp -- NeoTF 1.9.0 per-class player specials and buildables.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). The binary
// address of every function is given in the comment above it, together with
// how the body was obtained:
//
//     "read from binary"  -- a direct transcription of the Hex-Rays output
//     "reconstructed"     -- the x87 condition-code sequence or a lost call
//                            argument had to be reasoned about; the comment
//                            says exactly what was reasoned and why
//
// GCC 2.95 compiles every float comparison into an fcom/fstsw/sahf pair that
// Hex-Rays renders as a swamp of `fps^1`/`c0`/`c2`/`c3` temporaries. Where the
// arithmetic itself was affected the function is NOT in this file at all --
// see the report for the list and the reason for each.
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

// NeoTFAntiGrenHealThink @ 00093ff0 calls NTF_Init_ITG / NTF_SetUseITG with an
// infotfgoal_t on the stack. That descriptor is 5216 bytes and is owned by the
// admin module, so this TU includes its header rather than re-declaring it.
#include "ntf_admin.h"

// ---------------------------------------------------------------------------
// TFC team colour, written as three bytes into a StatusIcon user message.
//
// Read from the inlined switch that appears verbatim in both
// NeoTFHoverBoardDeploy @ 000b87f4 and NeoTFHoverBoardThink @ 000b8e2c
// (1 = blue, 2 = red, 3 = yellow, 4 = green, anything else = white).
// ---------------------------------------------------------------------------
static void NeoTFWriteTeamColour(int iTeam)
{
	switch(iTeam)
	{
		case 1:  WRITE_BYTE(0);   WRITE_BYTE(0);   WRITE_BYTE(255); break;
		case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
		case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
		case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
		default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
	}
}

//=============================================================================
// SHARED BUILDABLE HELPERS
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFAdjustBuildVariables @ 00110370
//
// Read from binary. Called before a build attempt for the three classes whose
// buildables are aimed rather than dropped at the feet (sniper, soldier,
// medic): it clamps the aiming pitch into [-75, 20] and, if the player is
// holding +forward, cancels 1024 units/s of forward momentum so the buildable
// does not end up inside them.
//
// The two clamps are the only place the x87 status word matters here and both
// resolve unambiguously: the assignment is guarded by "C0 only" == less-than.
// ---------------------------------------------------------------------------
void NeoTFAdjustBuildVariables(edict_t *pEntity)
{
	if(pEntity->v.playerclass != CLASS_MEDIC && pEntity->v.playerclass != CLASS_SOLDIER && pEntity->v.playerclass != CLASS_SNIPER)
		return;

	if(!IsAlive(pEntity))
		return;

	if(pEntity->v.v_angle.x > 20)
		pEntity->v.v_angle.x = 20;
	if(pEntity->v.v_angle.x < -75)
		pEntity->v.v_angle.x = -75;

	if(pEntity->v.button & IN_FORWARD)
	{
		UTIL_MakeVectors(pEntity->v.v_angle);
		pEntity->v.velocity = pEntity->v.velocity - Vector(gpGlobals->v_forward.x * 1024, gpGlobals->v_forward.y * 1024, 0);
	}
}

// ---------------------------------------------------------------------------
// NeoTFBuildTime @ 001118ac / NeoTFBuildTimeConsole @ 001118ec
//
// Read from binary. The binary embeds the version string "1.9.0" and a
// COMPILE_TIME global emitted by the makefile; __DATE__ " " __TIME__ is the
// closest source-level equivalent.
// ---------------------------------------------------------------------------
void NeoTFBuildTime(edict_t *pEntity)
{
	char szMsg[256];
	sprintf(szMsg, "[NEOTF] Version %s built on %s\n", NTFVersion, __DATE__ " " __TIME__);
	NeoTFConsoleOutput(pEntity, szMsg);
}

void NeoTFBuildTimeConsole(void)
{
	NeoTFBuildTime(NULL);
}

// ---------------------------------------------------------------------------
// NeoTFDestroyBuildable @ 0010eac4
//
// Read from binary. Sets health to -1 on every live entity of the given
// classname (the buildables' own think functions treat health <= -1 as "self
// destruct") and returns how many were hit. Logs at ntf_feature_devmode 2 only
// if something was actually found, and at 3+ unconditionally.
//
// DEVIATION: the binary's return value is whatever happened to be in eax --
// the devmode cvar, or the UTIL_LogPrintf result. No caller consumes it, so
// this returns the far more useful hit count instead.
// ---------------------------------------------------------------------------
int NeoTFDestroyBuildable(char *pszClassname)
{
	CBaseEntity *pCEntity;
	int iFound;
	int iDevMode;

	pCEntity = NULL;
	iFound = 0;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, pszClassname))
	{
		if(pCEntity->pev->health > -1)
		{
			pCEntity->pev->health = -1;
			iFound++;
		}
	}

	iDevMode = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
	if(iDevMode > 2 || (iDevMode == 2 && iFound))
	{
		char szMsg[128];
		szMsg[0] = 0;
		sprintf(szMsg, "[NEOTF] NeoTFDestroyBuildable(): Found %d \"%s\".\n", iFound, pszClassname);
		UTIL_LogPrintf(szMsg);
	}

	return iFound;
}

// ---------------------------------------------------------------------------
// NeoTFInvulnerableMarker @ 00110654
//
// Read from binary. Spawns the spinning crowbar that sits over an invulnerable
// player's head for flTime seconds. Movetype 8 is MOVETYPE_NOCLIP and
// rendermode 1 is kRenderTransColor, both taken as raw constants out of the
// binary. NEOFLAG(pMarker, 5) tags it in the mod's own entity flag table.
// ---------------------------------------------------------------------------
void NeoTFInvulnerableMarker(edict_t *pEntity, float flTime)
{
	edict_t *pMarker;

	if(Features & FEAT_DISABLED)
		return;

	pMarker = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pMarker);
	pMarker->v.origin = pEntity->v.origin + Vector(0, 0, 40);
	pMarker->v.angles = pEntity->v.angles;
	pMarker->v.velocity = g_vecZero;
	pMarker->v.takedamage = DAMAGE_NO;
	pMarker->v.health = 1000000;
	pMarker->v.solid = SOLID_NOT;
	pMarker->v.owner = pEntity;
	pMarker->v.euser2 = pEntity;
	pMarker->v.fuser1 = gpGlobals->time + flTime;
	pMarker->v.iuser1 = pEntity->v.team;
	pMarker->v.movetype = MOVETYPE_NOCLIP;
	pMarker->v.renderamt = 255;
	pMarker->v.classname = MAKE_STRING("ntf_invulnerable");
	pMarker->v.rendermode = kRenderTransColor;
	pMarker->v.renderfx = kRenderFxNone;
	SET_MODEL(pMarker, "models/w_crowbar.mdl");
	NEOFLAG(pMarker, 5);
	pMarker->v.nextthink = gpGlobals->time;
}

// ---------------------------------------------------------------------------
// NeoTFInvulnerableMarkerThink @ 001107f8
//
// Read from binary. The 1000000 health / 999990 test is the mod's standard
// "has anything damaged this buildable" idiom and appears verbatim in every
// think function in this file.
// ---------------------------------------------------------------------------
bool NeoTFInvulnerableMarkerThink(edict_t *pEntity)
{
	edict_t *pOwner;
	bool bGone;

	pOwner = pEntity->v.euser2;

	if(pOwner->v.health < 1 || pOwner->v.deadflag)
	{
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.avelocity = Vector(0, 720, 0);
	pEntity->v.origin = pOwner->v.origin + Vector(0, 0, 40);

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone
	   || gpGlobals->time >= pEntity->v.fuser1
	   || pOwner->free
	   || pOwner->v.deadflag
	   || pEntity->v.health <= 999990
	   || pEntity->v.iuser1 != pOwner->v.team)
	{
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.25;
	return 1;
}

// ---------------------------------------------------------------------------
// NeoTFMaxspeedRestore @ 0009aff4
//
// Read from binary. Note the second parameter is an INT, not a float -- the
// mangled name is NeoTFMaxspeedRestore__FP7edict_si.
//
// Sets pev->maxspeed to iSpeed then clamps it down to the class ceiling. A
// feigned spy is left alone entirely. The sniper ceiling drops to 80 while a
// "laser_spot" belonging to them exists, i.e. while they are zoomed/charging.
// ---------------------------------------------------------------------------
void NeoTFMaxspeedRestore(edict_t *pEntity, int iSpeed)
{
	float flMax;

	if(NeoTFIsFeignedSpy(pEntity))
		return;

	pEntity->v.maxspeed = (float)iSpeed;

	switch(pEntity->v.playerclass)
	{
		case CLASS_SCOUT:
			flMax = 400;
			break;
		case CLASS_SNIPER:
			if(UTIL_FindEntityByOwner(pEntity, 0, "laser_spot"))
				flMax = 80;
			else
				flMax = 300;
			break;
		case CLASS_SOLDIER:
		case CLASS_CIVILIAN:
			flMax = 240;
			break;
		case CLASS_DEMOMAN:
			flMax = 280;
			break;
		case CLASS_MEDIC:
			flMax = 320;
			break;
		case CLASS_HWGUY:
			flMax = 230;
			break;
		case CLASS_PYRO:
		case CLASS_SPY:
		case CLASS_ENGINEER:
			flMax = 300;
			break;
		default:
			return;
	}

	if(pEntity->v.maxspeed > flMax)
		pEntity->v.maxspeed = flMax;
}

// ---------------------------------------------------------------------------
// NeoTFRoundOverRestore @ 0010eb84
//
// Read from binary. This is the single most useful function in the subsystem
// for recovering state: it resets exactly one counter per (playerclass,
// feature-bit) pair, which is what pins the meaning of most of the EntInfo /
// EntInfo2 slots named in ntf_specials.h.
//
// NOTE the soldier remote counter is gated on Features & 0x00080000, which
// neotf.h names FEAT_EXCLUSIVE. That is what the binary does; either the
// FEAT_ name or this gate is mislabelled. Flagged, not "fixed".
//
// The two leading cvar reads have their results discarded by Hex-Rays; they
// are almost certainly assigned to locals used by a code path the optimiser
// folded away, so they are kept as reads for fidelity.
// ---------------------------------------------------------------------------
void NeoTFRoundOverRestore(void)
{
	int i;
	int iIndex;
	edict_t *pPlayer;

	CVAR_GET_FLOAT("ntf_old_remotes");
	CVAR_GET_FLOAT("ntf_max_remotes");

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer || !pPlayer->v.netname)
			continue;

		iIndex = ENTINDEX(pPlayer);

		if(UTIL_FindEntityByOwner(pPlayer, 2, "ntf_displacer_zap"))
			NeoTFExecClientCommand(pPlayer, "kill;");

		if((Features2 & FEAT2_MORTAR) && EntInfo[iIndex].MortarMarker)
		{
			UTIL_KillEntityByOwner(pPlayer, 5, "ntf_mortarmarker");
			EntInfo[iIndex].MortarMarker = 0;
		}

		if(pPlayer->v.playerclass == CLASS_SCOUT)
		{
			if((Features & FEAT_TELEDISK) && EntInfo[iIndex].UsedTeleDisks)
				EntInfo[iIndex].UsedTeleDisks = 0;
			if(Features & FEAT_SHADOWRING)
				EntInfo2[iIndex].UsedShadowRing = 0;
		}

		if(pPlayer->v.playerclass == CLASS_SNIPER)
		{
			if((Features & FEAT_ANTIMISSILE) && EntInfo[iIndex].UsedAntiMissile)
				EntInfo[iIndex].UsedAntiMissile = 0;
			if(Features & FEAT_FLASHGREN)
				EntInfo[iIndex].UsedFlashGren = 0;
			if(Features2 & FEAT2_BEAMLADDER)
				EntInfo2[iIndex].UsedLadder = 0;
		}

		if(pPlayer->v.playerclass == CLASS_SOLDIER)
		{
			// See the note in the header comment about this feature bit.
			if(Features & FEAT_EXCLUSIVE)
				EntInfo[iIndex].UsedRemotes = 0;
			if((Features2 & FEAT2_SAMLAUNCHER) && EntInfo2[iIndex].UsedSAM)
				EntInfo2[iIndex].UsedSAM = 0;
			if((Features2 & FEAT2_TRIPMINE) && EntInfo2[iIndex].UsedTripmines)
				EntInfo2[iIndex].UsedTripmines = 0;
		}

		if(pPlayer->v.playerclass == CLASS_DEMOMAN)
		{
			if(Features & FEAT_LANDMINE)
				EntInfo[iIndex].UsedLandMines = 0;
			if(Features & FEAT_SENSORMINES)
				EntInfo[iIndex].UsedSensorMines = 0;
			if((Features2 & FEAT2_SABERDISC) && EntInfo2[iIndex].UsedSaberDisc)
				EntInfo2[iIndex].UsedSaberDisc = 0;
		}

		if(pPlayer->v.playerclass == CLASS_MEDIC)
		{
			if((Features & FEAT_ANTIGREN) && EntInfo[iIndex].UsedAntiGren)
				EntInfo[iIndex].UsedAntiGren = 0;
			if((Features2 & FEAT2_SNARKS) && EntInfo2[iIndex].UsedSnarks)
			{
				EntInfo2[iIndex].UsedSnarks = 0;
				EntInfo2[iIndex].SnarkCount = 0;
			}
		}

		if(pPlayer->v.playerclass == CLASS_HWGUY)
		{
			if((Features2 & FEAT2_AIRPOD) && EntBool[iIndex].AirPodOut)
			{
				UTIL_KillEntityByOwner(pPlayer, 5, "ntf_airpod");
				EntBool[iIndex].AirPodOut = 0;
			}
			if(Features2 & FEAT2_MORTAR)
			{
				UTIL_KillEntityByOwner(pPlayer, 5, "ntf_mortar");
				EntInfo[iIndex].UsedMortar = 0;
			}
			if(Features2 & FEAT2_POWERUP)
			{
				UTIL_KillEntityByOwner(pPlayer, 1, "ntf_hw_powerup");
				EntInfo2[iIndex].UsedPowerUp = 0;
			}
		}

		if(pPlayer->v.playerclass == CLASS_PYRO && (Features & FEAT_FREEZETHROWER))
			EntInfo[iIndex].UsedFreezeThrower = 0;

		if(pPlayer->v.playerclass == CLASS_SPY && (Features2 & FEAT2_HOVERBOARD) && EntBool[iIndex].HoverBoardOn)
		{
			UTIL_KillEntityByOwner(pPlayer, 1, "ntf_hoverboard");
			EntBool[iIndex].HoverBoardOn = 0;
		}

		if(pPlayer->v.playerclass == CLASS_ENGINEER)
		{
			if((Features & FEAT_MULTIGUN) && EntInfo[iIndex].UsedMultigun)
				EntInfo[iIndex].UsedMultigun = 0;
			// Bouncepad has no feature bit; 1.9 reads the cvar at point of use.
			if(CVAR_GET_FLOAT("ntf_feature_bouncepad") != 0)
			{
				UTIL_KillEntityByOwner(pPlayer, 5, "ntf_bouncepad");
				EntInfo2[iIndex].UsedBouncePad = 0;
			}
		}
	}
}

//=============================================================================
// SCOUT -- RADAR
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFRadar @ 001040b4
//
// 1.9 body, read from pseudocode with the branch polarities checked against the
// raw disassembly. This REPLACES the 1.1 body that used to live in neotf.cpp;
// it is a rewrite, not a delta. What changed:
//
//   * "buildspecial2" joins "radar" / "_special"
//   * range 1024 -> 2048; the 1.1 CLASS_SCOUT gate is GONE from the function
//     itself (only the deadflag test remains -- see the note below)
//   * beams are emitted as raw TE_BEAMENTS instead of PrivateBeamToEnt
//   * three categories instead of two, gated by PlayerVar[].radarmode:
//         bit 0  players            green  (0,255,0)
//         bit 1  TFC buildings      yellow (255,255,0)   <- was red in 1.1
//         bit 2  NeoTF multiguns    red    (255,0,0)     <- new
//     radarmode 0 means "scan all", so each test is (!mode || (mode & bit))
//   * TFC building list gains building_teleporter and detpack
//   * spectators and dead players are skipped
//   * the summary line is picked from a 7-way switch on radarmode
//   * NeoTFLogCommand("ntf_radar_ping") added
//
// NOTE ON THE CLASS GATE: the 1.1 source tested pev->playerclass == CLASS_SCOUT
// here. The 1.9 disassembly has no such test in this function -- the only entry
// guard is pev->deadflag. Leaving it out to match the binary; if the gate is
// wanted it belongs at the NeoTFClientCommand call site.
//
// NOTE ON THE detpack TEST: Hex-Rays renders the radarmode test as binding only
// to the final `detpack` strcmp. That is an operator-precedence artefact of the
// decompiler; it is applied to the whole building group here, which is the only
// reading under which radarmode bit 1 does anything useful.
// ---------------------------------------------------------------------------
void NeoTFRadar(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	edict_t *pFound;
	int iPlayers, iTFCMechs, iNeoMechs;
	int iMode;
	int i;
	float flDist;
	int iBright;
	char szText[512];

	iPlayers = 0;
	iTFCMechs = 0;
	iNeoMechs = 0;
	iMode = PlayerVar[ENTINDEX(pEntity) - 1].radarmode;

	if(!FStrEq(Cmd_Argv(0), "radar") && !FStrEq(Cmd_Argv(0), "buildspecial2") && !FStrEq(Cmd_Argv(0), "_special"))
		return;

	if(pEntity->v.deadflag)
		return;

	if(gpGlobals->time - EntTimes[ENTINDEX(pEntity)].LastRadar <= RADAR_INTERVAL)
		return;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 2048))
	{
		pFound = pCEntity->pev->pContainingEntity;
		flDist = (pCEntity->pev->origin - pEntity->v.origin).Length();
		iBright = (int)((2048 - flDist) * 192 / 2048);
		if(iBright < 0)
			iBright = 0;
		iBright += 16;

		if(FStrEq(STRING(pCEntity->pev->classname), "player")
		   && !FStrEq(NeoTFGetTeamName(pCEntity->pev->team), "SPECTATOR")
		   && IsAlive(pFound)
		   && ENTINDEX(pFound) != ENTINDEX(pEntity)
		   && (!iMode || (iMode & 1)))
		{
			MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pEntity);
				WRITE_BYTE(TE_BEAMENTS);
				WRITE_SHORT(ENTINDEX(pEntity));
				WRITE_SHORT(ENTINDEX(pFound));
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(1);			// start frame
				WRITE_BYTE(10);			// frame rate
				WRITE_BYTE(10);			// life
				WRITE_BYTE(10);			// line width
				WRITE_BYTE(0);			// noise
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
				WRITE_BYTE(iBright);
				WRITE_BYTE(2);			// scroll speed
			MESSAGE_END();
			iPlayers++;
		}

		if((FStrEq(STRING(pCEntity->pev->classname), "building_sentrygun")
		    || FStrEq(STRING(pCEntity->pev->classname), "building_dispenser")
		    || FStrEq(STRING(pCEntity->pev->classname), "building_teleporter")
		    || FStrEq(STRING(pCEntity->pev->classname), "detpack"))
		   && (!iMode || (iMode & 2)))
		{
			MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pEntity);
				WRITE_BYTE(TE_BEAMENTS);
				WRITE_SHORT(ENTINDEX(pEntity));
				WRITE_SHORT(ENTINDEX(pFound));
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(1);
				WRITE_BYTE(10);
				WRITE_BYTE(10);
				WRITE_BYTE(10);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
				WRITE_BYTE(iBright);
				WRITE_BYTE(2);
			MESSAGE_END();
			iTFCMechs++;
		}

		for(i = 0; i < MGTYPE_COUNT; i++)
		{
			if(FStrEq(STRING(pCEntity->pev->classname), NeoTFMGType[i]) && (!iMode || (iMode & 4)))
			{
				MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pEntity);
					WRITE_BYTE(TE_BEAMENTS);
					WRITE_SHORT(ENTINDEX(pEntity));
					WRITE_SHORT(ENTINDEX(pFound));
					WRITE_SHORT(precached_models[0]);
					WRITE_BYTE(1);
					WRITE_BYTE(10);
					WRITE_BYTE(10);
					WRITE_BYTE(10);
					WRITE_BYTE(0);
					WRITE_BYTE(255);
					WRITE_BYTE(0);
					WRITE_BYTE(0);
					WRITE_BYTE(iBright);
					WRITE_BYTE(2);
				MESSAGE_END();
				iNeoMechs++;
			}
		}
	}

	EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "buttons/bell1.wav", 1.0, 0.8, 0, 100);

	szText[0] = 0;
	switch(iMode)
	{
		case 1:
			sprintf(szText, "> In range: %d Players.\n", iPlayers);
			break;
		case 2:
			sprintf(szText, "> In range: %d TFCmechs.\n", iTFCMechs);
			break;
		case 3:
			sprintf(szText, "> In range: %d Players, %d TFCmechs.\n", iPlayers, iTFCMechs);
			break;
		case 4:
			sprintf(szText, "> In range: %d NeoTFmechs.\n", iNeoMechs);
			break;
		case 5:
			sprintf(szText, "> In range: %d Players, %d NeoTFmechs.\n", iPlayers, iNeoMechs);
			break;
		case 6:
			sprintf(szText, "> In range: %d TFCmechs, %d NeoTFmechs.\n", iTFCMechs, iNeoMechs);
			break;
		default:
			sprintf(szText, "> In range: %d Players, %d TFCmechs, %d NeoTFmechs.\n", iPlayers, iTFCMechs, iNeoMechs);
			break;
	}
	NeoTFTalkEntity(pEntity, szText);

	EntTimes[ENTINDEX(pEntity)].LastRadar = gpGlobals->time;
	NeoTFLogCommand(pEntity, "ntf_radar_ping");
}

//=============================================================================
// SNIPER -- FLASH GRENADE
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFFlashGren @ 00105178
//
// 1.9 body, read from pseudocode with the throw maths and every condition-code
// branch checked against the raw disassembly. REPLACES the 1.1 body from
// neotf.cpp. Changes:
//
//   * ammo cap is the clamped cvar ntf_flashgren_ammo (0..4), not FLASHGREN_AMMO
//   * the prime timestamp lives in EntInfo[player].FlashGrenPrimed (a float in
//     an int slot, +88) and the detonation deadline in
//     EntTimes[grenade].FlashDetonateTime (+36)
//   * NeoTFLogCommand "ntf_primed_flashgren" / "ntf_throw_flashgren" added
//   * the status icon is green (0,255,0), not orange; the separate ammo message
//     1.1 sent on prime is gone; EntBool[].AirPodOut is cleared on prime
//   * the throw is real toss maths instead of a flat v_forward*400
//
// The `(sw & 0x44) == 0x40` tests on the prime timestamp are EQUALITY tests
// against zero (the 0x44 mask drops C0, so it cannot express less-than).
// ---------------------------------------------------------------------------
void NeoTFFlashGren(edict_t *pEntity)
{
	int iIndex;
	int iMaxAmmo;
	edict_t *pFlash;
	Vector vecAngles;
	float flPitchScale;
	float flSpeed;

	iMaxAmmo = (int)NTF_SetCvarLimits("ntf_flashgren_ammo", 0, 4);
	iIndex = ENTINDEX(pEntity);

	if(FStrEq(Cmd_Argv(0), "+gren2") || FStrEq(Cmd_Argv(0), "primetwo"))
	{
		if(!pEntity->v.deadflag
		   && EntInfo[iIndex].UsedFlashGren < iMaxAmmo
		   && pEntity->v.playerclass == CLASS_SNIPER
		   && EntInfo[iIndex].FlashGrenPrimed == 0)
		{
			NeoTFLogCommand(pEntity, "ntf_primed_flashgren");
			EntInfo[iIndex].FlashGrenPrimed = gpGlobals->time;
			EntInfo[iIndex].UsedFlashGren++;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
				WRITE_BYTE(1);
				WRITE_CHAR(100);
				WRITE_CHAR(95);
				WRITE_STRING("concussiongrenade");
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
			MESSAGE_END();

			EntBool[iIndex].AirPodOut = 0;
		}
	}

	if(FStrEq(Cmd_Argv(0), "-gren2") || FStrEq(Cmd_Argv(0), "throwgren"))
	{
		if(!pEntity->v.deadflag
		   && pEntity->v.playerclass == CLASS_SNIPER
		   && EntInfo[iIndex].FlashGrenPrimed != 0)
		{
			NeoTFLogCommand(pEntity, "ntf_throw_flashgren");

			// Standard HL/TFC hand-grenade toss: aim is v_angle biased by the
			// current punchangle, the pitch is squashed towards the horizon,
			// and the launch speed falls off as the player looks up.
			vecAngles = pEntity->v.v_angle + pEntity->v.punchangle;
			if(vecAngles.x >= 0)
				flPitchScale = 1.111111111111111;
			else
				flPitchScale = 0.8888888888888888;
			vecAngles.x = vecAngles.x * flPitchScale - 10;

			flSpeed = (90 - vecAngles.x) * 4;
			if(flSpeed > 500)
				flSpeed = 500;

			UTIL_MakeVectors(vecAngles);

			pFlash = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
			m_DispatchSpawn(pFlash);
			pFlash->v.origin = pEntity->v.origin + gpGlobals->v_forward * 16;
			pFlash->v.owner = pEntity;
			pFlash->v.angles = Vector(0, vecAngles.y, 0);
			pFlash->v.velocity = gpGlobals->v_forward * flSpeed + pEntity->v.velocity + Vector(0, 0, 128);
			pFlash->v.movetype = MOVETYPE_BOUNCE;
			pFlash->v.takedamage = DAMAGE_NO;
			pFlash->v.health = 1;
			pFlash->v.nextthink = gpGlobals->time;
			pFlash->v.gravity = 0.5;
			pFlash->v.solid = SOLID_BBOX;
			pFlash->v.friction = 0.8;
			SET_MODEL(pFlash, "models/conc_grenade.mdl");
			NEOFLAG(pFlash, 1);
			UTIL_SetSize(VARS(pFlash), Vector(0, 0, 0), Vector(0, 0, 0));
			pFlash->v.classname = MAKE_STRING("ntf_flashgren");

			EntTimes[ENTINDEX(pFlash)].FlashDetonateTime = EntInfo[iIndex].FlashGrenPrimed + 4;
			EntInfo[iIndex].FlashGrenPrimed = 0;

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
}

// ---------------------------------------------------------------------------
// NeoTFFlashThink @ 001057b0  (NeoTFFlashThink__FP7edict_s)
//
// 1.9 body, re-read from the disassembly. REPLACES the 1.1 body from neotf.cpp.
// Three exits, not two:
//
//   deadline not reached       -> damp velocity, re-think        (00105d33)
//   deadline reached, and the
//   grenade sits in a respawn  -> xflare burst + log, NO think   (0010580f)
//   deadline reached otherwise -> flash every visible player     (00105910)
//
// Points where this differs from the previous reconstruction, each cited:
//
//   * UTIL_IsInRespawn(pEntity, 512) is called unconditionally at 001057c5,
//     BEFORE the deadline test, and selects the fizzle arm at 00105805.
//   * The TE_SPRITE "sprites/xflare1.spr" burst belongs to the fizzle arm
//     (0010583d), not to the end of the normal detonation -- the normal path
//     emits no sprite at all.
//   * The fizzle arm returns without touching nextthink (00105909 jumps to the
//     epilogue at 00105d9e).
//   * The TE_BEAMCYLINDER shockwave has its OWN range window, and it is not the
//     flash's 512: 001059da compares the truncated distance against the 8-byte
//     double 384.0 at .rodata 00144aa0 with `and ah,5` (>=, not >), and
//     001059eb rejects anything past 2047. The same 384.0 is the cylinder's
//     height at 00105a90 -- the previous body used FLASHGREN_RANGE there.
//   * The blind test is a separate, second sqrt against the float 512.0 at
//     00144aa8 with `and ah,45 / cmp ah,1` (strictly <), 00105bfa.
//   * There is a "SPECTATOR" team-name arm at 00105c3d that was missing.
//   * The ally bit is TeamAlly[owner-1] >> (victim-1), 00105c66 -- the previous
//     body shifted by victim, off by one.
//   * The fade is UTIL_ScreenFade(victim, (255,255,255), 4.0, 2.0, 255, 0) at
//     00105cd1, not CBaseEntity::ScreenFade with 5/3.
//   * The not-yet arm damps velocity ONCE under an OR of FL_ONGROUND and
//     waterlevel (00105d33/00105d3c both reach the single fmul at 00105d45),
//     not twice under two separate ifs.
// ---------------------------------------------------------------------------
void NeoTFFlashThink(edict_t *pEntity)
{
	CBaseEntity *pCVictim;
	edict_t     *pVictim;
	edict_t     *pOwner;
	bool         bInRespawn;
	bool         bSelf;
	bool         bFlash;
	bool         bGone;
	int          i;
	int          iDist;
	int          iSprite;

	// 001057c5 -- evaluated once, before the deadline test.
	bInRespawn = UTIL_IsInRespawn(pEntity, 512);

	// 001057ed: and ah,45 / dec ah / cmp ah,40 / jnb  ==  deadline > time
	if(EntTimes[ENTINDEX(pEntity)].FlashDetonateTime > gpGlobals->time)
	{
		// ---- still cooking --------------------------------------- 00105d33
		if((pEntity->v.flags & FL_ONGROUND) || pEntity->v.waterlevel)
			pEntity->v.velocity = pEntity->v.velocity * 0.5;

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return;
	}

	if(bInRespawn)
	{
		// ---- fizzled inside a respawn ---------------------------- 0010580f
		iSprite = PRECACHE_MODEL("sprites/xflare1.spr");

		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pEntity->v.origin);
			WRITE_BYTE(TE_SPRITE);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_SHORT(iSprite);
			WRITE_BYTE(3);				// scale
			WRITE_BYTE(255);			// brightness
		MESSAGE_END();

		pOwner = pEntity->v.owner;
		bGone = false;
		if(!pOwner || !OFFSET(pOwner))
			bGone = true;

		// 001058f3 -- the owner is passed as BOTH the actor and the target.
		if(!bGone && !pOwner->free)
			NeoTFLogTriggerCommand(pOwner, "ntf_respawn_destroyed_flashgren", pOwner);

		pEntity->v.flags |= FL_KILLME;
		return;					// 00105909 -> epilogue, nextthink untouched
	}

	// ---- detonation ---------------------------------------------- 00105910
	EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart15.wav", 1.0, 0.8, 0, 100);

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pCVictim = UTIL_PlayerByIndex(i);
		if(pCVictim == NULL)
			continue;

		pVictim = pCVictim->pev->pContainingEntity;

		// shockwave window: 384 .. 2047, on the truncated distance
		iDist = (int)(pEntity->v.origin - pCVictim->pev->origin).Length();
		if(iDist >= 384.0 && iDist <= 2047)
		{
			MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pVictim);
				WRITE_BYTE(TE_BEAMCYLINDER);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 384.0);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(0);			// start frame
				WRITE_BYTE(0);			// frame rate
				WRITE_BYTE(5);			// life
				WRITE_BYTE(128);		// width
				WRITE_BYTE(0);			// noise
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(196);		// brightness
				WRITE_BYTE(0);			// speed
			MESSAGE_END();
		}

		bSelf = (ENTINDEX(pVictim) == ENTINDEX(pEntity->v.owner));	// 00105b8e

		bFlash = false;
		if(FVisible(pEntity->v.origin, pVictim)
		   && (pEntity->v.origin - pCVictim->pev->origin).Length() < 512.0)
		{
			if(bSelf)
				bFlash = true;
			else if(pCVictim->pev->team != pEntity->v.owner->v.team
			        && strcmp(NeoTFGetTeamName(pCVictim->pev->team), "SPECTATOR") != 0
			        && !((TeamAlly[pEntity->v.owner->v.team - 1]
			              >> (pCVictim->pev->team - 1)) & 1))
				bFlash = true;
			else if(CVAR_GET_FLOAT("ntf_flashgren_hurt_team") != 0)
				bFlash = true;
		}

		if(bFlash)
		{
			// 00105cd1 -- always a full white fade; 1.1 already commented that
			// the distance-scaled alpha "wasn't powerful enough"
			UTIL_ScreenFade(pCVictim, Vector(255, 255, 255), 4.0, 2.0, 255, 0);

			if(bSelf)
				NeoTFLogCommand(pEntity->v.owner, "ntf_flashgren_against_self");
			else
				NeoTFLogTriggerCommand(pEntity->v.owner, "ntf_flashgren", pVictim);
		}
	}

	pEntity->v.flags |= FL_KILLME;
	pEntity->v.nextthink = gpGlobals->time + 0.1;
}

//=============================================================================
// PYRO -- FREEZETHROWER (CRYOGEN)
//=============================================================================

// ---------------------------------------------------------------------------
// Cryogen beam: three overlapping TE_BEAMPOINTS from the pyro to the target.
// Identical in the cure-a-teammate and freeze-an-enemy paths; read from the
// binary, which emits all three inline in both places.
// ---------------------------------------------------------------------------
static void NeoTFCryoBeam(edict_t *pEntity, edict_t *pTarget, int iFrameRate,
                          int iWidth, int iNoise, int iR, int iG, int iB, int iSpeed)
{
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMPOINTS);
		WRITE_COORD(pEntity->v.origin.x);
		WRITE_COORD(pEntity->v.origin.y);
		WRITE_COORD(pEntity->v.origin.z + 16);
		WRITE_COORD(pTarget->v.origin.x);
		WRITE_COORD(pTarget->v.origin.y);
		WRITE_COORD(pTarget->v.origin.z + 16);
		WRITE_SHORT(precached_models[3]);
		WRITE_BYTE(1);				// start frame
		WRITE_BYTE(iFrameRate);
		WRITE_BYTE(5);				// life
		WRITE_BYTE(iWidth);
		WRITE_BYTE(iNoise);
		WRITE_BYTE(iR);
		WRITE_BYTE(iG);
		WRITE_BYTE(iB);
		WRITE_BYTE(255);			// brightness
		WRITE_BYTE(iSpeed);
	MESSAGE_END();
}

static void NeoTFCryoBeamTriple(edict_t *pEntity, edict_t *pTarget)
{
	NeoTFCryoBeam(pEntity, pTarget, 0,  20, 96, 255, 255, 255, 150);
	NeoTFCryoBeam(pEntity, pTarget, 10, 20, 64, 128, 128, 255, 100);
	NeoTFCryoBeam(pEntity, pTarget, 10, 25, 64,  96,  96, 255, 100);
}

// ---------------------------------------------------------------------------
// NeoTFFreezeThrower @ 00098be4
//
// The command handler. Read from pseudocode; every message argument was
// recovered from the raw disassembly (Hex-Rays drops them all), and every
// float branch was taken from the mask/cmp shape rather than from Hex-Rays.
//
// Two completely different behaviours share one weapon, split by NeoTFGetIFF:
//   IFF 1/2 (friendly)  -> put out a burning team mate's fire
//   IFF 3   (enemy)     -> freeze them in place
//
// Two independent 2.8-second message rate limits live in EntTimes:
//   FreezeA (+116)  "No targets in range"
//   FreezeB (+120)  "ammo remaining: 0"
// and the three hard-rejection messages share NextTalk (+80), stamped forward
// by 1.0 s exactly as NeoTFNoSpamTalkEntity does it.
// ---------------------------------------------------------------------------
void NeoTFFreezeThrower(edict_t *pEntity)
{
	int iMax;
	int iIndex;
	int iTarget;
	int iIFF;
	int i;
	bool bBlocked;
	edict_t *pTarget;
	edict_t *pPlayer;
	edict_t *pFreeze;
	edict_t *pBlast;
	CBaseEntity *pCEntity;
	CBaseEntity *pCTarget;
	char szMsg[80];
	char szSay[192];

	iMax = (int)NTF_SetCvarLimits("ntf_max_cryogen", 1, 255);
	iIndex = ENTINDEX(pEntity);

	if(!FStrEq(Cmd_Argv(0), "buildspecial2") && !FStrEq(Cmd_Argv(0), "freeze"))
		return;
	if(pEntity->v.deadflag)
		return;

	// --- out of cryogen ------------------------------------------------------
	if(EntInfo[iIndex].UsedFreezeThrower >= iMax)
	{
		if(Features & FEAT_STATUSBAR)
		{
			if(gpGlobals->time - 2.8 > EntTimes[iIndex].FreezeB)
			{
				NeoTFSendStatusBarText(pEntity, "[Freezethrower: ammo remaining: 0]\n", 1, -1);
				EntTimes[iIndex].FreezeB = gpGlobals->time;
			}
			return;
		}
		NeoTFNoSpamTalkEntity(pEntity, "> You're out of freeze ammo.\n");
		return;
	}

	// --- only one victim at a time -------------------------------------------
	if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_freezethrower"))
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You already have one victim frozen.\n");
		return;
	}

	pTarget = NeoTFFindEntityForward(pEntity, 272, pEntity->v.view_ofs);

	if(!pTarget || !NeoTFIsPlayer(pTarget) || pTarget->v.deadflag)
	{
		// Note: when the status bar feature is off the binary says nothing at
		// all here -- there is no chat fallback on this path.
		if(Features & FEAT_STATUSBAR)
		{
			if(gpGlobals->time - 2.8 > EntTimes[iIndex].FreezeA)
			{
				sprintf(szMsg, "[Freezethrower: No targets in range.  Ammo: %d]\n",
				        iMax - EntInfo[iIndex].UsedFreezeThrower);
				NeoTFSendStatusBarText(pEntity, szMsg, 1, -1);
				EntTimes[iIndex].FreezeA = gpGlobals->time;
			}
		}
		return;
	}

	iTarget = ENTINDEX(pTarget);
	iIFF = NeoTFGetIFF(pEntity, pTarget);

	// =========================================================================
	// FRIENDLY -- douse a burning team mate
	// =========================================================================
	if(iIFF == 1 || iIFF == 2)
	{
		if(EntTimes[iTarget].NextHeal > gpGlobals->time && !pTarget->v.waterlevel)
		{
			NeoTFCryoBeamTriple(pEntity, pTarget);
			EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart9.wav", 1.0, 0.8, 0, 100);

			// Faking full submersion is how the fire is put out.
			pTarget->v.waterlevel = 3;
			NeoTFLogTriggerCommand(pEntity, "Pyro_Cryogen_Cured_Flames", pTarget);
			EntTimes[iTarget].NextHeal = 0;
			EntInfo[iIndex].UsedFreezeThrower++;
			pEntity->v.frags = pEntity->v.frags + 1;

			for(i = 1; i <= gpGlobals->maxClients; i++)
			{
				pPlayer = INDEXENT(i);
				if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "")
				   && pPlayer->v.team == pEntity->v.team)
				{
					sprintf(szSay, "%s put out %s's fire with Cryogen.\n",
					        STRING(pEntity->v.netname), STRING(pTarget->v.netname));
					ClientPrint(&pPlayer->v, HUD_PRINTNOTIFY, szSay);
				}
			}
		}
		return;
	}

	if(iIFF != 3)
		return;

	// =========================================================================
	// ENEMY -- freeze them where they stand
	// =========================================================================
	if(!(pTarget->v.flags & FL_ONGROUND))
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Your Enemy must have both feet on the ground to be frozen.\n");
		return;
	}

	// no-build / no-grenade zones disable the weapon
	bBlocked = false;
	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pTarget->v.origin, 48))
	{
		if(FStrEq(STRING(pCEntity->pev->classname), "func_nobuild")
		   || FStrEq(STRING(pCEntity->pev->classname), "func_nogrenades"))
			bBlocked = true;
	}
	if(bBlocked)
	{
		if(EntTimes[iIndex].NextTalk < gpGlobals->time)
		{
			sprintf(szMsg, "[Freezethrower: Inoperable in this area.  Ammo: %d]\n",
			        iMax - EntInfo[iIndex].UsedFreezeThrower);
			if(Features & FEAT_STATUSBAR)
				NeoTFSendStatusBarText(pEntity, szMsg, 1, -1);
			else
				NeoTFTalkEntity(pEntity, szMsg);
			EntTimes[iIndex].NextTalk = gpGlobals->time + 1.0;
		}
		return;
	}

	if(NeoTFIsInvulnerable(pTarget))
	{
		if(EntTimes[iIndex].NextTalk < gpGlobals->time)
		{
			sprintf(szMsg, "[Freezethrower: Target is Invulnerable.  Ammo: %d]\n",
			        iMax - EntInfo[iIndex].UsedFreezeThrower);
			if(Features & FEAT_STATUSBAR)
				NeoTFSendStatusBarText(pEntity, szMsg, 1, -1);
			else
				NeoTFTalkEntity(pEntity, szMsg);
			EntTimes[iIndex].NextTalk = gpGlobals->time + 1.0;
		}
		return;
	}

	// somebody else already has them
	bBlocked = false;
	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_freezethrower"))
	{
		if(pCEntity->pev->euser2 == pTarget && pCEntity->pev->owner != pEntity)
			bBlocked = true;
	}
	if(bBlocked)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Enemy already frozen by another.\n");
		return;
	}

	// --- the pyro is standing in water: self-inflicted popsicle --------------
	if(pEntity->v.waterlevel > 1)
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
			WRITE_BYTE(1);
			WRITE_STRING("dmg_cold");
			WRITE_BYTE(255);
			WRITE_BYTE(128);
			WRITE_BYTE(0);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity);
			WRITE_BYTE((int)pEntity->v.armorvalue);
			WRITE_BYTE((int)pEntity->v.health);
			WRITE_LONG(DMG_FREEZE);
			WRITE_COORD(0);
			WRITE_COORD(0);
			WRITE_COORD(0);
		MESSAGE_END();

		if(pEntity->v.armorvalue > 0)
			pEntity->v.armorvalue = 0;
		if(pEntity->v.health > 1.0)
			pEntity->v.health = 1.0;

		pBlast = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBlast);
		pBlast->v.origin = pEntity->v.origin;
		pBlast->v.velocity = g_vecZero;
		pBlast->v.dmg = 250;
		pBlast->v.owner = pEntity;
		pBlast->v.effects |= EF_NODRAW;
		pBlast->v.nextthink = gpGlobals->time;
		pBlast->v.classname = MAKE_STRING("ntf_cryo_blast");

		EntInfo[iIndex].UsedFreezeThrower++;
		NeoTFTalkEntity(pEntity, "> MALFUNCTION: Cryogen + Water = Pyro Popsicle!\n");
		return;
	}

	// --- freeze --------------------------------------------------------------
	pFreeze = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pFreeze);
	pFreeze->v.origin = pTarget->v.origin + Vector(0, 0, 40);
	pFreeze->v.angles = Vector(0, pEntity->v.v_angle.y + 180, 0);
	if(pFreeze->v.angles.y >= 360)
		pFreeze->v.angles.y -= 360;		// see the note on NeoTFShadowRing
	pFreeze->v.velocity = g_vecZero;
	pFreeze->v.takedamage = DAMAGE_NO;
	pFreeze->v.health = 1000000;
	pFreeze->v.owner = pEntity;
	pFreeze->v.euser1 = pEntity;
	pFreeze->v.euser2 = pTarget;
	pFreeze->v.iuser2 = 4;				// fire on the first think
	pFreeze->v.movetype = MOVETYPE_NOCLIP;
	pFreeze->v.solid = SOLID_NOT;
	pFreeze->v.team = pEntity->v.team;
	pFreeze->v.effects &= EF_LIGHT;		// yes, AND -- read from the binary
	pFreeze->v.classname = MAKE_STRING("ntf_freezethrower");
	pFreeze->v.nextthink = gpGlobals->time + 1.0;

	EntInfo[iIndex].UsedFreezeThrower++;
	EntTimes[iTarget].NextFreeze = gpGlobals->time + (NeoTFIsFlagCarrier(pTarget) ? 1.5 : 5.0);
	NeoTFLogTriggerCommand(pEntity, "ntf_freezethrower", pTarget);

	if(Features & FEAT_STATUSBAR)
	{
		sprintf(szMsg, "[Freezethrower: ammo remaining: %d]\n",
		        iMax - EntInfo[iIndex].UsedFreezeThrower);
		NeoTFSendStatusBarText(pEntity, szMsg, 0, -1);
	}

	NeoTFCryoBeamTriple(pEntity, pTarget);

	EntInfo[iTarget].SavedMaxspeed = (int)pTarget->v.maxspeed;
	EntBool[iTarget].Frozen = 1;
	pTarget->v.maxspeed = 1.0;
	EMIT_SOUND_DYN2(pTarget, CHAN_VOICE, "debris/beamstart9.wav", 1.0, 0.8, 0, 100);
	pTarget->v.renderamt = 48;
	pTarget->v.renderfx = 19;			// kRenderFxGlowShell-ish; raw value
	pTarget->v.rendercolor = Vector(96, 96, 96);

	MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pTarget);
		WRITE_BYTE(1);
		WRITE_STRING("dmg_cold");
		WRITE_BYTE(255);
		WRITE_BYTE(128);
		WRITE_BYTE(0);
	MESSAGE_END();

	NeoTFTalkEntity(pTarget, "> You are now Frozen to this spot.\n");

	pCTarget = CBaseEntity::Instance(pTarget);
	UTIL_ScreenFade(pCTarget, Vector(0, 0, 255), 5, 2, 128, 4);
}

// ---------------------------------------------------------------------------
// NeoTFFreezeThrowerThink @ 0009a1a8
//
// Read from pseudocode with EVERY float branch re-derived from raw disassembly,
// because this function decides gameplay outcomes and a flipped polarity here
// would be silent. The x87 idioms present, and what each decodes to:
//
//   and ah,0x45 / cmp ah,1    / je   -> ST(0) <  operand   (C0 alone)
//   and ah,0x45 / cmp ah,0x40 / je   -> ST(0) == operand   (C3 alone)
//   and ah,0x44 / xor ah,0x40 / jne  -> NOT equal (0x44 drops C0 entirely)
//   and ah,0x45 /              je    -> ST(0) >  operand   (no flags at all)
//
// That last form -- a bare `and` with no `cmp`, testing the mask against zero
// via ZF -- appears twice here and is the one that is easiest to misread.
//
// The entity is a per-victim marker: euser2 is the frozen player, euser1 the
// pyro who froze them. EntBool[].Frozen (+9) and EntInfo[].SavedMaxspeed (+76)
// are the shared state, cleared together on every exit.
// ---------------------------------------------------------------------------
bool NeoTFFreezeThrowerThink(edict_t *pEntity)
{
	edict_t *pVictim;
	edict_t *pOwner;
	edict_t *pBlast;
	CBaseEntity *pCVictim;
	Vector vecFade;
	Vector vecOfs;
	bool bGone;
	int iVictim;
	int iZOfs;
	int iBlood;
	float flDrain;

	vecFade = Vector(0, 0, 255);
	vecOfs = g_vecZero;

	pVictim = pEntity->v.euser2;
	pOwner = pEntity->v.euser1;
	iVictim = ENTINDEX(pVictim);

	// --- victim died or logged out -------------------------------------------
	if(pVictim->v.health < 1.0 || (pVictim->v.deadflag && !NeoTFIsFeignedSpy(pVictim)))
	{
		EntInfo[iVictim].SavedMaxspeed = 0;
		EntBool[iVictim].Frozen = 0;
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	// --- ride the victim; a feigned spy is lying down -------------------------
	if(NeoTFIsFeignedSpy(pVictim))
		vecOfs = Vector(0, 0, -32);
	pEntity->v.origin = pVictim->v.origin + vecOfs;

	// --- pin them in place ---------------------------------------------------
	// `fld victim.velocity.z; fldz; fcomp st(1); cmp ah,1; jne` => 0 < vel.z.
	if(pVictim->v.velocity.z > 0)
		pVictim->v.velocity.z = -pVictim->v.velocity.z;
	UTIL_MakeVectors(pVictim->v.velocity);
	if(pVictim->v.maxspeed != 1.0)
		pVictim->v.maxspeed = 1.0;

	// --- every fifth think, bite ---------------------------------------------
	if(pEntity->v.iuser2 == 4)
	{
		flDrain = (float)(int)((RANDOM_FLOAT(0, 4) + 1) * 3);
		if(pVictim->v.armorvalue < flDrain)
			pVictim->v.armorvalue = 0;
		else
			pVictim->v.armorvalue -= flDrain;

		if(pVictim->v.armorvalue == 0 && pVictim->v.health < 4.0)
		{
			// ---- the freeze kill: shatter into an ice burst ----
			NeoTFMaxspeedRestore(pVictim, EntInfo[iVictim].SavedMaxspeed);
			EntBool[iVictim].Frozen = 0;
			EntInfo[iVictim].SavedMaxspeed = 0;
			pVictim->v.renderfx = kRenderFxNone;
			pVictim->v.renderamt = 255;

			pCVictim = CBaseEntity::Instance(pVictim);
			UTIL_ScreenFade(pCVictim, vecFade, 0, 2, 0, 0);

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pVictim);
				WRITE_BYTE(0);
				WRITE_STRING("dmg_cold");
				WRITE_BYTE(255);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_PARTICLEBURST);
				WRITE_COORD(pVictim->v.origin.x);
				WRITE_COORD(pVictim->v.origin.y);
				WRITE_COORD(pVictim->v.origin.z);
				WRITE_SHORT(136);		// radius
				WRITE_BYTE(255);		// colour index
				WRITE_BYTE(10);			// duration
			MESSAGE_END();

			pBlast = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBlast);
			pBlast->v.dmg = 50;

			iZOfs = 36;
			if(pVictim->v.flags & FL_DUCKING)
				iZOfs = 0;
			else if(NeoTFIsFeignedSpy(pVictim))
				iZOfs = -32;
			pBlast->v.origin = Vector(pVictim->v.origin.x, pVictim->v.origin.y,
			                          pVictim->v.origin.z + iZOfs);
			pBlast->v.velocity = g_vecZero;

			// the marker re-points at the pyro so the kill is credited there
			pEntity->v.euser2 = pOwner;
			pBlast->v.owner = pOwner;
			pBlast->v.effects |= EF_NODRAW;
			pBlast->v.nextthink = gpGlobals->time;
			pBlast->v.classname = MAKE_STRING("ntf_cryo_blast");

			pEntity->v.health = -1;
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		// ---- ordinary tick of damage ----
		if(pVictim->v.armorvalue == 0)
			pVictim->v.health -= 3.0;
		pVictim->v.dmg_inflictor = pEntity;
		UTIL_EmitPlayerPainSound(pVictim);

		iBlood = PRECACHE_MODEL("sprites/blood.spr");
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BLOODSPRITE);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + 24);
			WRITE_SHORT(iBlood);
			WRITE_SHORT(iBlood);
			WRITE_BYTE(250);		// colour index
			WRITE_BYTE(10);			// scale
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pVictim);
			WRITE_BYTE((int)pVictim->v.armorvalue);
			WRITE_BYTE((int)pVictim->v.health);
			WRITE_LONG(DMG_FREEZE);
			WRITE_COORD(pVictim->v.origin.x);
			WRITE_COORD(pVictim->v.origin.y);
			WRITE_COORD(pVictim->v.origin.z);
		MESSAGE_END();

		pEntity->v.iuser2 = 0;
	}
	else
	{
		pEntity->v.iuser2++;
	}

	if(EntTimes[iVictim].NextFreeze < gpGlobals->time)
		pEntity->v.health = -1;

	// --- still valid? --------------------------------------------------------
	bGone = false;
	if(!pVictim || !OFFSET(pVictim))
		bGone = true;
	if(!bGone && pVictim->free)
		bGone = true;

	if(!bGone)
	{
		if(!pOwner || !OFFSET(pOwner))
			bGone = true;
		else if(pOwner->free
		        || (pVictim->v.flags & FL_GODMODE)
		        || pVictim->v.takedamage == 0
		        || pEntity->v.health <= 999990
		        || pEntity->v.team != pOwner->v.team)
			bGone = true;
	}

	if(bGone)
	{
		// --- thaw ---
		if(IsAlive(pVictim) || (pVictim->v.health != 0 && NeoTFIsFeignedSpy(pVictim)))
		{
			NeoTFMaxspeedRestore(pVictim, EntInfo[iVictim].SavedMaxspeed);
			EntBool[iVictim].Frozen = 0;
			EntInfo[iVictim].SavedMaxspeed = 0;
			pVictim->v.rendermode = kRenderNormal;
			pVictim->v.renderfx = kRenderFxNone;
			pVictim->v.renderamt = 255;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pVictim);
				WRITE_BYTE(0);
				WRITE_STRING("dmg_cold");
				WRITE_BYTE(255);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			pCVictim = CBaseEntity::Instance(pVictim);
			// The binary's ClientPrint is ClientPrint__FP7edict_si... -- it takes
			// an edict. util.cpp in this tree carries the SDK entvars_t* form, so
			// the pev is passed instead; identical on the wire.
			ClientPrint(&pVictim->v, HUD_PRINTTALK,
			            "> Early Spring thaw...or Cryogen has worn off.\n");
			UTIL_ScreenFade(pCVictim, vecFade, 3, 2, 128, 0);

			if(pOwner && OFFSET(pOwner) && !pOwner->free)
				NeoTFTalkEntity(pOwner, "> Your Freezethrower's Cryogen effects have worn off.\n");
		}
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.25;
	return 1;
}

//=============================================================================
// SCOUT -- RING OF SHADOWS
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFShadowRing @ 0009d408
//
// Read from binary, with one reconstruction: Hex-Rays collapses the two
// rejection paths into a single tail call to NeoTFNoSpamTalkEntity and drops
// the message argument. Three literals sit consecutively in .rodata between
// "shadowring" and "ntf_invis_powerup":
//
//     "> You already have a active Ring Of Shadows."
//     "> ERROR: Flag/Key detected...PowerUp activation cancelled."
//     "> You have no more Rings left."
//
// which is exactly one per rejection, in the order the tests occur. That
// pairing is RECONSTRUCTED, not read.
//
// The 180 degree yaw flip is also reconstructed: Hex-Rays writes the "-360"
// correction into angles.z (offset 216) rather than angles.y (offset 212),
// which is a register-alias artefact -- correcting angles.z by -360 after
// testing angles.y is not meaningful.
// ---------------------------------------------------------------------------
void NeoTFShadowRing(edict_t *pEntity)
{
	int iIndex;
	edict_t *pRing;

	NTF_SetCvarLimits("ntf_shadowring_time", 15, 25);

	if(!FStrEq(Cmd_Argv(0), "_special2") && !FStrEq(Cmd_Argv(0), "shadowring"))
		return;

	iIndex = ENTINDEX(pEntity);

	if(EntInfo2[iIndex].UsedShadowRing <= 0 && !pEntity->v.deadflag)
	{
		if(NeoTFHasInvisPowerUp(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You already have a active Ring Of Shadows.\n");
			return;
		}
		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...PowerUp activation cancelled.\n");
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_invis_powerup");
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "buttons/bell1.wav", 1.0, 0.8, 0, 100);

		pRing = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pRing);
		pRing->v.origin = pEntity->v.origin + Vector(0, 0, 40);
		pRing->v.angles = Vector(0, pEntity->v.v_angle.y + 180, 0);
		if(pRing->v.angles.y >= 360)
			pRing->v.angles.y -= 360;
		pRing->v.velocity = g_vecZero;
		pRing->v.fuser1 = 0;
		pRing->v.health = 1000000;
		pRing->v.takedamage = DAMAGE_NO;
		pRing->v.owner = pEntity;
		pRing->v.euser1 = pEntity;
		pRing->v.movetype = MOVETYPE_NOCLIP;
		pRing->v.solid = SOLID_NOT;
		pRing->v.renderamt = 0;
		pRing->v.team = pEntity->v.team;
		pRing->v.effects &= EF_LIGHT;	// yes, AND -- read from the binary
		pRing->v.rendermode = kRenderTransColor;
		pRing->v.renderfx = kRenderFxNone;
		SET_MODEL(pRing, "models/nail.mdl");
		NEOFLAG(pRing, 5);
		pRing->v.classname = MAKE_STRING("ntf_invis_powerup");
		pRing->v.nextthink = gpGlobals->time + 1.0;

		EntInfo2[iIndex].UsedShadowRing++;
		EntTimes[iIndex].ShadowRingEnd = CVAR_GET_FLOAT("ntf_shadowring_time") + gpGlobals->time;
		return;
	}

	if(EntInfo2[iIndex].UsedShadowRing > 0 && !NeoTFHasInvisPowerUp(pEntity) && !pEntity->v.deadflag)
		NeoTFNoSpamTalkEntity(pEntity, "> You have no more Rings left.\n");
}

// ---------------------------------------------------------------------------
// NeoTFShadowRingThink @ 0009d7c8
//
// Read from binary except for the two sound-cue windows at the top, which are
// RECONSTRUCTED: Hex-Rays reuses one x87 status word across two different
// comparisons there, so the literal decompile is self-contradictory. Every
// bound and both wav names are read out of .rodata; the nesting is not.
//
// The upper bound of the fading window is its own .rodata double, loaded at
// 0x0009D890, and is NOT the same value as the lower bound of the steady-hum
// window at 0x0009D838 -- that is why the two windows do not meet. The steady
// window's own upper bound is the clamped cvar, so the fading window is only
// ever entered through the 0x0009D843 fall-through, never from above.
//
// The interesting behaviour is the turret check: while ANY monster_turret /
// monster_sentry / monster_miniturret within 512 units has line of sight to
// the wearer, FL_NOTARGET is taken away again.
// ---------------------------------------------------------------------------
bool NeoTFShadowRingThink(edict_t *pEntity)
{
	edict_t *pOwner;
	CBaseEntity *pCEntity;
	bool bSeen;
	bool bGone;
	float flRemaining;
	float flTime;

	flTime = NTF_SetCvarLimits("ntf_shadowring_time", 15, 25);

	pOwner = pEntity->v.euser1;
	flRemaining = EntTimes[ENTINDEX(pOwner)].ShadowRingEnd - gpGlobals->time;

	if(flRemaining <= flTime && flRemaining >= 2.5)
	{
		// Steady "you are invisible" hum, rate limited by fuser1 below.
		// 0x0009D859 is the strictly-greater form, so the stamp landing
		// exactly on now still plays.
		if(pEntity->v.fuser1 <= gpGlobals->time)
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/inv1.wav", 1.0, 0.8, 0, 100);
	}
	else if(flRemaining <= 2.15 && flRemaining >= 2.0)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/inv2.wav", 1.0, 0.8, 0, 100);
		NeoTFTalkEntity(pOwner, "Ring Of Shadows magic is fading...\n");
	}

	bSeen = false;
	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 512))
	{
		if((FStrEq(STRING(pCEntity->pev->classname), "monster_turret")
		    || FStrEq(STRING(pCEntity->pev->classname), "monster_sentry")
		    || FStrEq(STRING(pCEntity->pev->classname), "monster_miniturret"))
		   && FVisible(pOwner->v.origin, pCEntity->pev->pContainingEntity))
		{
			bSeen = true;
		}
	}

	if(bSeen)
		pOwner->v.flags &= ~FL_NOTARGET;
	else
		pOwner->v.flags |= FL_NOTARGET;

	pEntity->v.origin = pOwner->v.origin + Vector(0, 0, 40);

	if(pOwner->v.health < 1)
	{
		pEntity->v.health = -1;
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if(CVAR_GET_FLOAT("ntf_shadowring_noflag") && NeoTFIsFlagCarrier(pOwner))
	{
		NeoTFTalkEntity(pOwner, "Ring Of Shadows magic is fading...\n");
		pEntity->v.health = -1;
	}

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pOwner);
			WRITE_STRING("item_battery");
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_ELIGHT);
			WRITE_SHORT(ENTINDEX(pOwner) + 4096);	// entity | (attachment << 12)
			WRITE_COORD(0);
			WRITE_COORD(0);
			WRITE_COORD(0);
			WRITE_COORD(32);	// radius
			WRITE_BYTE(255);
			WRITE_BYTE(192);
			WRITE_BYTE(64);
			WRITE_BYTE(10);		// life
			WRITE_COORD(32);	// decay
		MESSAGE_END();

		pEntity->v.fuser1 = gpGlobals->time + 1.0;
	}

	if(EntTimes[ENTINDEX(pOwner)].ShadowRingEnd < gpGlobals->time)
		pEntity->v.health = -1;

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone
	   || pOwner->free
	   || pOwner->v.deadflag
	   || pOwner->v.playerclass != CLASS_SCOUT
	   || pEntity->v.health <= 999990
	   || pEntity->v.team != pOwner->v.team)
	{
		pEntity->v.flags |= FL_KILLME;
		pOwner->v.flags &= ~FL_NOTARGET;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.25;
	return 1;
}

//=============================================================================
// MEDIC -- SNARKS
//
// The thrown entity's classname is "ntf_squeak" -- the same three-names-for-one-
// weapon pattern as the saber disc (commands "snark"/"buildspecial2", entity
// "ntf_squeak", cvars "ntf_max_snarks"/"ntf_snark_armor").
//
// TWO INDEPENDENT LIMITS, which is easy to miss:
//   EntInfo2.UsedSnarks (+40)  vs clamped ntf_max_snarks (1..10)  -- lifetime
//                                budget, checked at 0x000BB3F8
//   EntInfo2.SnarkCount (+16)  vs a HARDCODED 2 at 0x000BB420     -- max three
//                                live at once; the message's "%d" is also a
//                                hardcoded 3 pushed at 0x000BB42D, NOT the cvar
//
// FIELD NAME CORRECTION -- APPLIED. EntBool +12 was called "SnarksOut", but it
// is the snark-CAM flag, not a deployed-snark flag. Set at 0x000BBC5D when the
// player starts viewing through a snark (+snarkcam), cleared at 0x000BBDD9 on
// -snarkcam. The only other writes in the whole binary are the three init
// paths and NeoTFPlayerPreThink @ 0x000EF75C; NeoTFSnarkHuntThink only ever
// READS it. Renamed to SnarkCamOn in neotf.h and at every use site.
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFSnarkDeploy @ 0x000BB300
//
// Recovered from the IDA listing. Three command paths in one function:
//   "snark" / "buildspecial2"   throw a snark
//   +snarkcam / -snarkcam       toggle first-person view through one
//   "detspecial2"               flag every owned snark to detonate
//
// The detonate path sets the snark's pev->button, which NeoTFSnarkHuntThink
// reads as its self-destruct request -- it does not kill them directly.
// ---------------------------------------------------------------------------
void NeoTFSnarkDeploy(edict_t *pEntity)
{
	int iMax;
	int iArmor;
	int iIndex;
	int iLeft;
	bool bBuildCmd;
	edict_t *pSnark;
	edict_t *pView;
	edict_t *pCam;
	CBaseEntity *pCEntity;
	Vector vecEnd;
	Vector vecAng;
	TraceResult tr;
	char szMsg[128];

	iMax = (int)NTF_SetCvarLimits("ntf_max_snarks", 1, 10);
	iArmor = (int)NTF_SetCvarLimits("ntf_snark_armor", 5, 100);
	iIndex = ENTINDEX(pEntity);

	bBuildCmd = (FStrEq(Cmd_Argv(0), "snark") || FStrEq(Cmd_Argv(0), "buildspecial2"));

	// =========================================================================
	// THROW
	// =========================================================================
	if(bBuildCmd && EntInfo2[iIndex].UsedSnarks < iMax && !pEntity->v.deadflag)
	{
		// hardcoded live cap -- see the group header
		if(EntInfo2[iIndex].SnarkCount > 2)
		{
			sprintf(szMsg, "> You are only allowed %d live Snarks at one time.\n", 3);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecEnd = pEntity->v.origin
		         + Vector(gpGlobals->v_forward.x * 32, gpGlobals->v_forward.y * 32, 0);
		UTIL_TraceLine(pEntity->v.origin, vecEnd, dont_ignore_monsters, pEntity, &tr);
		if(tr.flFraction != 1.0)
			return;

		if(pEntity->v.armorvalue < iArmor)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		if(NeoTFNoBuild(pEntity))
			return;

		NeoTFLogCommand(pEntity, "ntf_spawned_snark");
		pEntity->v.armorvalue -= iArmor;
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "squeek/sqk_deploy1.wav", 1.0, 0.8, 0, 100);

		pSnark = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pSnark);
		pSnark->v.origin = pEntity->v.origin + gpGlobals->v_forward * 40;
		pSnark->v.angles = pEntity->v.v_angle;
		UTIL_MakeVectors(pEntity->v.v_angle);
		pSnark->v.velocity = pEntity->v.velocity * 0.5 + gpGlobals->v_forward * 540;

		// face the way it is travelling, then normalise a negative yaw.
		// RECONSTRUCTED: Hex-Rays writes the -360 correction into angles.z, the
		// same register-alias artefact as NeoTFShadowRing.
		vecAng = UTIL_VecToAngles(pSnark->v.velocity);
		pSnark->v.angles = Vector(0, vecAng.y + 360, 0);
		if(pSnark->v.angles.y >= 360)
			pSnark->v.angles.y -= 360;

		pSnark->v.vuser1 = pSnark->v.origin;
		pSnark->v.vuser2 = pSnark->v.origin;
		pSnark->v.vuser3 = pSnark->v.velocity;
		pSnark->v.takedamage = DAMAGE_YES;
		pSnark->v.max_health = 1000000;
		pSnark->v.health = 1000000;
		pSnark->v.gravity = 0.5;
		pSnark->v.friction = 0.5;
		pSnark->v.euser1 = pEntity;
		pSnark->v.euser2 = NULL;
		pSnark->v.iuser1 = 0;
		pSnark->v.iuser2 = 0;
		pSnark->v.iuser3 = 0;
		pSnark->v.iuser4 = 0;
		pSnark->v.button = 0;			// set to 1 by "detspecial2"
		pSnark->v.owner = pEntity;
		pSnark->v.enemy = NULL;
		pSnark->v.movetype = MOVETYPE_BOUNCE;
		pSnark->v.solid = SOLID_BBOX;
		pSnark->v.team = pEntity->v.team;
		pSnark->v.dmg = 50;
		pSnark->v.view_ofs = Vector(0, 0, 24);
		SET_MODEL(pSnark, "models/w_squeak.mdl");
		NEOFLAG(pSnark, 5);
		UTIL_SetSize(VARS(pSnark), Vector(-4, -4, 0), Vector(4, 4, 8));
		UTIL_SetOrigin(VARS(pSnark), pSnark->v.origin);
		pSnark->v.frame = 0;
		pSnark->v.framerate = 1.0;
		pSnark->v.sequence = 3;
		pSnark->v.animtime = gpGlobals->time;
		pSnark->v.classname = MAKE_STRING("ntf_squeak");
		pSnark->v.fuser1 = gpGlobals->time + 3.0;	// arming
		pSnark->v.fuser2 = gpGlobals->time + 15.0;	// lifetime
		pSnark->v.fuser3 = gpGlobals->time + 2.0;
		pSnark->v.nextthink = gpGlobals->time + 0.25;

		EntTimes[ENTINDEX(pSnark)].SnarkA = gpGlobals->time;
		EntTimes[ENTINDEX(pSnark)].SnarkB = gpGlobals->time + 3.0;

		EntInfo2[iIndex].UsedSnarks++;
		EntInfo2[iIndex].SnarkCount++;

		pSnark->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pSnark, "team_no", UTIL_dtos1(pEntity->v.team));

		if(Features & FEAT_STATUSBAR)
		{
			iLeft = iMax - EntInfo2[iIndex].UsedSnarks;
			if(iLeft <= 0)
				NeoTFSendStatusBarText(pEntity, "5%p5\n, you have: 0 Snarks left\n", 2, -1);
			else
				NeoTFSendStatusBarText(pEntity, "5%p5\n6, you have: %i6%\n Snarks left\n", 2, -1);
			NeoTFSendStatusValue(pEntity, iIndex, iLeft, 0);
		}
		return;
	}

	// Out of budget. This arm has its own message, pushed straight to
	// NeoTFNoSpamTalkEntity at 0x000BBB55 with no sprintf -- it is NOT the
	// live-cap message reused, which is what this used to say.
	if(bBuildCmd && EntInfo2[iIndex].UsedSnarks >= iMax && !pEntity->v.deadflag)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You have no more Snarks left.\n");
		return;
	}

	// =========================================================================
	// SNARK CAM
	// =========================================================================
	if(ComW("+snarkcam") && IsAlive(pEntity))
	{
		pView = NeoTFPlayerView(pEntity);
		pCam = NULL;

		if(EntBool[iIndex].SnarkCamOn)
		{
			pCam = UTIL_GetEntityByOwner(pEntity, 2, "ntf_squeak");
		}
		else
		{
			pCEntity = NULL;
			while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_squeak"))
			{
				if(pCEntity->pev->euser1 == pEntity && !pCEntity->pev->euser2)
				{
					pCam = pCEntity->pev->pContainingEntity;
					break;
				}
			}
		}

		if(pCam && pView == pEntity && !EntBool[iIndex].SnarkCamOn)
		{
			SET_VIEW(pEntity, pCam);
			pCam->v.euser2 = pEntity;
			EntBool[iIndex].SnarkCamOn = 1;
			return;
		}
		if(!pCam)
		{
			// rate-limited on EntTimes.LastGlyph, which this feature reuses as
			// a generic "snark chatter" gate (read at 0x000BB9xx, stamped +1 s)
			if(EntTimes[iIndex].LastGlyph < gpGlobals->time)
			{
				NeoTFTalkEntity(pEntity, "ERROR: couldn't find a Live Snark.\n");
				EntTimes[iIndex].LastGlyph = gpGlobals->time + 1.0;
			}
			return;
		}
		if(pView != pEntity)
		{
			if(EntTimes[iIndex].LastGlyph < gpGlobals->time)
			{
				NeoTFTalkEntity(pEntity, "ERROR: You are already in another Viewing entity.\n");
				EntTimes[iIndex].LastGlyph = gpGlobals->time + 1.0;
			}
			return;
		}
	}

	if(ComW("-snarkcam"))
	{
		pView = NeoTFPlayerView(pEntity);
		if(pView != pEntity
		   && FStrEq(STRING(pView->v.classname), "ntf_squeak")
		   && pView->v.euser2 == pEntity)
		{
			SET_VIEW(pEntity, pEntity);
			pView->v.euser2 = NULL;
			EntBool[iIndex].SnarkCamOn = 0;
		}
		return;
	}

	// =========================================================================
	// DETONATE
	// =========================================================================
	if(FStrEq(Cmd_Argv(0), "detspecial2"))
	{
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_squeak"))
		{
			if(pCEntity->pev->euser1 != pEntity)
				continue;
			// leave a snark alone if it is currently biting this same player
			if(ENTINDEX(pCEntity->pev->enemy) != iIndex || !pCEntity->pev->enemy)
				pCEntity->pev->button = 1;
		}
	}
}

// ---------------------------------------------------------------------------
// NeoTFSnarkHuntThink @ 0x000BBE80
//
// Recovered from the IDA listing. 0x1C64 bytes, the largest function in this
// subsystem. Runs every 0.1 s.
//
// Per-snark state (all established from the deploy and this function):
//   pev->enemy    current target        pev->button   detonate request
//   pev->iuser1   blocked/stuck counter pev->iuser2   "give up and go home"
//   pev->iuser3   leap-attack flag      pev->iuser4   hop counter
//   pev->fuser1   next re-target time   pev->fuser2   expiry (spawn + 15)
//   pev->fuser3   next hunt squeak      pev->vuser1   last tick's origin
//   pev->vuser2   target point          pev->vuser3   working velocity
//   pev->euser1   owner   pev->euser2   player viewing through it
//   EntTimes[snark].SnarkA / SnarkB   re-target gate / arming time
//
// The whole function integrates into vuser3 and only copies it into
// pev->velocity on the very last lines, so intermediate steps compose.
//
// TWO of the three writers of EntBool.SnarkCamOn live here (0x000BBFE9 and
// 0x000BD172 load the table base) -- the respawn-destroy path and the general
// teardown, both restoring the owner's view before clearing the flag.
// ---------------------------------------------------------------------------
bool NeoTFSnarkHuntThink(edict_t *pEntity)
{
	edict_t *pOwner;
	edict_t *pTarget;
	edict_t *pCand;
	edict_t *pBoom;
	CBaseEntity *pCEntity;
	CBaseEntity *pBest;
	TraceResult tr;
	Vector vecSrc;
	Vector vecTgt;
	Vector vecOfs;
	Vector vecDir;
	Vector vecHit;
	Vector vecMin;
	float flLen;
	float flDamp;
	float flPitch;
	int iFlare;
	int iBest;
	int iDz;
	bool bLOS;
	bool bChased;
	bool bBand;
	bool bOk;
	bool bMoved;
	bool bRelease;
	bool bKeep;
	bool bGone;

	pOwner = pEntity->v.euser1;

	// --- destroyed by a respawn area -----------------------------------------
	if(UTIL_IsInRespawn(pEntity, 512))
	{
		iFlare = PRECACHE_MODEL("sprites/xflare1.spr");
		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_SPRITE);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_SHORT(iFlare);
			WRITE_BYTE(5);
			WRITE_BYTE(255);
		MESSAGE_END();

		if(pOwner && OFFSET(pOwner) && !pOwner->free)
		{
			EntInfo2[ENTINDEX(pOwner)].SnarkCount--;
			NeoTFLogTriggerCommand(pOwner, "ntf_respawn_destroyed_snark", pOwner);
			if(pEntity->v.euser2 && pEntity->v.euser2 == pOwner
			   && EntBool[ENTINDEX(pEntity->v.euser2)].SnarkCamOn == 1)
			{
				SET_VIEW(pOwner, pOwner);
				EntBool[ENTINDEX(pOwner)].SnarkCamOn = 0;
			}
		}
		pEntity->v.flags |= FL_KILLME;
		// no return -- the binary falls through, same shape as the mines
	}

	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID)
		pEntity->v.health = -1;

	// --- drop a target that is gone or dead ----------------------------------
	if(pEntity->v.enemy)
	{
		pTarget = pEntity->v.enemy;
		bKeep = false;
		if(pTarget && OFFSET(pTarget) && !pTarget->free)
		{
			if(NeoTFIsPlayer(pTarget))
			{
				if(!NeoTFClientDisconnected(pTarget)
				   && (!pTarget->v.deadflag || NeoTFIsFeignedSpy(pTarget)))
					bKeep = true;
			}
			else if(!pTarget->v.deadflag)
			{
				bKeep = true;
			}
		}
		if(!bKeep)
		{
			pEntity->v.enemy = NULL;
			pEntity->v.iuser2 = 1;
		}
	}

	// horizontal heading, used only to seed UTIL_MakeVectors below
	vecDir = Vector(pEntity->v.velocity.x, pEntity->v.velocity.y, 0);
	flLen = vecDir.Length();
	if(flLen != 0)
		vecDir = vecDir * (1.0 / flLen);
	else
		vecDir = Vector(0, 0, 1);
	UTIL_MakeVectors(pEntity->v.angles);

	pBest = NULL;
	iBest = 0x2000;
	bLOS = false;
	bChased = false;
	bBand = false;
	flDamp = 1.0;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		if(!pEntity->v.enemy || pEntity->v.iuser2)
		{
			// only re-acquire once the snark has let go of its thrower
			if(!pEntity->v.owner || !OFFSET(pEntity->v.owner))
			{
				if(pEntity->v.enemy)
				{
					pEntity->v.enemy = NULL;
					pEntity->v.vuser1 = pEntity->v.origin;
					pEntity->v.vuser2 = pEntity->v.origin;
					pEntity->v.iuser1 = 0;
					pEntity->v.iuser2 = 0;
					pEntity->v.iuser3 = 0;
					EntTimes[ENTINDEX(pEntity)].SnarkA = gpGlobals->time;
				}

				pCEntity = NULL;
				while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, (float)iBest))
				{
					if(pCEntity->pev->takedamage == 0)
						continue;

					vecSrc = pEntity->v.origin + Vector(0, 0, 36);
					UTIL_TraceLine(vecSrc, pCEntity->pev->origin, dont_ignore_monsters,
					               pEntity, &tr);

					iDz = (int)(pEntity->v.origin.z - pCEntity->pev->origin.z);
					if(iDz < 0)
						iDz = -iDz;
					bBand = (iDz <= 599);

					pCand = pCEntity->pev->pContainingEntity;
					bOk = false;

					if(NeoTFIsMultigun(pCand)
					   && pEntity->v.team != pCEntity->pev->team && bBand)
					{
						bOk = true;
					}
					else if(FStrEq(STRING(pCEntity->pev->classname), "building_sentrygun")
					        && NeoTFGetSGTeam(pCand) != pEntity->v.team && bBand)
					{
						bOk = true;
					}
					else if(FStrEq(STRING(pCEntity->pev->classname), "player")
					        && IsAlive(pCand)
					        && bBand
					        && (pEntity->v.team != pCEntity->pev->team
					            || ENTINDEX(pCand) == ENTINDEX(pOwner))
					        && !NeoTFIsHunted(pCand)
					        && !NeoTFIsInvulnerable(pCand)
					        && (((TeamAlly[pEntity->v.team - 1] >> (pCEntity->pev->team - 1)) ^ 1) & 1)
					        && tr.pHit == pCand)
					{
						// NOTE the line-of-sight test (tr.pHit == candidate) gates
						// only this arm in the binary's || chain -- multiguns and
						// sentry guns are acquired through walls. Preserved.
						bOk = true;
					}

					if(bOk)
					{
						iBest = (int)(pCEntity->pev->origin - pEntity->v.origin).Length();
						pBest = pCEntity;
					}
				}

				if(pBest && iBest <= 1499)
				{
					// players must be inside 1023; anything else takes the full 1499
					if(iBest <= 1023 || !NeoTFIsPlayer(pBest->pev->pContainingEntity))
						pEntity->v.enemy = pBest->pev->pContainingEntity;
				}
			}
		}

		if(pEntity->v.enemy)
		{
			// --- chase -------------------------------------------------------
			flDamp = 50.0 / (pEntity->v.velocity.Length() + 10.0);
			if(flDamp > 1.2)
				flDamp = 1.2;
			bChased = true;

			pTarget = pEntity->v.enemy;
			if(NeoTFIsMultigun(pTarget))
			{
				// aim at the multigun's bbox centre
				vecTgt = pTarget->v.origin
				         + (pTarget->v.mins + pTarget->v.maxs) * 0.5;
			}
			else
			{
				vecTgt = pTarget->v.origin;
			}

			if(FVisible(vecTgt, pEntity))
			{
				vecOfs = g_vecZero;
				if(NeoTFIsPlayer(pTarget))
				{
					// bite at the ankles; a feigned spy is lying down
					if(NeoTFIsFeignedSpy(pTarget))
						vecOfs = Vector(0, 0, -32);
					else
						vecOfs = Vector(0, 0, -24);
				}

				vecDir = (vecTgt + vecOfs) - pEntity->v.origin;
				flLen = vecDir.Length();
				if(flLen != 0)
					vecDir = vecDir * (1.0 / flLen);
				else
					vecDir = Vector(0, 0, 1);

				pEntity->v.vuser3 = pEntity->v.velocity * flDamp + vecDir * 400;
				pEntity->v.vuser2 = vecTgt;
				pEntity->v.iuser1 = 0;
				bLOS = true;
			}
			else
			{
				// head for the last place we saw it
				vecDir = pEntity->v.vuser2 - pEntity->v.origin;
				flLen = vecDir.Length();
				if(flLen != 0)
					vecDir = vecDir * (1.0 / flLen);
				else
					vecDir = Vector(0, 0, 1);
				pEntity->v.vuser3 = pEntity->v.velocity * flDamp + vecDir * 400;
			}
		}
		else
		{
			// --- no target: consider going back to the owner -------------------
			flLen = (pOwner->v.origin - pEntity->v.origin).Length();
			pEntity->v.enemy = NULL;
			if(IsAlive(pOwner)
			   && flLen < 1500.0
			   && !NeoTFIsInvulnerable(pOwner)
			   && pOwner->v.takedamage != 0
			   && FVisible(pOwner->v.origin, pEntity))
			{
				pEntity->v.enemy = pOwner;
				pEntity->v.vuser2 = pOwner->v.origin;
				bLOS = true;
				bChased = true;
			}
			else
			{
				bChased = false;
				pEntity->v.vuser2 = pEntity->v.origin;
				pEntity->v.iuser2 = 1;
				pEntity->v.enemy = NULL;
			}
		}
		pEntity->v.fuser1 = gpGlobals->time + 0.4;
	}

	// --- stuck detection ------------------------------------------------------
	if(!pEntity->v.enemy
	   || pEntity->v.iuser2
	   || gpGlobals->time < EntTimes[ENTINDEX(pEntity)].SnarkA)
	{
		if((pEntity->v.origin - pEntity->v.vuser1).Length() < 1.0)
		{
			pEntity->v.velocity.x = RANDOM_FLOAT(-100, 100);
			pEntity->v.velocity.y = RANDOM_FLOAT(-100, 100);
			UTIL_MakeVectors(pEntity->v.velocity);
			if(!pEntity->v.enemy)
				pEntity->v.vuser2 = pEntity->v.origin;
		}
		pEntity->v.vuser1 = pEntity->v.origin;
		pEntity->v.vuser3 = pEntity->v.velocity;
	}

	// --- death rattle in the last half second ---------------------------------
	if(pEntity->v.fuser2 - gpGlobals->time < 0.5
	   && pEntity->v.fuser2 - gpGlobals->time >= 0.3)
		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "squeek/sqk_die1.wav", 1.0, 0.8, 0,
		                RANDOM_LONG(0, 63) + 100);

	if(pEntity->v.fuser2 < gpGlobals->time)
	{
		pEntity->v.dmg = 125;
		pEntity->v.health = -1;
	}

	// --- teardown -------------------------------------------------------------
	bGone = (!pOwner || !OFFSET(pOwner));
	if(bGone
	   || pOwner->free
	   || NeoTFClientDisconnected(pOwner)
	   || pEntity->v.button					// "detspecial2" asked for this
	   || pEntity->v.health <= 999950
	   || pEntity->v.team != pOwner->v.team
	   || pOwner->v.playerclass != CLASS_MEDIC)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "squeek/sqk_hunt2.wav", 0, 0, SND_STOP, PITCH_NORM);
		UTIL_BloodDrips(pEntity->v.origin, g_vecZero, 195, 80);

		if(!bGone && !pOwner->free)
		{
			if(EntInfo2[ENTINDEX(pOwner)].SnarkCount > 0)
				EntInfo2[ENTINDEX(pOwner)].SnarkCount--;

			pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBoom);
			pBoom->v.origin = pEntity->v.origin;
			pBoom->v.velocity = g_vecZero;
			pBoom->v.dmg = pEntity->v.dmg;
			pBoom->v.owner = pOwner;
			pBoom->v.effects |= EF_NODRAW;
			pBoom->v.nextthink = gpGlobals->time;
			pBoom->v.classname = MAKE_STRING("ntf_snark");

			// a deliberate detonation is logged as a plain command, a natural
			// death as a trigger against the owner
			if(pEntity->v.button)
				NeoTFLogCommand(pOwner, "ntf_destroyed_snark");
			else
				NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_snark", pOwner);

			if(pEntity->v.euser2 && pEntity->v.euser2 == pOwner
			   && EntBool[ENTINDEX(pEntity->v.euser2)].SnarkCamOn == 1)
			{
				SET_VIEW(pOwner, pOwner);
				EntBool[ENTINDEX(pOwner)].SnarkCamOn = 0;
			}
		}
		pEntity->v.flags |= FL_KILLME;
	}

	// --- release the thrower once clear ---------------------------------------
	bRelease = false;
	if(pEntity->v.flags & FL_ONGROUND)
	{
		if((pEntity->v.origin - pOwner->v.origin).Length() > 40.0)
			bRelease = true;
	}
	if(!bRelease && EntTimes[ENTINDEX(pEntity)].SnarkB < gpGlobals->time)
		bRelease = true;
	if(bRelease)
	{
		pEntity->v.owner = NULL;
		pEntity->v.angles.x = 0;
		pEntity->v.angles.z = 0;
	}

	// --- swimming -------------------------------------------------------------
	if(pEntity->v.waterlevel)
	{
		if(pEntity->v.movetype != MOVETYPE_FLY)
			pEntity->v.movetype = MOVETYPE_FLY;
		pEntity->v.vuser3 = pEntity->v.vuser3 * 0.9 + gpGlobals->v_up * 80;
		UTIL_MakeVectors(pEntity->v.vuser3);
	}
	else if(pEntity->v.movetype == MOVETYPE_FLY)
	{
		pEntity->v.movetype = MOVETYPE_BOUNCE;
	}

	// --- hopping --------------------------------------------------------------
	if(pEntity->v.flags & FL_ONGROUND)
	{
		pEntity->v.iuser4 = 0;
		pEntity->v.avelocity = g_vecZero;
		if(bLOS && pEntity->v.gravity != 0.5)
			pEntity->v.gravity = 0.5;
	}
	else
	{
		if(pEntity->v.avelocity.x == 0 && pEntity->v.avelocity.y == 0
		   && pEntity->v.avelocity.z == 0)
		{
			pEntity->v.avelocity.x = RANDOM_FLOAT(-100, 100);
			pEntity->v.avelocity.z = RANDOM_FLOAT(-100, 100);
		}

		if(bLOS)
		{
			if(pEntity->v.iuser4 == 2)
			{
				if(pEntity->v.gravity != 1.0)
					pEntity->v.gravity = 2.0;
			}
			else
			{
				if(pEntity->v.gravity != 1.0)
					pEntity->v.gravity = 1.0;
			}

			// a target more than 150 units above and within 255 units gets a
			// tripled vertical component -- the leap attack
			iDz = (int)(pEntity->v.vuser2.z - pEntity->v.origin.z);
			if(iDz < 0)
				iDz = -iDz;
			if(iDz > 150
			   && (int)(pEntity->v.vuser2 - pEntity->v.origin).Length() <= 255)
			{
				pEntity->v.vuser3.z = pEntity->v.vuser3.z * 3.0;
				UTIL_MakeVectors(pEntity->v.vuser3);
				pEntity->v.iuser3 = 1;
			}
			pEntity->v.iuser4++;
		}
	}

	UTIL_VecToAngles(vecDir);
	pEntity->v.angles.x = 0;
	pEntity->v.angles.z = 0;

	// hunt squeak, pitch rising as the fuse burns down
	flPitch = 155.0 - (pEntity->v.fuser2 - gpGlobals->time) / 15.0 * 60.0;
	if(flPitch < 80.0)
		flPitch = 80.0;
	if(pEntity->v.fuser3 < gpGlobals->time)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "squeek/sqk_hunt2.wav", 1.0, 0.8, 0, (int)flPitch);
		pEntity->v.fuser3 = gpGlobals->time + 2.0;
	}

	// --- close-range steering / blocked handling ------------------------------
	bMoved = false;
	if((pEntity->v.origin - pEntity->v.vuser2).Length() < 72.0)
	{
		pTarget = pEntity->v.enemy;
		if(pTarget)
		{
			UTIL_TraceLine(pEntity->v.origin, pTarget->v.origin, dont_ignore_monsters,
			               pEntity, &tr);
			if(!FVisible(pEntity->v.origin, pTarget)
			   || tr.fAllSolid || tr.fStartSolid
			   || tr.flFraction != 1.0
			   || (tr.pHit && tr.pHit != pTarget))
			{
				if(!pEntity->v.iuser1)
					pEntity->v.vuser3 = pEntity->v.vuser3 * 0.75;
				pEntity->v.iuser1++;
				bMoved = true;
			}
			else
			{
				pEntity->v.iuser1 = 0;
				pEntity->v.vuser3 = pEntity->v.velocity * flDamp + vecDir * 400;
				bMoved = true;
			}
		}
	}

	// an invulnerable target is treated as permanently blocked
	if(bChased && NeoTFIsPlayer(pEntity->v.enemy) && NeoTFIsInvulnerable(pEntity->v.enemy))
		pEntity->v.iuser1 = 2;

	// bounce off the skybox
	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SKY)
	{
		if(pEntity->v.vuser3.z > 0)
			pEntity->v.vuser3.z = pEntity->v.vuser3.z * -2.0;
		else
			pEntity->v.vuser3.z = pEntity->v.vuser3.z + pEntity->v.vuser3.z;
		UTIL_MakeVectors(pEntity->v.vuser3);
	}

	// --- obstacle probe: hop over, or count as blocked -------------------------
	if(bChased && !bLOS && bMoved)
	{
		vecHit = pEntity->v.origin + pEntity->v.view_ofs;
		vecMin = pEntity->v.origin - pEntity->v.view_ofs;
		if(UTIL_CheckBox(vecHit, Vector(8, 8, 16)))
		{
			pEntity->v.vuser3.z = pEntity->v.vuser3.z + RANDOM_LONG(50, 100);
			UTIL_MakeVectors(pEntity->v.vuser3);
		}
		else if(UTIL_CheckBox(vecMin, Vector(8, 8, 24)))
		{
			if(pEntity->v.iuser1 <= 1)
				pEntity->v.iuser1++;
		}
	}

	pEntity->v.vuser1 = pEntity->v.origin;
	if(pEntity->v.iuser1 == 2)
		pEntity->v.iuser2 = 1;

	pEntity->v.velocity = pEntity->v.vuser3;
	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ---------------------------------------------------------------------------
// NeoTFSnarkBite @ 0x000BDAE4
//
// Recovered from the IDA listing. The snark only bites the thing it is already
// hunting (pev->enemy), and only once it has let go of its thrower -- the gate
// at 0x000BDB4x requires pev->owner to be NULL/invalid, which is what stops a
// freshly-thrown snark chewing the medic who threw it.
//
// A sentry gun BASE counts as its sentry gun for both the target match and the
// damage, via UTIL_GetSentryGunFromBase.
//
// Outcome is one of two flags: it bit something and lives on (re-arms its
// timers and squeaks), or the target was too weak to be worth biting and the
// snark self-destructs at dmg 125.
// ---------------------------------------------------------------------------
void NeoTFSnarkBite(edict_t *pEntity, edict_t *pOther)
{
	bool bIsBase;
	bool bBit;
	bool bPop;
	int iDmg;
	int iHealth;
	edict_t *pSG;
	Vector vecHit;

	bIsBase = false;
	pSG = NULL;
	if(FStrEq(STRING(pOther->v.classname), "building_sentrygun_base"))
	{
		pSG = UTIL_GetSentryGunFromBase(pOther);
		bIsBase = true;
	}

	// must be the thing we are hunting
	if(ENTINDEX(pOther) != ENTINDEX(pEntity->v.enemy)
	   && !(bIsBase && pSG && ENTINDEX(pSG) == ENTINDEX(pEntity->v.enemy)))
		return;

	// and we must have released the thrower first
	if(pEntity->v.owner && OFFSET(pEntity->v.owner))
		return;

	EntTimes[ENTINDEX(pEntity)].SnarkA = gpGlobals->time + 1.0;

	iDmg = (int)pEntity->v.dmg;
	iHealth = (int)pOther->v.health;
	bBit = false;
	bPop = false;

	if(NeoTFIsPlayer(pOther) && !NeoTFIsInvulnerable(pOther))
	{
		vecHit = Vector(pOther->v.origin.x, pOther->v.origin.y, pOther->v.origin.z + 24);
		UTIL_MakeVectors(vecHit);

		if(iHealth <= 10)
		{
			// too weak to chew -- strip armour and detonate on them
			if(pOther->v.armorvalue > 0)
				pOther->v.armorvalue = 0;
			bPop = true;
		}
		else
		{
			// NOTE the X range is passed high-then-low; RANDOM_FLOAT(25, 15) is
			// what the binary does at 0x000BDC0x. Preserved.
			pOther->v.punchangle.z = RANDOM_FLOAT(-25, -15);
			pOther->v.punchangle.x = RANDOM_FLOAT(25, 15);

			if(pOther->v.health >= 0)
				pOther->v.health -= 10.0;

			MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, ntfMsgIdDamage, NULL, pOther);
				WRITE_BYTE((int)pOther->v.armorvalue);
				WRITE_BYTE((int)pOther->v.health);
				WRITE_LONG(DMG_SLASH);
				WRITE_COORD(pOther->v.origin.x);
				WRITE_COORD(pOther->v.origin.y);
				WRITE_COORD(pOther->v.origin.z);
			MESSAGE_END();

			UTIL_BloodDrips(vecHit, g_vecZero, 247, 40);
			pEntity->v.vuser2 = pOther->v.origin;
			bBit = true;
		}
	}
	else if(FStrEq(STRING(pOther->v.classname), "building_sentrygun"))
	{
		if(iHealth > iDmg)
		{
			pOther->v.health -= iDmg;
			UTIL_ComputerGibs(pOther->v.origin, 352, 3, 10);
			bBit = true;
		}
		else
		{
			bPop = true;
		}
	}
	else if(bIsBase)
	{
		if(pSG)
		{
			if(pSG->v.health >= iDmg)
			{
				pSG->v.health -= iDmg;
				UTIL_ComputerGibs(pSG->v.origin, 352, 3, 10);
				bBit = true;
			}
			else
			{
				bPop = true;
			}
		}
	}
	else if(NeoTFIsMultigun(pOther))
	{
		// 999600 == the 1000000 marker less a multigun's 400 HP of headroom.
		// IDA renders the immediate as `offset loc_F40B0`; it is 0xF40B0.
		if(iHealth - iDmg > 999600)
		{
			pOther->v.health -= iDmg;
			bBit = true;
		}
		else
		{
			bPop = true;
		}
	}

	if(bBit)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "squeek/sqk_hunt2.wav", 0, 0, SND_STOP, PITCH_NORM);
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "squeek/sqk_deploy1.wav", 0, 0, SND_STOP, PITCH_NORM);
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "squeek/sqk_deploy1.wav", 1.0, 0.8, 0, PITCH_NORM);
		pEntity->v.fuser3 = gpGlobals->time + 2.0;
		if(pEntity->v.iuser3 == 1)
		{
			pEntity->v.fuser1 = gpGlobals->time + 2.0;
			pEntity->v.iuser3 = 0;
		}
		else
		{
			pEntity->v.fuser1 = gpGlobals->time + 1.0;
		}
	}

	if(bPop)
	{
		pEntity->v.dmg = 125;
		pEntity->v.health = -1;
	}
}

//=============================================================================
// DEMOMAN -- SABER DISC
//
// The four functions below are one feature. The thrown entity's classname is
// "ntf_shuriken" (not "ntf_saberdisc"), and the shared counter is
// EntInfo2.UsedSaberDisc (+44) with EntBool.SaberDiscOut (+7) as the one-at-a-
// time latch. Per-disc state, established from the deploy at 0x000BE2BD:
//
//     pev->euser1   the demoman who threw it
//     pev->enemy    the homing target, 0 if it was thrown at nothing
//     pev->vuser1   launch origin
//     pev->vuser2   the aim point it steers toward
//     pev->vuser3   launch velocity
//     pev->fuser4   gpGlobals->time + 30  -- hard lifetime
//     pev->vuser4.x gpGlobals->time + 30, or +10 once it locks onto a player
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFDemoHudTarget @ 0x000C06F4
//
// Recovered from the IDA listing. This is a PREDICATE, not an action: it answers
// "is this demoman currently aiming at something a saber disc could hit", and
// NeoTFPlayerPreThink (its only real caller) uses the answer to light the HUD.
//
// The cvar test at 0x000C0752 is `and ah,45h / cmp ah,40h` inverted -- 0x40 is
// C3 alone, i.e. equal -- so the guard is "ntf_feature_hudtarget != 0".
// ---------------------------------------------------------------------------
bool NeoTFDemoHudTarget(edict_t *pEntity)
{
	int iCharge;
	int iRange;
	float flDist;
	bool bValid;
	edict_t *pTarget;
	CBaseEntity *pCEntity;
	Vector vecAngles;
	Vector vecSrc;
	TraceResult tr;

	if(!(Features2 & FEAT2_SABERDISC))
		return 0;
	if(pEntity->v.playerclass != CLASS_DEMOMAN)
		return 0;
	if(pEntity->v.deadflag)
		return 0;
	if(UTIL_FindEntityByOwner(pEntity, 5, "ntf_shuriken"))
		return 0;
	if(CVAR_GET_FLOAT("ntf_feature_hudtarget") == 0)
		return 0;
	if(NeoTFNoBuildAreas(pEntity, 64))
		return 0;
	if(UTIL_IsInRespawn(pEntity, 512))
		return 0;
	if(NeoTFIsPlayerBot(pEntity))
		return 0;

	iCharge = (int)NTF_SetCvarLimits("ntf_saberdisc_charge", 5, 30);
	iRange = (int)NTF_SetCvarLimits("ntf_saberdisc_range", 512, 1024);

	if(iCharge - EntInfo2[ENTINDEX(pEntity)].UsedSaberDisc <= 0)
		return 0;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
	{
		pTarget = pCEntity->pev->pContainingEntity;
		bValid = false;

		flDist = (pCEntity->pev->origin - pEntity->v.origin).Length();
		if(iRange >= flDist && pTarget != pEntity && !NeoTFIsInvulnerable(pTarget))
			bValid = (pCEntity->pev->deadflag == 0);

		if(bValid && FInViewCone2(pTarget, pEntity, 0.7))
		{
			vecAngles = pEntity->v.v_angle + pEntity->v.punchangle;
			UTIL_MakeVectors(vecAngles);
			vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
			UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * iRange,
			               dont_ignore_monsters, pEntity, &tr);
			if(tr.pHit
			   && tr.pHit == pTarget
			   && !NeoTFNoBuildAreas(pTarget, 64)
			   && NeoTFGetIFF(pEntity, pTarget) == 3)
				return 1;
		}
	}
	return 0;
}

// ---------------------------------------------------------------------------
// NeoTFSaberDiscDeploy @ 0x000BE064
//
// Recovered from the IDA listing; both rejection messages read out of .rodata
// (0x13CF60 and 0x13D040) since Hex-Rays drops the arguments -- they share one
// tail call to NeoTFNoSpamTalkEntity at 0x000BEB2B.
//
// The disc is launched at 600 u/s along the aim vector plus DOUBLE the thrower's
// own velocity (0x000BE3D..., `v = a1->velocity + a1->velocity` then + fwd*600),
// which is what makes a running throw so much faster than a standing one.
//
// After spawning it re-traces the aim line and, if that lands on a live enemy
// player, latches them into pev->enemy and shortens vuser4.x from +30 s to +10 s.
// ---------------------------------------------------------------------------
void NeoTFSaberDiscDeploy(edict_t *pEntity)
{
	int iCharge;
	int iRange;
	int iIndex;
	int iLeft;
	edict_t *pDisc;
	Vector vecAngles;
	Vector vecSrc;
	Vector vecDir;
	float flLen;
	TraceResult tr;

	iCharge = (int)NTF_SetCvarLimits("ntf_saberdisc_charge", 5, 30);
	iIndex = ENTINDEX(pEntity);

	if(!FStrEq(Cmd_Argv(0), "saberdisc") && !FStrEq(Cmd_Argv(0), "shuriken"))
		return;
	if(pEntity->v.deadflag)
		return;
	if(EntBool[iIndex].SaberDiscOut)
		return;

	if(NeoTFNoBuildAreas(pEntity, 64) || UTIL_IsInRespawn(pEntity, 512))
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You're not allowed to Launch SaberDiscs here!\n");
		return;
	}

	if(UTIL_FindEntityByOwner(pEntity, 5, "ntf_shuriken"))
		return;

	// 32 units of clearance straight ahead, horizontal only
	UTIL_MakeVectors(pEntity->v.v_angle);
	UTIL_TraceLine(pEntity->v.origin,
	               pEntity->v.origin + Vector(gpGlobals->v_forward.x * 32,
	                                          gpGlobals->v_forward.y * 32, 0),
	               dont_ignore_monsters, pEntity, &tr);
	if(tr.flFraction != 1.0)
		return;

	iRange = (int)NTF_SetCvarLimits("ntf_saberdisc_range", 512, 1024);

	if(iCharge - EntInfo2[iIndex].UsedSaberDisc <= 0)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Your SaberDisc has no more power.\n");
		return;
	}

	NeoTFLogCommand(pEntity, "ntf_saberdisc_powerup");

	pDisc = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pDisc);
	pDisc->v.classname = MAKE_STRING("ntf_shuriken");
	pDisc->v.movetype = MOVETYPE_FLYMISSILE;
	pDisc->v.origin = pEntity->v.origin + pEntity->v.view_ofs;
	pDisc->v.v_angle = pEntity->v.v_angle;
	pDisc->v.angles = Vector(0, pEntity->v.v_angle.y, 90);
	UTIL_MakeVectors(pDisc->v.angles);
	UTIL_MakeVectors(pDisc->v.v_angle);
	// note: the thrower's velocity is added TWICE, then 600 along the aim
	pDisc->v.velocity = pEntity->v.velocity + pEntity->v.velocity
	                    + gpGlobals->v_forward * 600;
	pDisc->v.avelocity = g_vecZero;
	pDisc->v.owner = pEntity;
	pDisc->v.euser1 = pEntity;
	pDisc->v.enemy = NULL;
	pDisc->v.dmg = -5;
	pDisc->v.health = 1000000;
	pDisc->v.takedamage = DAMAGE_NO;
	pDisc->v.team = pEntity->v.team;
	pDisc->v.effects &= EF_LIGHT;	// yes, AND -- read from the binary
	pDisc->v.solid = SOLID_BBOX;
	pDisc->v.iuser1 = 0;
	pDisc->v.iuser2 = 0;
	pDisc->v.iuser3 = 0;
	pDisc->v.vuser1 = pEntity->v.origin;
	pDisc->v.vuser3 = pDisc->v.velocity;
	pDisc->v.vuser4.x = gpGlobals->time + 30;
	pDisc->v.fuser1 = gpGlobals->time;
	pDisc->v.fuser2 = gpGlobals->time;
	pDisc->v.fuser3 = gpGlobals->time;
	pDisc->v.fuser4 = gpGlobals->time + 30;
	pDisc->v.nextthink = gpGlobals->time + 0.1;
	SET_MODEL(pDisc, "models/neotf/disc_hard.mdl");
	NEOFLAG(pDisc, 5);
	UTIL_SetSize(VARS(pDisc), Vector(-4, -4, -4), Vector(4, 4, 4));
	pDisc->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
	NeoTFSetEntKeyValue(pDisc, "team_no", UTIL_dtos1(pEntity->v.team));

	// --- pick an aim point, and a homing target if there is one --------------
	vecAngles = pEntity->v.v_angle + pEntity->v.punchangle;
	UTIL_MakeVectors(vecAngles);
	vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
	UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * iRange,
	               dont_ignore_monsters, pEntity, &tr);

	vecDir = tr.vecEndPos - vecSrc;
	flLen = vecDir.Length();
	if(flLen != 0)
		vecDir = vecDir * (1.0 / flLen);
	else
		vecDir = Vector(0, 0, 1);

	pDisc->v.vuser2 = pDisc->v.origin + vecDir * 32;

	if(tr.pHit && OFFSET(tr.pHit)
	   && tr.pHit->v.takedamage != 0
	   && NeoTFIsPlayer(tr.pHit)
	   && NeoTFGetIFF(pEntity, tr.pHit) == 3)
	{
		pDisc->v.vuser2 = tr.pHit->v.origin;
		pDisc->v.enemy = tr.pHit;
		pDisc->v.vuser4.x = gpGlobals->time + 10;
	}

	EntBool[iIndex].SaberDiscOut = 1;
	EntInfo2[iIndex].UsedSaberDisc++;

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(ENTINDEX(pDisc));
		WRITE_SHORT(precached_models[0]);
		WRITE_BYTE(30);			// life
		WRITE_BYTE(4);			// width
		NeoTFWriteTeamColour(pEntity->v.team);
		WRITE_BYTE(96);			// brightness
	MESSAGE_END();

	if(Features & FEAT_STATUSBAR)
	{
		iLeft = iCharge - EntInfo2[iIndex].UsedSaberDisc;
		if(iLeft <= 0)
			NeoTFSendStatusBarText(pEntity, "5%p5\n, you have: 0 SaberDisc throws left\n", 2, -1);
		else
			NeoTFSendStatusBarText(pEntity, "5%p5\n6, you have: %i6%\n SaberDisc throws left\n", 2, -1);
		NeoTFSendStatusValue(pEntity, ENTINDEX(pEntity), iLeft, 0);
	}
}

// ---------------------------------------------------------------------------
// NeoTFSaberDiscThink @ 0x000BEB40
//
// Recovered from the IDA listing. pev->iuser2 is the flight phase: 0 = outbound
// (homing on pev->enemy, dmg +50, spin -900), 1 = returning to the thrower
// (dmg -5 so it cannot hurt anyone on the way back, spin +900).
//
// The steering is a first-order chase, not a physics integration:
//     scale    = min(50 / (|velocity| + 10), 1.2)
//     velocity = velocity * scale + unit(target - origin) * 600
// so a fast disc gets its old velocity scaled DOWN (scale < 1 above ~32 u/s)
// and a nearly-stopped one gets it scaled up to 1.2. That is what makes the
// return leg curve rather than snap.
//
// THIS is where EntBool.SaberDiscOut is cleared (0x000BF407 region) -- the one
// clear in the whole feature, on the teardown path only.
//
// Condition codes all read from the disassembly half; every compare in this
// function is the `and ah,45h / dec ah / cmp ah,40h / jb` form (strictly-less)
// except the two normalisation guards, which are `and ah,44h / xor 40h`
// (not-equal-to-zero) at 0x000BEEDC and 0x000BF0A4.
// ---------------------------------------------------------------------------
bool NeoTFSaberDiscThink(edict_t *pEntity)
{
	bool bExpired;
	bool bRecall;
	bool bGone;
	bool bWrongTeam;
	bool bDrop;
	bool bClose;
	int iFlare;
	float flSpeed;
	float flScale;
	float flLen;
	edict_t *pOwner;
	edict_t *pTarget;
	Vector vecDir;
	Vector vecAng;

	bExpired = false;
	bRecall = false;
	iFlare = PRECACHE_MODEL("sprites/xflare1.spr");

	// hard lifetime
	if(pEntity->v.fuser4 < gpGlobals->time)
	{
		pEntity->v.health = -1;
		bExpired = true;
	}

	// damaged -> force the return leg and let the touch handler run once
	if(pEntity->v.health <= 999990)
	{
		if(pEntity->v.iuser2 != 1)
			pEntity->v.iuser2 = 1;
		pOwner = pEntity->v.euser1;
		bGone = (!pOwner || !OFFSET(pOwner));
		if(bGone || pOwner->free)
			pEntity->v.flags |= FL_KILLME;
		else
			m_DispatchTouch(pEntity, pEntity->v.euser1);
	}

	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SKY)
		bRecall = true;
	if(UTIL_PointContents(pEntity->v.absmin) == CONTENTS_SOLID)
		bRecall = true;
	if(pEntity->v.vuser4.x < gpGlobals->time)
		bRecall = true;
	if((pEntity->v.vuser2 - pEntity->v.origin).Length() < 32)
		bRecall = true;

	if(bRecall && pEntity->v.iuser2 != 1)
		pEntity->v.iuser2 = 1;

	// --- glow pulse, toggled every 0.25 s on fuser2 --------------------------
	if(pEntity->v.fuser2 < gpGlobals->time)
	{
		if(pEntity->v.rendermode)
		{
			pEntity->v.renderamt = 255;
			pEntity->v.rendermode = kRenderNormal;
			pEntity->v.renderfx = kRenderFxNone;
			pEntity->v.rendercolor = g_vecZero;
		}
		else
		{
			pEntity->v.renderamt = 172;
			pEntity->v.rendermode = kRenderTransTexture;
			pEntity->v.renderfx = 19;
			switch(pEntity->v.team)
			{
				case 1:  pEntity->v.rendercolor = Vector(0, 0, 255);     break;
				case 2:  pEntity->v.rendercolor = Vector(255, 0, 0);     break;
				case 3:  pEntity->v.rendercolor = Vector(255, 255, 0);   break;
				case 4:  pEntity->v.rendercolor = Vector(0, 255, 0);     break;
				default: pEntity->v.rendercolor = Vector(255, 255, 255); break;
			}
		}
		pEntity->v.fuser2 = gpGlobals->time + 0.25;
	}

	// --- the whirr, restarted every 0.6 s on fuser3 --------------------------
	if(pEntity->v.fuser3 < gpGlobals->time)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/damage2.wav", 0, 0, SND_STOP, PITCH_NORM);
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/damage2.wav", 1.0, 0.8, 0, PITCH_NORM);
		pEntity->v.fuser3 = gpGlobals->time + 0.6;
	}

	flSpeed = pEntity->v.velocity.Length();
	flScale = 50.0 / (flSpeed + 10.0);
	if(flScale > 1.2)
		flScale = 1.2;

	if(pEntity->v.iuser2 == 0)
	{
		// --- outbound ---------------------------------------------------------
		pTarget = pEntity->v.enemy;
		if(pTarget)
		{
			bClose = ((pTarget->v.origin - pEntity->v.origin).Length() < 80);
			// lead the target by 0.1 s of its own velocity
			pEntity->v.vuser2 = pTarget->v.origin + pTarget->v.velocity * 0.1;

			if(UTIL_IsInRespawn(pTarget, 512) && bClose)
				pEntity->v.iuser2 = 1;
			else if(!FVisible(pTarget->v.origin, pEntity))
				pEntity->v.iuser2 = 1;
		}

		vecDir = pEntity->v.vuser2 - pEntity->v.origin;
		flLen = vecDir.Length();
		if(flLen != 0)
			vecDir = vecDir * (1.0 / flLen);
		else
			vecDir = Vector(0, 0, 1);

		pEntity->v.velocity = pEntity->v.velocity * flScale + vecDir * 600;
		UTIL_MakeVectors(pEntity->v.velocity);
		pEntity->v.dmg = 50;
		pEntity->v.avelocity = Vector(-900, 0, 0);
	}
	else if(pEntity->v.iuser2 == 1)
	{
		// --- returning --------------------------------------------------------
		pOwner = pEntity->v.euser1;
		vecDir = pOwner->v.origin - pEntity->v.origin;
		flLen = vecDir.Length();
		if(flLen != 0)
			vecDir = vecDir * (1.0 / flLen);
		else
			vecDir = Vector(0, 0, 1);

		pEntity->v.velocity = pEntity->v.velocity * flScale + vecDir * 600;
		UTIL_MakeVectors(pEntity->v.velocity);
		pEntity->v.dmg = -5;
		vecAng = UTIL_VecToAngles(pEntity->v.velocity);
		if(pEntity->v.angles.y != vecAng.y)
			pEntity->v.angles.y = vecAng.y;
		pEntity->v.avelocity = Vector(900, 0, 0);
	}

	// --- keep or drop --------------------------------------------------------
	pOwner = pEntity->v.euser1;
	bWrongTeam = (pEntity->v.team != pOwner->v.team);

	bDrop = false;
	if(pEntity->v.iuser1)
	{
		bDrop = true;
	}
	else
	{
		bGone = (!pOwner || !OFFSET(pOwner));
		if(bGone
		   || pOwner->free
		   || GETPLAYERUSERID(pOwner) == -1
		   || !pOwner->v.playerclass
		   || bWrongTeam
		   || pOwner->v.deadflag)
			bDrop = true;
	}

	if(bDrop)
	{
		bGone = (!pOwner || !OFFSET(pOwner));
		if(!bGone && !pOwner->free)
		{
			// THE latch clear -- nothing else in the feature does this
			EntBool[ENTINDEX(pOwner)].SaberDiscOut = 0;

			// a disc lost to the thrower's death or to its own timer pops
			if(pOwner->v.deadflag || bExpired)
			{
				MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
					WRITE_BYTE(TE_SPRITE);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z);
					WRITE_SHORT(iFlare);
					WRITE_BYTE(3);			// scale
					WRITE_BYTE(128);		// brightness
				MESSAGE_END();
			}
		}
		EMIT_SOUND_DYN2(pEntity, CHAN_STREAM, "items/damage2.wav", 0, 0, SND_STOP, PITCH_NORM);
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	// stop being solid against the thrower once it has cleared them
	if((pEntity->v.origin - pOwner->v.origin).Length() >= 32)
		pEntity->v.owner = NULL;

	// stuck detection: vuser1 holds last tick's origin
	if((pEntity->v.origin - pEntity->v.vuser1).Length() < 1.0)
	{
		pEntity->v.velocity.x = RANDOM_FLOAT(-100, 100);
		pEntity->v.velocity.y = RANDOM_FLOAT(-100, 100);
		pEntity->v.velocity.z = RANDOM_FLOAT(10, 50);
		UTIL_MakeVectors(pEntity->v.velocity);
	}
	pEntity->v.vuser1 = pEntity->v.origin;

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ---------------------------------------------------------------------------
// NeoTFSaberDiscTouch @ 0x000BF658
//
// Recovered from the IDA listing. A wide dispatch on what was hit, not a single
// damage path -- fourteen arms, each short. Targets in binary order, with the VA
// of each classname compare:
//
//   the thrower           0x000BF757  catch: gunpickup2.wav, item_battery
//                                     pickup message, disc destroyed
//   a player              0x000BFA44  NeoTFGetPlayerDamage (0x000BFBD3) gated
//                                     on NeoTFGetIFF / NeoTFIsInvulnerable
//   building_sentrygun    0x000BFE53  via NeoTFGetSGTeam
//   building_sentrygun_base 0x000BFEF2 via UTIL_GetSentryGunFromBase
//   a multigun            0x000BFFCA  NeoTFIsMultigun, then UTIL_ComputerGibs
//   ntf_reconremote       0x000BFFFD
//   ntf_samlauncher       0x000C002C
//   ntf_mine              0x000C009D
//   ntf_sensormine        0x000C00CC
//   ntf_shield            0x000C011D
//   ntf_monster_tripmine  0x000C01C0
//   ntf_shuriken          0x000C01FD  disc-vs-disc
//   func_button           0x000C032D
//   func_rot_button       0x000C035C
//
// NeoTFIsFlagCarrier at 0x000BF8A1 gates the catch, and VecBModelOrigin /
// UTIL_BloodDrips at 0x000C0184 handle the hit spray. Each arm is short; the
// function is long because there are fourteen of them.
//
// The catch path clears EntBool.SaberDiscOut itself at 0x000BF816
// (`mov ds:(EntBool+7)[edx+eax*2], 0`) rather than relying on the think's
// teardown. Both destroy paths clear it independently; the redundancy is
// reproduced as-is.
//
// SF_BUTTON_TOUCH_ONLY is tested at pev->spawnflags bit 8 (byte 1 & 1), which
// is why the disassembly reads `[a2+545] & 1`.
// ---------------------------------------------------------------------------
void NeoTFSaberDiscTouch(edict_t *pEntity, edict_t *pOther)
{
	Vector vecDir;
	Vector vecOrg;
	float flLen;
	float flScale;
	float flDamage;
	int iOtherHealth;
	int iIFF;
	int iCost;
	int iSGTeam;
	bool bGib;
	bool bRing;
	bool bIsOwner;
	bool bOwnerGone;
	edict_t *pOwner;
	edict_t *pSG;
	edict_t *pBoom;

	// unit vector along travel, with the usual divide-by-zero fallback
	flLen = pEntity->v.velocity.Length();
	if(flLen != 0)
		vecDir = pEntity->v.velocity * (1.0 / flLen);
	else
		vecDir = Vector(0, 0, 1);

	iOtherHealth = (int)pOther->v.health;
	bGib = false;
	bRing = false;
	pOwner = pEntity->v.euser1;
	bIsOwner = (ENTINDEX(pOther) == ENTINDEX(pOwner));

	// outbound discs pass straight through the thrower
	if(pEntity->v.iuser2 == 0 && bIsOwner)
		return;

	// =========================================================================
	// RETURN LEG
	// =========================================================================
	if(pEntity->v.iuser2 == 1)
	{
		bOwnerGone = false;
		if(bIsOwner && (!pOwner || !OFFSET(pOwner)))
			bOwnerGone = true;

		if(!bIsOwner || bOwnerGone)
		{
			// shoves anyone else out of the way, no damage
			if(NeoTFIsPlayer(pOther))
			{
				if(pOther->v.flags & FL_ONGROUND)
					pOther->v.flags &= ~FL_ONGROUND;
				vecDir.x = vecDir.x + RANDOM_LONG(-8, 8);
				vecDir.y = vecDir.y + RANDOM_LONG(-8, 8);
				vecDir.z = vecDir.z + RANDOM_LONG(1, 3);
				UTIL_MakeVectors(vecDir);
				pOther->v.velocity = vecDir * 800;
				pOther->v.punchangle.x = RANDOM_FLOAT(-25, 15);
				pOther->v.punchangle.y = RANDOM_FLOAT(-1, 1);
				pOther->v.punchangle.z = RANDOM_FLOAT(-15, 15);
			}
			return;
		}

		// --- the catch -------------------------------------------------------
		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/damage2.wav", 0, 0, SND_STOP, PITCH_NORM);
		EMIT_SOUND_DYN2(pOther, CHAN_WEAPON, "items/gunpickup2.wav", 1.0, 0.8, 0,
		                RANDOM_LONG(0, 3) + 98);
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pOwner);
			WRITE_STRING("item_battery");
		MESSAGE_END();

		pEntity->v.flags |= FL_KILLME;
		EntBool[ENTINDEX(pOwner)].SaberDiscOut = 0;

		if(pOther->v.flags & FL_ONGROUND)
			pOther->v.flags &= ~FL_ONGROUND;

		// holding +jump on the catch buys extra lift for 5..10 armour
		if(pOther->v.button & IN_JUMP)
		{
			vecDir.z = vecDir.z + 1.0;
			UTIL_MakeVectors(vecDir);
			iCost = RANDOM_LONG(5, 10);
			if(pOther->v.armorvalue < iCost)
				pOther->v.armorvalue = 0;
			else
				pOther->v.armorvalue -= iCost;
		}

		flScale = 1.0;
		if(NeoTFIsFlagCarrier(pOther))
			flScale = 0.625;		// flag carriers get a weaker ride
		pOther->v.velocity = vecDir * 800 * flScale;
		pOther->v.punchangle.x = RANDOM_FLOAT(-40, 40);
		pOther->v.punchangle.y = RANDOM_FLOAT(-40, 40);
		pOther->v.punchangle.z = RANDOM_FLOAT(-40, 40);

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pOther);
			WRITE_BYTE((int)pOther->v.armorvalue);
			WRITE_BYTE((int)pOther->v.health);
			WRITE_LONG(DMG_SONIC);
			WRITE_COORD(pOther->v.origin.x);
			WRITE_COORD(pOther->v.origin.y);
			WRITE_COORD(pOther->v.origin.z);
		MESSAGE_END();
		return;
	}

	// =========================================================================
	// OUTBOUND -- what did we hit?
	// =========================================================================
	iIFF = NeoTFGetIFF(pEntity, pOther);

	if(NeoTFIsPlayer(pOther) && !NeoTFIsInvulnerable(pOther) && iIFF == 3)
	{
		flDamage = NeoTFGetPlayerDamage(pOther, 50.0, 0, 1, 1);

		if(flDamage == -1.0)
		{
			// target cannot be hurt -- burst instead
			pEntity->v.dmg = 75;
			if(pOther->v.armorvalue > 0)
				pOther->v.armorvalue = 0;
			bGib = true;
		}
		else if((int)flDamage >= 0 && pEntity->v.fuser1 < gpGlobals->time)
		{
			pOther->v.health -= (int)flDamage;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pOther);
				WRITE_BYTE((int)pOther->v.armorvalue);
				WRITE_BYTE((int)pOther->v.health);
				WRITE_LONG(DMG_SONIC);
				WRITE_COORD(pOther->v.origin.x);
				WRITE_COORD(pOther->v.origin.y);
				WRITE_COORD(pOther->v.origin.z);
			MESSAGE_END();

			pOther->v.punchangle.x = RANDOM_FLOAT(-25, 15);
			pOther->v.punchangle.y = RANDOM_FLOAT(-1, 1);
			pOther->v.punchangle.z = RANDOM_FLOAT(-15, 15);
			if(pOther->v.flags & FL_ONGROUND)
				pOther->v.flags &= ~FL_ONGROUND;

			vecDir.z = vecDir.z + 2.0;
			UTIL_MakeVectors(vecDir);
			pOther->v.velocity = vecDir * 800;

			pEntity->v.iuser2 = 1;
			pEntity->v.fuser1 = gpGlobals->time + 1.0;	// one hit per second
		}
	}
	else if(FStrEq(STRING(pOther->v.classname), "building_sentrygun"))
	{
		iSGTeam = NeoTFGetSGTeam(pOther);
		if(iSGTeam != pEntity->v.team
		   && (((TeamAlly[iSGTeam - 1] >> (pEntity->v.team - 1)) ^ 1) & 1))
		{
			pEntity->v.dmg = 75;
			if(iOtherHealth >= 75)
			{
				pOther->v.health -= 75;
				UTIL_ComputerGibs(pOther->v.origin, 352, 3, 10);
			}
			else
			{
				pEntity->v.dmg = 175;
				bGib = true;
			}
		}
		pEntity->v.iuser2 = 1;
	}
	else if(FStrEq(STRING(pOther->v.classname), "building_sentrygun_base"))
	{
		pSG = UTIL_GetSentryGunFromBase(pOther);
		if(pSG)
		{
			iSGTeam = NeoTFGetSGTeam(pSG);
			if(iSGTeam != pEntity->v.team
			   && (((TeamAlly[iSGTeam - 1] >> (pEntity->v.team - 1)) ^ 1) & 1))
			{
				pEntity->v.dmg = 75;
				if(pSG->v.health >= 75)
				{
					pSG->v.health -= 75;
					UTIL_ComputerGibs(pSG->v.origin, 352, 3, 10);
				}
				else
				{
					pEntity->v.dmg = 175;
					bGib = true;
				}
			}
		}
		pEntity->v.iuser2 = 1;
	}
	else if((NeoTFIsMultigun(pOther)
	         || FStrEq(STRING(pOther->v.classname), "ntf_reconremote")
	         || FStrEq(STRING(pOther->v.classname), "ntf_samlauncher"))
	        && iIFF == 3)
	{
		pEntity->v.dmg = 175;
		if(iOtherHealth >= 175)
		{
			pOther->v.health -= 175;
			pEntity->v.iuser2 = 1;
		}
		else
		{
			pOther->v.health = -1;
		}
		bRing = true;
	}
	else if((FStrEq(STRING(pOther->v.classname), "ntf_mine")
	         || FStrEq(STRING(pOther->v.classname), "ntf_sensormine"))
	        && iIFF == 3)
	{
		// mines just go, no health arithmetic
		pOther->v.health = -1;
		bRing = true;
	}
	else if(FStrEq(STRING(pOther->v.classname), "ntf_shield") && iIFF == 3)
	{
		pEntity->v.dmg = 175;
		if(iOtherHealth >= 175)
		{
			pOther->v.health -= 175;
			pEntity->v.iuser2 = 1;
			vecOrg = VecBModelOrigin(pOther);
			UTIL_BloodDrips(vecOrg, g_vecZero, 195, 120);
		}
		else
		{
			pOther->v.health = -1;
		}
	}
	else if(FStrEq(STRING(pOther->v.classname), "ntf_monster_tripmine") && iIFF == 3)
	{
		pOther->v.health = -2;
	}
	else if(FStrEq(STRING(pOther->v.classname), "ntf_shuriken") && iIFF == 3)
	{
		// disc vs disc -- both die
		if(pOther->v.health != 0)
			pOther->v.health = -1;
		if(pEntity->v.health != 0)
			pEntity->v.health = -1;

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_SPRITE);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_SHORT(PRECACHE_MODEL("sprites/xflare1.spr"));
			WRITE_BYTE(3);
			WRITE_BYTE(128);
		MESSAGE_END();
	}
	else if(FStrEq(STRING(pOther->v.classname), "func_button")
	        || FStrEq(STRING(pOther->v.classname), "func_rot_button"))
	{
		// the disc can press buttons on the thrower's behalf
		if(pOther->v.spawnflags & 256)		// SF_BUTTON_TOUCH_ONLY, not in this SDK
			m_DispatchTouch(pOther, pOwner);
		else
			m_DispatchUse(pOther, pOwner);
		pEntity->v.iuser2 = 1;
	}
	else
	{
		// world geometry and anything unhandled: bounce home, except that a
		// disc already returning ignores non-world brushes entirely
		if(FStrEq(STRING(pOther->v.classname), "worldspawn")
		   || pOther->v.solid == SOLID_BSP
		   || pOther->v.movetype == MOVETYPE_PUSHSTEP
		   || pEntity->v.iuser2 != 1)
			pEntity->v.iuser2 = 1;
	}

	if(bGib)
	{
		// the classname "ntf_saberdisc" is used ONLY here, for the splash
		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pOther->v.origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = pEntity->v.dmg;
		pBoom->v.owner = pOwner;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_saberdisc");

		if(NeoTFIsPlayer(pOther))
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_PARTICLEBURST);
				WRITE_COORD(pOther->v.origin.x);
				WRITE_COORD(pOther->v.origin.y);
				WRITE_COORD(pOther->v.origin.z);
				WRITE_SHORT(128);		// radius
				WRITE_BYTE(255);		// colour index
				WRITE_BYTE(10);			// duration
			MESSAGE_END();
		}

		if(pEntity->v.iuser2 != 1)
			pEntity->v.iuser2 = 1;
	}

	if(bRing)
	{
		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMCYLINDER);
			WRITE_COORD(pOther->v.origin.x);
			WRITE_COORD(pOther->v.origin.y);
			WRITE_COORD(pOther->v.origin.z);
			WRITE_COORD(pOther->v.origin.x);
			WRITE_COORD(pOther->v.origin.y);
			WRITE_COORD(pOther->v.origin.z + 512);
			WRITE_SHORT(precached_models[17]);
			WRITE_BYTE(0);				// start frame
			WRITE_BYTE(0);				// frame rate
			WRITE_BYTE(8);				// life
			WRITE_BYTE(30);				// width
			WRITE_BYTE(0);				// noise
			WRITE_BYTE(255);
			WRITE_BYTE(0);
			WRITE_BYTE(0);
			WRITE_BYTE(255);			// brightness
			WRITE_BYTE(0);				// speed
		MESSAGE_END();
	}
}

//=============================================================================
// DEMOMAN -- LAND MINES
//
// Three landmine functions form one feature. NeoTFLandMineDeploy is the command
// entry point and dispatches to NTF_StickyLandMineDeploy for two of the three
// PlayerVar[].landminetype settings, so they are only meaningful together.
//
//   landminetype 0  NORMAL       always the thrown mine
//   landminetype 1  STICKY+USE   sticky while +use is held, thrown otherwise
//   landminetype 2  STICKY-ONLY  always sticky
//
// Both deploys share the same tail state: the mine is "ntf_mine" with euser1 ==
// the owner, fuser2 == arm time (now + 1), fuser3 == now + 5, and the owner
// gets EntTimes.NextBuild = now + 2 (the re-deploy gate) and
// EntTimes.NextLandMine = now + 120.
//
// NOTE ON NextLandMine: NeoTFLandMineThink reads it and self-destructs the mine
// once it passes, so the 120 is the mine's lifetime, keyed off the OWNER rather
// than the mine. That means deploying a second mine resets the first one's
// clock -- preserved as read, but flagged because it looks like an original bug.
//=============================================================================

// ---------------------------------------------------------------------------
// NTF_StickyLandMineDeploy @ 00091898
//
// Read from pseudocode; all six messages recovered from the raw disassembly.
// Sticks a mine to whatever world surface the player is looking at within 96
// units, oriented to the surface normal. Refuses on anything that is not
// "worldspawn", inside a respawn, or within 20 units of another mine.
//
// The refusal is NOT one message. The binary carries a reason code in ebx and
// dispatches on it once, at the very end, in the compare ladder at 0x00091E82:
// 1 is the generic refusal (the default set at 0x00091AAC), 2 is set at
// 0x00091AC7 when the aim trace reached its full length, 3 is set at 0x00091B8B
// when a live mine is inside the proximity radius, and 0 (0x00091E74) is the
// success path that says nothing. The 2 and 3 arms were previously collapsed
// into the generic one.
// ---------------------------------------------------------------------------
void NTF_StickyLandMineDeploy(edict_t *pEntity)
{
	int iMax;
	int iArmor;
	int iIndex;
	int iReason;
	bool bBlocked;
	bool bPlaced;
	Vector vecAngles;
	Vector vecSrc;
	Vector vecPos;
	edict_t *pMine;
	CBaseEntity *pCEntity;
	TraceResult tr;
	char szMsg[144];

	iMax = (int)NTF_SetCvarLimits("ntf_max_landmines", 1, 50);
	iIndex = ENTINDEX(pEntity);

	if(EntInfo[iIndex].UsedLandMines >= iMax)
	{
		sprintf(szMsg, "> You have %d mine(s) already.\n", iMax);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	if(UTIL_IsInRespawn(pEntity, 512))
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You're not allowed to build Sticky Mines here!\n");
		return;
	}

	if(NeoTFNoBuild(pEntity))
		return;

	iArmor = (int)NTF_SetCvarLimits("ntf_landmine_armor", 5, 100);
	if(pEntity->v.armorvalue < iArmor)
	{
		sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	vecAngles = pEntity->v.v_angle + pEntity->v.punchangle;
	UTIL_MakeVectors(vecAngles);
	vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
	UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 96, dont_ignore_monsters, pEntity, &tr);

	bPlaced = false;
	iReason = 1;

	// 0x00091AB4: the fraction is tested twice against the same status word --
	// once to pick the reason code and once to branch -- so a trace that ran to
	// its full length skips the whole build block with reason 2 already set.
	if(tr.flFraction >= 1.0)
		iReason = 2;

	if(tr.flFraction < 1.0)
	{
		vecPos = tr.vecEndPos + tr.vecPlaneNormal * 8;

		bBlocked = false;
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_mine"))
		{
			if((pCEntity->pev->origin - vecPos).Length() < 20)
			{
				bBlocked = true;
				iReason = 3;
				break;
			}
		}

		if(tr.pHit && FStrEq(STRING(tr.pHit->v.classname), "worldspawn") && !bBlocked)
		{
			NeoTFLogCommand(pEntity, "ntf_built_sticky_landmine");

			vecAngles = UTIL_VecToAngles(tr.vecPlaneNormal);
			vecAngles.x = vecAngles.x + 90;
			pEntity->v.armorvalue -= iArmor;

			pMine = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
			m_DispatchSpawn(pMine);
			pMine->v.euser1 = pEntity;
			pMine->v.owner = pEntity;
			pMine->v.origin = vecPos;
			pMine->v.angles = vecAngles;
			pMine->v.team = pEntity->v.team;
			pMine->v.velocity = g_vecZero;
			pMine->v.takedamage = DAMAGE_YES;
			pMine->v.max_health = 1000000;
			pMine->v.health = 1000000;
			pMine->v.movetype = MOVETYPE_NONE;
			pMine->v.solid = SOLID_BBOX;
			SET_MODEL(pMine, "models/neotf/neo_landmine.mdl");
			NEOFLAG(pMine, 13);
			pMine->v.skin = 1;
			pMine->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
			UTIL_SetSize(VARS(pMine), Vector(-8, -8, -8), Vector(8, 8, 8));
			pMine->v.classname = MAKE_STRING("ntf_mine");
			pMine->v.nextthink = gpGlobals->time;

			EntInfo[iIndex].UsedLandMines++;
			pMine->v.fuser2 = gpGlobals->time + 1.0;
			pMine->v.fuser3 = gpGlobals->time + 5.0;
			EntTimes[iIndex].NextLandMine = gpGlobals->time + 120.0;
			EntTimes[iIndex].NextBuild = gpGlobals->time + 2.0;
			EMIT_SOUND_DYN2(pMine, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
			UTIL_SetOrigin(VARS(pMine), pMine->v.origin);

			// A stuck mine is flagged on-ground so NeoTFLandMineThink runs its
			// proximity trigger -- the think gates that on FL_ONGROUND, which
			// is how a thrown mine only becomes live once it lands.
			pMine->v.flags |= FL_ONGROUND;
			bPlaced = true;
			iReason = 0;
		}
	}

	if(!bPlaced)
	{
		switch(iReason)
		{
		case 1:
			NeoTFNoSpamTalkEntity(pEntity, "> Error: Can't place Sticky Mines here!\n");
			break;
		case 2:
			NeoTFNoSpamTalkEntity(pEntity, "> Error: No surface in range!\n");
			break;
		case 3:
			NeoTFNoSpamTalkEntity(pEntity, "> Error: Too close to another Mine!\n");
			break;
		}
	}
}

// ---------------------------------------------------------------------------
// NeoTFLandMineDeploy @ 00090f48
//
// Read from pseudocode; messages recovered from the raw disassembly. The thrown
// mine is lobbed 64 units ahead at v_forward*256 plus half the player's own
// velocity, and only arms 1 second later (fuser2).
//
// PlayerVar[ENTINDEX-1].landminetype (PlayerVar base 0x6bfd40 + 28) selects
// between this and the sticky variant; the IN_USE test is what makes setting 1
// "sticky while +use is held".
// ---------------------------------------------------------------------------
void NeoTFLandMineDeploy(edict_t *pEntity)
{
	int iMax;
	int iArmor;
	int iIndex;
	int iType;
	Vector vecEnd;
	edict_t *pMine;
	edict_t *pBoom;
	CBaseEntity *pCEntity;
	TraceResult tr;
	char szMsg[128];

	iMax = (int)NTF_SetCvarLimits("ntf_max_landmines", 1, 50);
	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "_special2"))
	   && !pEntity->v.deadflag
	   && EntInfo[iIndex].UsedLandMines < iMax)
	{
		if(EntTimes[iIndex].NextBuild > gpGlobals->time)
		{
			sprintf(szMsg, "> You have less than %d second(s) for next LandMine deployment.\n",
			        (int)(EntTimes[iIndex].NextBuild - gpGlobals->time) + 1);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		iType = PlayerVar[iIndex - 1].landminetype;
		if(((pEntity->v.button & IN_USE) && iType == 1) || iType == 2)
		{
			NTF_StickyLandMineDeploy(pEntity);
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

		iArmor = (int)NTF_SetCvarLimits("ntf_landmine_armor", 5, 100);
		if(pEntity->v.armorvalue < iArmor)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_landmine");
		pEntity->v.armorvalue -= iArmor;

		pMine = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pMine);
		pMine->v.origin = tr.vecEndPos;
		pMine->v.angles = Vector(0, pEntity->v.v_angle.y, 0);
		UTIL_MakeVectors(pEntity->v.v_angle);
		pMine->v.velocity = pEntity->v.velocity * 0.5 + gpGlobals->v_forward * 256
		                    + Vector(0, 0, 128);
		pMine->v.takedamage = DAMAGE_YES;
		pMine->v.max_health = 1000000;
		pMine->v.health = 1000000;
		pMine->v.euser1 = pEntity;
		pMine->v.owner = pEntity;
		pMine->v.movetype = MOVETYPE_TOSS;
		pMine->v.solid = SOLID_BBOX;
		pMine->v.team = pEntity->v.team;
		SET_MODEL(pMine, "models/neotf/neo_landmine.mdl");
		NEOFLAG(pMine, 13);
		pMine->v.skin = 1;
		pMine->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pMine, "team_no", UTIL_dtos1(pEntity->v.team));
		UTIL_SetSize(VARS(pMine), Vector(-8, -8, 0), Vector(8, 8, 8));
		pMine->v.classname = MAKE_STRING("ntf_mine");
		pMine->v.nextthink = gpGlobals->time;

		EntInfo[iIndex].UsedLandMines++;
		pMine->v.fuser2 = gpGlobals->time + 1.0;
		pMine->v.fuser3 = gpGlobals->time + 5.0;
		EntTimes[iIndex].NextLandMine = gpGlobals->time + 120.0;
		EntTimes[iIndex].NextBuild = gpGlobals->time + 2.0;
		EMIT_SOUND_DYN2(pMine, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		return;
	}

	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "_special2"))
	   && EntInfo[iIndex].UsedLandMines >= iMax && !pEntity->v.deadflag)
	{
		sprintf(szMsg, "> You have %d mine(s) already.\n", iMax);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	// --- detonate ------------------------------------------------------------
	if(!FStrEq(Cmd_Argv(0), "detspecial"))
		return;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_mine"))
	{
		if(pCEntity->pev->euser1 != pEntity)
			continue;
		if(pCEntity->pev->fuser2 >= gpGlobals->time)	// still arming
			continue;

		if(EntInfo[iIndex].UsedLandMines > 0)
			EntInfo[iIndex].UsedLandMines--;
		EntTimes[iIndex].NextBuild = 0;
		NeoTFLogCommand(pEntity, "ntf_destroyed_landmine");

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pCEntity->pev->origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = 175;
		pBoom->v.owner = pEntity;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_mine_detonation");

		NeoTFTalkEntity(pEntity, "> Your Landmine was destroyed.\n");

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pBoom->v.origin.x);
			WRITE_COORD(pBoom->v.origin.y);
			WRITE_COORD(pBoom->v.origin.z + 56);
			WRITE_SHORT(precached_models[14]);
			WRITE_BYTE(40);			// scale
			WRITE_BYTE(30);			// frame rate
			WRITE_BYTE(12);			// flags
		MESSAGE_END();

		pCEntity->pev->flags |= FL_KILLME;
	}
}

// ---------------------------------------------------------------------------
// NeoTFLandMineThink @ 00091eec
//
// Read from pseudocode; branch polarities and both messages taken from the raw
// disassembly.
//
// NOTE the point-contents test is CONTENTS_SOLID (-2), NOT CONTENTS_SKY. The
// decompile shows the bare -2 and it is tempting to read it as "sky" by analogy
// with the airstrike; const.h has CONTENTS_SOLID -2 and CONTENTS_SKY -6, so a
// mine embedded in world geometry is what bleeds 10 health per think.
//
// NOTE the ownership-failure block sets FL_KILLME and then FALLS THROUGH rather
// than returning -- the binary has no return there, so the proximity check below
// still runs on the same tick for an already-doomed mine. Preserved as read.
//
// The 7-unit proximity check is not the mine's damage trigger (that comes from
// the touch dispatcher); it is a safety that dismantles a mine which lands on
// top of a player, refunding the charge.
// ---------------------------------------------------------------------------
bool NeoTFLandMineThink(edict_t *pEntity)
{
	edict_t *pOwner;
	edict_t *pBoom;
	edict_t *pVictim;
	CBaseEntity *pCEntity;
	bool bGone;
	bool bWrongTeam;
	Vector vecBOrigin;

	// 0x00091F00 traces the contents at the brush-model centre, not at
	// pev->origin. For the mine the two are the same only while its bbox is
	// symmetric about the origin, so this has to go through VecBModelOrigin to
	// match -- the destroy-arm below still uses pev->origin directly, as read.
	vecBOrigin = VecBModelOrigin(pEntity);

	if(UTIL_PointContents(vecBOrigin) == CONTENTS_SOLID || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health -= 10.0;

	// an enemy EMP grenade nearby sets health to -1
	NeoTFEmpDetMine(pEntity);

	pOwner = pEntity->v.euser1;

	if(EntTimes[ENTINDEX(pOwner)].NextLandMine < gpGlobals->time)
		pEntity->v.health = -1;

	bWrongTeam = (pEntity->v.team != pOwner->v.team);

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone
	   || pOwner->free
	   || pEntity->v.health <= 999600
	   || NeoTFClientDisconnected(pOwner)
	   || bWrongTeam
	   || pOwner->v.playerclass != CLASS_DEMOMAN)
	{
		if(EntInfo[ENTINDEX(pOwner)].UsedLandMines > 0)
			EntInfo[ENTINDEX(pOwner)].UsedLandMines--;

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pEntity->v.origin;
		pBoom->v.velocity = g_vecZero;
		// A mine whose owner switched team fizzles (-5) instead of detonating.
		pBoom->v.dmg = bWrongTeam ? -5 : 175;
		pBoom->v.owner = pOwner;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_mine_detonation");

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pBoom->v.origin.x);
			WRITE_COORD(pBoom->v.origin.y);
			WRITE_COORD(pBoom->v.origin.z + 56);
			WRITE_SHORT(precached_models[14]);
			WRITE_BYTE(40);
			WRITE_BYTE(30);
			WRITE_BYTE(12);
		MESSAGE_END();

		if(!bGone && !pOwner->free)
		{
			NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_landmine", pOwner);
			NeoTFTalkEntity(pOwner, "> Your Landmine was destroyed.\n");
		}
		pEntity->v.flags |= FL_KILLME;
		// no return here -- see the header note
	}

	if(pEntity->v.flags & FL_ONGROUND)
	{
		// once it has rolled clear of its owner it stops being their problem
		if((pEntity->v.origin - pOwner->v.origin).Length() > 72)
			pEntity->v.owner = NULL;

		if(pEntity->v.flags & FL_ONGROUND)
		{
			pCEntity = NULL;
			while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 7))
			{
				if(!FStrEq(STRING(pCEntity->pev->classname), "player"))
					continue;

				pVictim = pCEntity->pev->pContainingEntity;
				if(!IsAlive(pVictim))
					continue;

				if(!FStrEq(NeoTFGetTeamName(pCEntity->pev->team), "SPECTATOR")
				   || pCEntity->pev->movetype != MOVETYPE_NOCLIP
				   || pCEntity->pev->solid)
				{
					EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/mine_deploy.wav",
					                0, 0, SND_STOP, PITCH_NORM);

					if(pOwner && OFFSET(pOwner) && !pOwner->free)
					{
						if(EntInfo[ENTINDEX(pOwner)].UsedLandMines > 0)
							EntInfo[ENTINDEX(pOwner)].UsedLandMines--;
						NeoTFTalkEntity(pOwner, "> Your Landmine has malfunctioned...dismantling it.\n");
						NeoTFLogTriggerCommand(pOwner, "ntf_dismantled_landmine", pOwner);
					}
					pEntity->v.flags |= FL_KILLME;
					return 0;
				}
			}
		}
	}

	pEntity->v.nextthink = gpGlobals->time + RANDOM_FLOAT(0.1, 0.3);
	return 1;
}

//=============================================================================
// DEMOMAN -- SENSOR MINES
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFSensorMineDeploy @ 00094abc
//
// Read from pseudocode; messages recovered from the raw disassembly. Structurally
// this is NeoTFLandMineDeploy with different cvars, strings and counters -- same
// 64-unit forward trace, same UTIL_CheckBox, same throw arc -- and no sticky
// variant. It differs in three ways worth noting:
//
//   * the mine is drawn kRenderTransAdd at renderamt 245 with renderfx 4 and
//     skin 0, where the landmine is opaque with skin 1
//   * it stamps fuser1 = now and fuser3 = now as well as the fuser2 arm time
//   * its per-owner lifetime slot is EntTimes.NextSensorMine (+144), while the
//     shared re-deploy gate is still EntTimes.NextBuild (+148)
// ---------------------------------------------------------------------------
void NeoTFSensorMineDeploy(edict_t *pEntity)
{
	int iMax;
	int iArmor;
	int iIndex;
	Vector vecEnd;
	edict_t *pMine;
	edict_t *pBoom;
	CBaseEntity *pCEntity;
	TraceResult tr;
	char szMsg[128];

	iMax = (int)NTF_SetCvarLimits("ntf_max_sensormines", 1, 50);
	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "senmine"))
	   && !pEntity->v.deadflag
	   && EntInfo[iIndex].UsedSensorMines < iMax)
	{
		if(EntTimes[iIndex].NextBuild > gpGlobals->time)
		{
			sprintf(szMsg, "> You have less than %d second(s) for next SensorMine deployment.\n",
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

		iArmor = (int)NTF_SetCvarLimits("ntf_sensormine_armor", 5, 100);
		if(pEntity->v.armorvalue < iArmor)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_sensormine");
		pEntity->v.armorvalue -= iArmor;

		pMine = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pMine);
		pMine->v.origin = tr.vecEndPos;
		pMine->v.angles = Vector(0, pEntity->v.v_angle.y, 0);
		UTIL_MakeVectors(pEntity->v.v_angle);
		pMine->v.velocity = pEntity->v.velocity * 0.5 + gpGlobals->v_forward * 256
		                    + Vector(0, 0, 128);
		pMine->v.takedamage = DAMAGE_YES;
		pMine->v.max_health = 1000000;
		pMine->v.health = 1000000;
		pMine->v.euser1 = pEntity;
		pMine->v.owner = pEntity;
		pMine->v.movetype = MOVETYPE_TOSS;
		pMine->v.solid = SOLID_BBOX;
		pMine->v.team = pEntity->v.team;
		SET_MODEL(pMine, "models/neotf/neo_landmine.mdl");
		NEOFLAG(pMine, 13);
		UTIL_SetSize(VARS(pMine), Vector(-8, -8, 0), Vector(8, 8, 8));
		pMine->v.renderamt = 245;
		pMine->v.skin = 0;
		pMine->v.rendermode = kRenderTransAdd;
		pMine->v.renderfx = 4;
		pMine->v.classname = MAKE_STRING("ntf_sensormine");
		pMine->v.nextthink = gpGlobals->time;

		EntInfo[iIndex].UsedSensorMines++;
		pMine->v.fuser1 = gpGlobals->time;
		pMine->v.fuser2 = gpGlobals->time + 1.0;
		pMine->v.fuser3 = gpGlobals->time;
		EntTimes[iIndex].NextSensorMine = gpGlobals->time + 120.0;
		EntTimes[iIndex].NextBuild = gpGlobals->time + 2.0;
		EMIT_SOUND_DYN2(pMine, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		pMine->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pMine, "team_no", UTIL_dtos1(pEntity->v.team));
		return;
	}

	if((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "senmine"))
	   && EntInfo[iIndex].UsedSensorMines >= iMax && !pEntity->v.deadflag)
	{
		sprintf(szMsg, "> You have %d sensor mine(s) already.\n", iMax);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	// --- detonate ------------------------------------------------------------
	if(!FStrEq(Cmd_Argv(0), "detspecial"))
		return;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_sensormine"))
	{
		if(pCEntity->pev->euser1 != pEntity)
			continue;
		if(pCEntity->pev->fuser2 >= gpGlobals->time)	// still arming
			continue;

		if(EntInfo[iIndex].UsedSensorMines > 0)
			EntInfo[iIndex].UsedSensorMines--;
		EntTimes[iIndex].NextBuild = 0;
		NeoTFLogCommand(pEntity, "ntf_destroyed_sensormine");

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pCEntity->pev->origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = 175;
		pBoom->v.owner = pEntity;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_sensormine_detonation");

		NeoTFTalkEntity(pEntity, "> Your Sensor Mine was destroyed.\n");

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pBoom->v.origin.x);
			WRITE_COORD(pBoom->v.origin.y);
			WRITE_COORD(pBoom->v.origin.z + 56);
			WRITE_SHORT(precached_models[14]);
			WRITE_BYTE(40);
			WRITE_BYTE(30);
			WRITE_BYTE(12);
		MESSAGE_END();

		pCEntity->pev->flags |= FL_KILLME;
	}
}

// ---------------------------------------------------------------------------
// NeoTFSensorMineThink @ 000953f8
//
// Read from pseudocode; branch polarities from the raw disassembly.
//
// The sensing half runs on a 0.6-second duty cycle (fuser1): it picks the
// nearest enemy player the mine has line of sight to, and if that is within 199
// units it chirps, warns the owner (rate-limited separately on fuser3 at 0.25 s)
// and draws a 200-unit TE_BEAMTORUS so the owner can see the trigger radius.
// It does NOT detonate on its own -- the warning is the whole point, the owner
// still has to press detspecial.
//
// The teardown half is the same code as NeoTFLandMineThink including the
// fall-through after FL_KILLME, with two differences: the damage threshold is
// 999700 rather than 999600, and it counts EntInfo.UsedSensorMines.
// ---------------------------------------------------------------------------
bool NeoTFSensorMineThink(edict_t *pEntity)
{
	edict_t *pOwner;
	edict_t *pBoom;
	edict_t *pVictim;
	CBaseEntity *pCEntity;
	CBaseEntity *pCBest;
	TraceResult tr;
	bool bGone;
	bool bWrongTeam;
	bool bValid;
	float flDist;
	float flBest;

	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health -= 10.0;

	NeoTFEmpDetMine(pEntity);

	pOwner = pEntity->v.euser1;

	// --- sensing sweep, every 0.6 s ------------------------------------------
	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		pCBest = NULL;
		flBest = 8192;
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
		{
			bValid = false;
			UTIL_TraceLine(pEntity->v.origin + Vector(0, 0, 48), pCEntity->pev->origin,
			               dont_ignore_monsters, pEntity, &tr);
			if(tr.pHit == pCEntity->pev->pContainingEntity)
			{
				flDist = (pCEntity->pev->origin - pEntity->v.origin).Length();
				if(flBest > flDist && pEntity->v.team != pCEntity->pev->team)
					bValid = ((TeamAlly[pEntity->v.team - 1] >> (pCEntity->pev->team - 1)) ^ 1) & 1;
			}
			if(bValid)
			{
				flBest = (pCEntity->pev->origin - pEntity->v.origin).Length();
				pCBest = pCEntity;
			}
		}

		if(pCBest && flBest <= 199)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_STATIC, "buttons/bell1.wav", 1.0, 0.8, 0, 100);

			if(pEntity->v.fuser3 < gpGlobals->time)
			{
				NeoTFTalkEntity(pOwner, "> Enemies in sensor mine range: DETONATE NOW!!!\n");
				pEntity->v.fuser3 = gpGlobals->time + 0.25;
			}

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMTORUS);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 200);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(0);			// start frame
				WRITE_BYTE(0);			// frame rate
				WRITE_BYTE(9);			// life
				WRITE_BYTE(2);			// width
				WRITE_BYTE(0);			// noise
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(40);			// brightness
				WRITE_BYTE(0);			// speed
			MESSAGE_END();
		}

		pEntity->v.fuser1 = gpGlobals->time + 0.6;
	}

	if(EntTimes[ENTINDEX(pOwner)].NextSensorMine < gpGlobals->time)
		pEntity->v.health = -1;

	bWrongTeam = (pEntity->v.team != pOwner->v.team);

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone
	   || pOwner->free
	   || pEntity->v.health <= 999700
	   || NeoTFClientDisconnected(pOwner)
	   || bWrongTeam
	   || pOwner->v.playerclass != CLASS_DEMOMAN)
	{
		if(EntInfo[ENTINDEX(pOwner)].UsedSensorMines > 0)
			EntInfo[ENTINDEX(pOwner)].UsedSensorMines--;

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pEntity->v.origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = bWrongTeam ? -5 : 175;
		pBoom->v.owner = pOwner;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_sensormine_detonation");
		pEntity->v.flags |= FL_KILLME;

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pBoom->v.origin.x);
			WRITE_COORD(pBoom->v.origin.y);
			WRITE_COORD(pBoom->v.origin.z + 56);
			WRITE_SHORT(precached_models[14]);
			WRITE_BYTE(40);
			WRITE_BYTE(30);
			WRITE_BYTE(12);
		MESSAGE_END();

		if(!bGone && !pOwner->free)
		{
			NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_sensormine", pOwner);
			NeoTFTalkEntity(pOwner, "> Your Sensor Mine was destroyed.\n");
		}
		// falls through, same as NeoTFLandMineThink
	}

	if(pEntity->v.flags & FL_ONGROUND)
	{
		if((pEntity->v.origin - pOwner->v.origin).Length() > 72)
			pEntity->v.owner = NULL;

		if(pEntity->v.flags & FL_ONGROUND)
		{
			pCEntity = NULL;
			while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 7))
			{
				if(!FStrEq(STRING(pCEntity->pev->classname), "player"))
					continue;

				pVictim = pCEntity->pev->pContainingEntity;
				if(!IsAlive(pVictim))
					continue;

				if(!FStrEq(NeoTFGetTeamName(pCEntity->pev->team), "SPECTATOR")
				   || pCEntity->pev->movetype != MOVETYPE_NOCLIP
				   || pCEntity->pev->solid)
				{
					EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/mine_deploy.wav",
					                0, 0, SND_STOP, PITCH_NORM);

					if(pOwner && OFFSET(pOwner) && !pOwner->free)
					{
						if(EntInfo[ENTINDEX(pOwner)].UsedSensorMines > 0)
							EntInfo[ENTINDEX(pOwner)].UsedSensorMines--;
						NeoTFTalkEntity(pOwner, "> Your Sensor Mine has malfunctioned...dismantling it.\n");
						NeoTFLogTriggerCommand(pOwner, "ntf_dismantled_sensormine", pOwner);
					}
					pEntity->v.flags |= FL_KILLME;
					return 0;
				}
			}
		}
	}

	pEntity->v.nextthink = gpGlobals->time + RANDOM_FLOAT(0.1, 0.3);
	return 1;
}

//=============================================================================
// SOLDIER -- TRIPMINES
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFTripmineSpawn @ 000cb0b0
//
// Read from pseudocode; messages recovered from the raw disassembly.
//
// Unlike the demoman's mines this sticks to a surface HL-style and fires a
// laser: vuser1 is the beam direction (v_forward at spawn) and vuser2 the far
// endpoint 2048 units along it, which NeoTFTripmineThink traces every tick.
//
// The surface rules are strict -- it refuses to attach to a player, a multigun,
// anything whose classname starts with "building_" or "ntf_", anything flagged
// FL_CONVEYOR, or within 15 units of another tripmine.
//
// "buildspecial2" only reaches here when the soldier has no ntf_reconremote out;
// "tripmine" always does.
// ---------------------------------------------------------------------------
void NeoTFTripmineSpawn(edict_t *pEntity)
{
	int iArmor;
	int iMax;
	int iIndex;
	bool bHasRemote;
	bool bBlocked;
	Vector vecAngles;
	Vector vecSrc;
	Vector vecPos;
	Vector vecDir;
	edict_t *pMine;
	CBaseEntity *pCEntity;
	TraceResult tr;
	char szMsg[144];

	iArmor = (int)NTF_SetCvarLimits("ntf_tripmine_armor", 25, 150);
	iMax = (int)NTF_SetCvarLimits("ntf_max_tripmines", 1, 5);
	iIndex = ENTINDEX(pEntity);

	bHasRemote = UTIL_FindEntityByOwner(pEntity, 0, "ntf_reconremote");

	if(!FStrEq(Cmd_Argv(0), "tripmine")
	   && !(FStrEq(Cmd_Argv(0), "buildspecial2") && !bHasRemote))
		return;

	if(pEntity->v.deadflag)
		return;

	if(EntInfo2[iIndex].UsedTripmines >= iMax)
	{
		sprintf(szMsg, "> You already have %d mines deployed\n", iMax);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	if(NeoTFNoBuildAreas(pEntity, 64) || UTIL_IsInRespawn(pEntity, 512))
	{
		// note: plain TalkEntity here, not the rate-limited variant
		NeoTFTalkEntity(pEntity, "> You're not allowed to build Tripmines here!\n");
		return;
	}

	if(pEntity->v.armorvalue < iArmor)
	{
		sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
		return;
	}

	vecAngles = pEntity->v.v_angle + pEntity->v.punchangle;
	UTIL_MakeVectors(vecAngles);
	vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
	UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 128, dont_ignore_monsters, pEntity, &tr);

	if(tr.flFraction >= 1.0)
		return;

	vecPos = tr.vecEndPos + tr.vecPlaneNormal * 8;

	bBlocked = false;
	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_monster_tripmine"))
	{
		if((pCEntity->pev->origin - vecPos).Length() < 15)
			bBlocked = true;
	}

	if(!tr.pHit)
		return;
	if(tr.pHit->v.flags & FL_CONVEYOR)
		return;
	if(NeoTFIsPlayer(tr.pHit) || NeoTFIsMultigun(tr.pHit) || bBlocked)
		return;
	if(UTIL_IsSubstring(STRING(tr.pHit->v.classname), "building_", 1))
		return;
	if(UTIL_IsSubstring(STRING(tr.pHit->v.classname), "ntf_", 1))
		return;

	NeoTFLogCommand(pEntity, "ntf_tripmine_spawn");
	vecAngles = UTIL_VecToAngles(tr.vecPlaneNormal);
	pEntity->v.armorvalue -= iArmor;

	pMine = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pMine);
	pMine->v.owner = pEntity;
	pMine->v.origin = vecPos;
	pMine->v.angles = vecAngles;
	pMine->v.gravity = 0;
	pMine->v.team = pEntity->v.team;
	pMine->v.movetype = MOVETYPE_NONE;
	pMine->v.solid = SOLID_NOT;
	SET_MODEL(pMine, "models/v_tripmine.mdl");
	NEOFLAG(pMine, 13);
	pMine->v.frame = 0;
	pMine->v.body = 3;
	pMine->v.sequence = 7;			// "armed" idle
	NTF_ResetSequenceInfo(pMine);
	pMine->v.framerate = 0;
	UTIL_SetSize(VARS(pMine), Vector(-8, -8, -8), Vector(8, 8, 8));
	UTIL_SetOrigin(VARS(pMine), pMine->v.origin);
	pMine->v.classname = MAKE_STRING("ntf_monster_tripmine");

	// SF_TRIPMINE_INSTANT_ON arms in 1 s instead of 2.5
	if(pMine->v.spawnflags & 1)
		pMine->v.fuser1 = gpGlobals->time + 1.0;
	else
		pMine->v.fuser1 = gpGlobals->time + 2.5;

	pMine->v.iuser1 = 0;
	pMine->v.takedamage = DAMAGE_YES;
	pMine->v.dmg = 150;
	pMine->v.max_health = 1000000;
	pMine->v.health = 1000000;

	UTIL_MakeAimVectors(pMine->v.angles);
	pMine->v.vuser1 = gpGlobals->v_forward;
	pMine->v.vuser2 = pMine->v.origin + pMine->v.vuser1 * 2048;

	if(pMine->v.owner)
	{
		EMIT_SOUND_DYN2(pMine, CHAN_VOICE, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		EMIT_SOUND_DYN2(pMine, CHAN_BODY, "weapons/mine_charge.wav", 0.2, 0.8, 0, 100);
		pMine->v.euser1 = pMine->v.owner;
	}

	pMine->v.nextthink = gpGlobals->time + 0.2;
	EntInfo2[iIndex].UsedTripmines++;
	// keyed off the MINE's index here, unlike the demoman mines which key the
	// same slot off the owner -- read as-is from the binary.
	EntTimes[ENTINDEX(pMine)].NextLandMine = gpGlobals->time + 120.0;
	pMine->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
	NeoTFSetEntKeyValue(pMine, "team_no", UTIL_dtos1(pEntity->v.team));
}

// ---------------------------------------------------------------------------
// NeoTFTripmineThink @ 0x000CB864
//
// Recovered from the IDA disassembly listing (the stub that used to be here is
// gone). Every branch below cites the VA it came from.
//
// State machine on pev->iuser1, dispatched at 0x000CBCC0:
//   0  just placed        -> iuser1 = 1, rethink in 0.25 s   (0x000CBCCA)
//   1  settling           -> latch what it is stuck to, wait for the placer to
//                            move >64 units off, then go solid and fire the beam
//   2  armed              -> retrace the beam each tick        (0x000CC2E0)
//   3  triggered          -> kill the beam, health = -2, rethink immediately
//   4  dead
//
// Teardown + detonation at 0x000CBAC1. The blast is NOT a grenade -- the
// tf_gl_grenade only carries pev->dmg for the radius damage; the lethal part is
// NTF_FireBullets at 0x000CBCB6 with 25 pellets and 768 damage, halved to 384
// when the beam endpoint sits inside a no-build area (0x000CBC57).
//
// The no-build test is done by building a TEMPORARY edict on the stack whose
// v.origin is the mine's vuser3 (the live beam endpoint) and asking about that
// point -- see 0x000CBC1F, where an entvars_t constructor runs on a stack
// buffer and the origin is written at +0x88. Reproduced literally.
// ---------------------------------------------------------------------------
bool NeoTFTripmineThink(edict_t *pEntity)
{
	float flDelta;
	bool bWrongTeam;
	bool bGone;
	int iIndex;
	int iDmg;
	edict_t *pOwner;
	edict_t *pBoom;
	edict_t *pOldOwner;
	edict_t *pMissileOwner;
	edict_t edTemp;
	CBaseEntity *pCEntity;
	TraceResult tr;
	TraceResult tr2;
	Vector vecSrc;
	bool bTrigger;
	bool bBlocked;
	int iIFF;

	flDelta = 0.1;
	pOwner = pEntity->v.euser1;
	iIndex = ENTINDEX(pEntity);

	bWrongTeam = false;
	if(pOwner)
		bWrongTeam = (pEntity->v.team != pOwner->v.team);

	NeoTFEmpDetMine(pEntity);

	// 0x000CB8B0-ish: damaged past -1, or the 120 s lifetime expired, arms the
	// "must die" flag rather than killing outright, so the teardown below runs.
	if(pEntity->v.health <= -1 || EntTimes[iIndex].NextLandMine < gpGlobals->time)
	{
		if(!pEntity->v.iuser2)
			pEntity->v.iuser2 = 1;
	}

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(!bGone
	   && !pOwner->free
	   && !pEntity->v.iuser2
	   && pEntity->v.health > 999950
	   && !bWrongTeam
	   && pOwner->v.playerclass == CLASS_SOLDIER)
	{
		// --- state 0: arm delay (0x000CBCC0) ---------------------------------
		if(pEntity->v.iuser1 == 0)
		{
			pEntity->v.iuser1 = 1;
			flDelta = 0.25;
		}
		else if(pEntity->v.iuser1 == 2)
		{
			// --- state 2: armed, retrace the beam (0x000CC2E0) ---------------
			// trace_flags = 1 so the trace reports glass too (0x000CC2F8)
			gpGlobals->trace_flags = 1;
			UTIL_TraceLine(pEntity->v.origin, pEntity->v.vuser2,
			               dont_ignore_monsters, pEntity, &tr);

			bTrigger = false;

			// 0x000CC325: no beam entity yet -- (re)build it
			if(!pEntity->v.euser3)
			{
				UTIL_TraceLine(pEntity->v.origin, pEntity->v.vuser2,
				               dont_ignore_monsters, pEntity, &tr2);
				pEntity->v.fuser2 = tr2.flFraction;
				if(pEntity->v.iuser1 != 2)
					pEntity->v.iuser1 = 2;
				pEntity->v.vuser3 = pEntity->v.origin
				                    + pEntity->v.vuser1 * 2048 * pEntity->v.fuser2;
				NTF_Tripbeam(pEntity, pEntity->v.vuser3);
				if(tr2.pHit)
					pEntity->v.euser2 = tr2.pHit;
			}

			// 0x000CC44x: the beam length changing by more than 0.001 is the
			// trip. An unchanged beam still trips if whatever was holding it
			// has vanished.
			if(fabs(pEntity->v.fuser2 - tr.flFraction) <= 0.001)
			{
				if(!pEntity->v.euser2)
					bTrigger = true;
			}
			else
			{
				bTrigger = true;
				if(tr.pHit && !FStrEq(STRING(tr.pHit->v.classname), "worldspawn"))
				{
					iIFF = NeoTFGetIFF(tr.pHit, pEntity);
					if(!NeoTFIsPlayer(tr.pHit))
					{
						if(tr.pHit->v.team)
						{
							// a friendly non-player breaking the beam is ignored
							if(iIFF == 1 || iIFF == 2)
							{
								pEntity->v.nextthink = gpGlobals->time + flDelta;
								return 1;
							}
						}
						else
						{
							// 0x000CC4F4: unowned entity -- if it is a TFC
							// missile, judge it by whoever fired it
							pMissileOwner = NTF_GetTFCMissileOwner(tr.pHit);
							if(pMissileOwner)
								iIFF = NeoTFGetIFF(tr.pHit, pMissileOwner);
							else
								iIFF = 0;
						}
					}
					if((iIFF == 1 && ENTINDEX(tr.pHit) != ENTINDEX(pOwner)) || iIFF == 2)
					{
						pEntity->v.nextthink = gpGlobals->time + flDelta;
						return 1;
					}
				}
			}

			if(bTrigger)
			{
				pEntity->v.takedamage = DAMAGE_NO;
				if(pEntity->v.iuser1 != 3)
					pEntity->v.iuser1 = 3;
			}
		}
		else if(pEntity->v.iuser1 == 3)
		{
			// --- state 3: triggered ------------------------------------------
			if(pEntity->v.euser3)
			{
				pEntity->v.euser3->v.iuser3 = 0;
				pEntity->v.euser3->v.flags |= FL_KILLME;
			}
			pEntity->v.health = -2;
			flDelta = 0;
			if(pEntity->v.iuser1 != 4)
				pEntity->v.iuser1 = 4;
		}
		else if(pEntity->v.iuser1 == 1)
		{
			// --- state 1: settle onto the surface, then arm ------------------
			bBlocked = false;
			if(!pEntity->v.euser2)
			{
				pOldOwner = pEntity->v.owner;
				pEntity->v.owner = NULL;
				UTIL_TraceLine(pEntity->v.origin + pEntity->v.vuser1 * 8,
				               pEntity->v.origin - pEntity->v.vuser1 * 32,
				               dont_ignore_monsters, pEntity, &tr);
				if(tr.fStartSolid || (pOldOwner && tr.pHit == pOldOwner))
				{
					// still inside the placer -- wait another 0.1 s
					pEntity->v.fuser1 = pEntity->v.fuser1 + 0.1;
					pEntity->v.owner = pOldOwner;
					bBlocked = true;
				}
				if(tr.flFraction < 1.0 && !bBlocked)
				{
					pEntity->v.owner = tr.pHit;
					pEntity->v.euser2 = tr.pHit;
				}
			}

			if(pEntity->v.fuser1 < gpGlobals->time && !bBlocked)
			{
				if((pEntity->v.origin - pOwner->v.origin).Length() > 64)
				{
					pEntity->v.solid = SOLID_BBOX;
					pEntity->v.movetype = MOVETYPE_NONE;
					UTIL_SetOrigin(VARS(pEntity), pEntity->v.origin);
					UTIL_TraceLine(pEntity->v.origin, pEntity->v.vuser2,
					               dont_ignore_monsters, pEntity, &tr2);
					pEntity->v.fuser2 = tr2.flFraction;
					pEntity->v.vuser3 = pEntity->v.origin
					                    + pEntity->v.vuser1 * 2048 * pEntity->v.fuser2;
					NTF_Tripbeam(pEntity, pEntity->v.vuser3);
					EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/mine_activate.wav",
					                0.5, 0.8, 0, 100);
					if(pEntity->v.iuser1 != 2)
						pEntity->v.iuser1 = 2;
				}
			}

			// 0x000CC0B0: once solid, a player standing on it dismantles it
			if(pEntity->v.solid == SOLID_BBOX)
			{
				pCEntity = NULL;
				while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 7))
				{
					if(!FStrEq(STRING(pCEntity->pev->classname), "player"))
						continue;
					if(!IsAlive(pCEntity->pev->pContainingEntity))
						continue;
					if(!FStrEq(NeoTFGetTeamName(pCEntity->pev->team), "SPECTATOR")
					   || pCEntity->pev->movetype != MOVETYPE_NOCLIP
					   || pCEntity->pev->solid)
					{
						EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/mine_deploy.wav",
						                0, 0, SND_STOP, PITCH_NORM);
						EMIT_SOUND_DYN2(pEntity, CHAN_BODY, "weapons/mine_charge.wav",
						                0, 0, SND_STOP, PITCH_NORM);
						if(pOwner && OFFSET(pOwner) && !pOwner->free)
						{
							if(EntInfo2[ENTINDEX(pOwner)].UsedTripmines > 0)
								EntInfo2[ENTINDEX(pOwner)].UsedTripmines--;
							if(pEntity->v.euser3)
							{
								pEntity->v.euser3->v.iuser3 = 0;
								pEntity->v.euser3->v.flags |= FL_KILLME;
							}
							NeoTFTalkEntity(pOwner, "> Your Tripmine has malfunctioned...dismantling it.\n");
							NeoTFLogTriggerCommand(pOwner, "ntf_dismantled_tripmine", pOwner);
							EMIT_SOUND_DYN2(pOwner, CHAN_WEAPON, "items/gunpickup2.wav",
							                1.0, 0.8, 0, RANDOM_LONG(0, 3) + 98);
							MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pOwner);
								WRITE_STRING("d_tripmine");
							MESSAGE_END();
						}
						pEntity->v.flags |= FL_KILLME;
						return 0;
					}
				}
			}
		}

		pEntity->v.nextthink = gpGlobals->time + flDelta;
		return 1;
	}

	// =========================================================================
	// TEARDOWN + DETONATION (0x000CB9C9 onwards)
	// =========================================================================
	if(EntInfo2[ENTINDEX(pOwner)].UsedTripmines > 0)
		EntInfo2[ENTINDEX(pOwner)].UsedTripmines--;

	NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_tripmine", pOwner);

	// 0x000CBA57: and ah,45h / dec ah / cmp ah,40h / jnb  ==  ST(0) > operand,
	// so the message is skipped while NextTalk is still ahead of now. Note it
	// is keyed on the MINE's entity index, not the owner's.
	if(!(EntTimes[iIndex].NextTalk > gpGlobals->time))
	{
		NeoTFTalkEntity(pOwner, "> Your Tripmine was Destroyed\n");
		EntTimes[iIndex].NextTalk = gpGlobals->time + 1.0;
	}

	// 0x000CBAA0: drop the beam entity
	if(pEntity->v.euser3)
	{
		pEntity->v.euser3->v.iuser3 = 0;
		pEntity->v.euser3->v.flags |= FL_KILLME;
	}

	pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	m_DispatchSpawn(pBoom);
	pBoom->v.origin = pEntity->v.origin;
	pBoom->v.velocity = g_vecZero;

	// 0x000CBB3F: a mine whose owner changed team fizzles at -5 instead
	if(bWrongTeam)
		pEntity->v.dmg = -5;
	pBoom->v.dmg = pEntity->v.dmg;
	pBoom->v.owner = pOwner;
	pBoom->v.effects |= EF_NODRAW;
	pBoom->v.nextthink = gpGlobals->time;
	pBoom->v.classname = MAKE_STRING("ntf_tripmine");

	// 0x000CBB93 / 0x000CBBA0: no bullet blast if it fizzled or was dismantled
	if(!bWrongTeam && !pEntity->v.iuser2)
	{
		UTIL_MakeAimVectors(pEntity->v.angles);
		vecSrc = pEntity->v.origin + gpGlobals->v_forward * 32;

		iDmg = 768;
		memset(&edTemp, 0, sizeof(edTemp));
		edTemp.v.origin = pEntity->v.vuser3;
		if(NeoTFNoBuildAreas(&edTemp, 64))
			iDmg = 384;

		NTF_FireBullets(pEntity, 25, vecSrc, gpGlobals->v_forward,
		                Vector(0.5, 0.04362, 0.04362), (float)iDmg,
		                7, 1, 50, pOwner, "ntf_tripmine");
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}


//=============================================================================
// DEMOMAN -- EMP DETONATION MINE
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFEmpDetMine @ 001104b0
//
// Read from binary. Runs on a deployed mine: finds the nearest live enemy
// tf_weapon_empgrenade and, if it is within 96 units, detonates it early
// (deadflag = DEAD_DEAD, velocity zeroed, dmgtime = now) and destroys itself.
// TeamAlly[] is consulted so allied teams' EMPs are ignored.
//
// The search seed distance 8192 and the 96-unit trigger radius are read as
// literals. The binary computes the distance twice (once for the test, once
// for the store); that redundancy is dropped here.
// ---------------------------------------------------------------------------
void NeoTFEmpDetMine(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	CBaseEntity *pCBest;
	float flBest;
	float flDist;
	int iMyTeam;
	int iTheirTeam;
	bool bValid;

	pCBest = NULL;
	flBest = 8192;
	pCEntity = NULL;

	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "tf_weapon_empgrenade"))
	{
		flDist = (pCEntity->pev->origin - pEntity->v.origin).Length();
		bValid = false;

		if(flBest > flDist && !pCEntity->pev->deadflag)
		{
			iMyTeam = pEntity->v.team;
			iTheirTeam = pCEntity->pev->owner->v.team;
			if(iMyTeam != iTheirTeam)
				bValid = ((TeamAlly[iMyTeam - 1] >> (iTheirTeam - 1)) ^ 1) & 1;
		}

		if(bValid)
		{
			flBest = flDist;
			pCBest = pCEntity;
		}
	}

	if(pCBest && flBest < 96)
	{
		if(!pCBest->pev->deadflag)
		{
			pCBest->pev->deadflag = DEAD_DEAD;
			pCBest->pev->velocity = g_vecZero;
			pCBest->pev->dmgtime = gpGlobals->time;
		}
		pEntity->v.health = -1;
	}
}

//=============================================================================
// SPY -- HOVERBOARD
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFHoverBoardDeploy @ 000b87f4
//
// Read from binary. Three command paths share one function:
//   "buildspecial2" / "hoverboard" with no board out  -> build
//   "buildspecial2" / "hoverboard" with a board out   -> destroy
//   "detspecial"                                      -> destroy
//
// RECONSTRUCTED: the two cvar reads. NTF_SetCvarLimits() clamps the cvar into
// the given range and returns the clamped value; Hex-Rays folds the returned
// value down to whichever limit constant happened to be on the x87 stack, so
// the literal decompile reads "(int)5.0" for the armour cost. Since the very
// same value is printed in "> You need %d armor to build this." and the shipped
// default of ntf_hoverboard_armor is 10, the constant is clearly the clamp
// minimum and not the value. The cvar read is restored here.
//
// The board is built out of a "tf_nailgun_nail", which is what gives it
// movement without a custom entity class.
// ---------------------------------------------------------------------------
void NeoTFHoverBoardDeploy(edict_t *pEntity)
{
	int iIndex;
	int iArmor;
	int iSpeed;
	edict_t *pBoard;
	CBaseEntity *pCBoard;
	char szMsg[140];

	iIndex = ENTINDEX(pEntity);

	if((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "hoverboard"))
	   && !pEntity->v.deadflag && !EntBool[iIndex].HoverBoardOn)
	{
		if(UTIL_FindEntityByOwner(pEntity, 0, "item_tfgoal"))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...Hoverboard activation cancelled.\n");
			return;
		}

		if(NeoTFNoBuild(pEntity))
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_hoverboard_armor", 5, 75);
		iSpeed = (int)NTF_SetCvarLimits("ntf_hoverboard_speed", 240, 400);

		if(pEntity->v.armorvalue < iArmor)
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		pEntity->v.armorvalue -= iArmor;
		NeoTFLogCommand(pEntity, "ntf_hoverboard");

		pBoard = CREATE_NAMED_ENTITY(MAKE_STRING("tf_nailgun_nail"));
		m_DispatchSpawn(pBoard);
		pBoard->v.gravity = 0.5;
		pBoard->v.classname = MAKE_STRING("ntf_hoverboard");
		pBoard->v.movetype = MOVETYPE_FOLLOW;
		pBoard->v.aiment = pEntity;
		pBoard->v.v_angle = pEntity->v.v_angle;
		pBoard->v.angles = pEntity->v.angles;
		UTIL_MakeVectors(pEntity->v.v_angle);
		pBoard->v.owner = pEntity;
		pBoard->v.euser1 = pEntity;
		pBoard->v.dmg = 0;
		pBoard->v.max_health = 1000000;
		pBoard->v.health = 1000000;
		pBoard->v.team = pEntity->v.team;
		pBoard->v.iuser2 = 0;
		pBoard->v.iuser3 = 0;
		pBoard->v.solid = SOLID_BBOX;

		pEntity->v.gravity = pBoard->v.gravity;
		pEntity->v.movetype = MOVETYPE_FLY;
		pEntity->v.velocity = gpGlobals->v_forward * iSpeed;
		pEntity->v.avelocity = g_vecZero;
		EntBool[iIndex].HoverBoardOn = 1;

		SET_MODEL(pBoard, "models/neotf/neo_hoverboard.mdl");
		NEOFLAG(pBoard, 5);
		pBoard->v.skin = pEntity->v.team;
		pBoard->v.nextthink = gpGlobals->time + 0.01;
		pBoard->v.fuser1 = gpGlobals->time + 1.0;
		EMIT_SOUND_DYN2(pBoard, CHAN_ITEM, "items/itembk2.wav", 1.0, 0.8, 0, 100);
		pBoard->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pBoard, "team_no", UTIL_dtos1(pEntity->v.team));

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
			WRITE_BYTE(1);
			WRITE_STRING("d_tracktrain");
			NeoTFWriteTeamColour(pEntity->v.team);
		MESSAGE_END();
		return;
	}

	if(((FStrEq(Cmd_Argv(0), "buildspecial2") || FStrEq(Cmd_Argv(0), "hoverboard"))
	    && EntBool[iIndex].HoverBoardOn && !pEntity->v.deadflag)
	   || FStrEq(Cmd_Argv(0), "detspecial"))
	{
		pCBoard = NULL;
		while(pCBoard = UTIL_FindEntityByClassname(pCBoard, "ntf_hoverboard"))
		{
			if(pCBoard->pev->owner == pEntity)
			{
				NeoTFLogCommand(pEntity, "ntf_destroyed_hoverboard");
				pCBoard->pev->iuser2 = 1;
				NeoTFTalkEntity(pEntity, "> You destroyed your Hoverboard.\n");
			}
		}
	}
}

// ---------------------------------------------------------------------------
// NeoTFHoverBoardThink @ 000b8e2c
//
// Read from binary; the two cvar reads are RECONSTRUCTED for the same reason
// as in NeoTFHoverBoardDeploy above (Hex-Rays folds them to a clamp limit).
//
// Controls: +back reverses, +use stops dead, anything else drives forward at
// ntf_hoverboard_speed. Armour drains ntf_hoverboard_armordrain per second,
// water or picking up the flag destroys the board, and the board's skin is
// forced to 0 while its rider is disguised.
// ---------------------------------------------------------------------------
bool NeoTFHoverBoardThink(edict_t *pEntity)
{
	int iSpeed;
	int iDrain;
	int iSkin;
	bool bGone;
	edict_t *pOwner;
	edict_t *pPlayer;

	iSpeed = (int)NTF_SetCvarLimits("ntf_hoverboard_speed", 240, 400);
	iDrain = (int)NTF_SetCvarLimits("ntf_hoverboard_armordrain", 1, 10);

	pOwner = pEntity->v.owner;

	if(NeoTFIsFlagCarrier(pOwner) || pOwner->v.armorvalue < iDrain)
	{
		NeoTFTalkEntity(pOwner, "> Hoverboard destroyed\n");
		pEntity->v.health = -1;
	}

	if(pOwner->v.waterlevel > 0)
	{
		NeoTFTalkEntity(pOwner, "> OH McFLY..hoverboards DONT WORK on water!\n");
		pEntity->v.health = -1;
	}

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	pPlayer = pEntity->v.euser1;

	if(bGone
	   || pOwner->free
	   || pEntity->v.iuser2
	   || pPlayer->v.playerclass != CLASS_SPY
	   || pEntity->v.health <= 999990
	   || pEntity->v.team != pPlayer->v.team
	   || pOwner->v.deadflag)
	{
		if(!bGone && !pOwner->free)
		{
			pPlayer->v.movetype = MOVETYPE_WALK;
			pPlayer->v.gravity = 1.0;
			EntBool[ENTINDEX(pPlayer)].HoverBoardOn = 0;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pOwner);
				WRITE_BYTE(0);
				WRITE_STRING("d_tracktrain");
				NeoTFWriteTeamColour(pPlayer->v.team);
			MESSAGE_END();
		}

		pEntity->v.aiment = NULL;
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		if(pPlayer->v.armorvalue < iDrain)
			pPlayer->v.armorvalue = 0;
		else
			pPlayer->v.armorvalue -= iDrain;
		pEntity->v.fuser1 = gpGlobals->time + 1.0;
	}

	if(pEntity->v.iuser3 == 50)
	{
		EMIT_SOUND_DYN2(pPlayer, CHAN_VOICE, "items/itembk2.wav", 1.0, 0.8, 0, 100);
		pEntity->v.iuser3 = 0;
	}
	else
	{
		pEntity->v.iuser3++;
	}

	pEntity->v.v_angle = pOwner->v.v_angle;
	pEntity->v.angles = pOwner->v.angles;
	UTIL_MakeVectors(pEntity->v.v_angle);

	if(pOwner->v.button & IN_BACK)
		pOwner->v.velocity = gpGlobals->v_forward * -iSpeed;
	else if(pOwner->v.button & IN_USE)
		pOwner->v.velocity = gpGlobals->v_forward * 0;
	else
		pOwner->v.velocity = gpGlobals->v_forward * iSpeed;

	iSkin = pEntity->v.team;
	if(SpyInfo[ENTINDEX(pOwner)].DisguiseTeam)
		iSkin = 0;
	if(pEntity->v.skin != iSkin)
		pEntity->v.skin = iSkin;

	pEntity->v.nextthink = gpGlobals->time + 0.01;
	return 1;
}

//=============================================================================
// ALL CLASSES -- JETPACK
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFJetpackThink @ 000963e8
//
// Read from binary. The jetpack entity is a leash: it dies when its owner
// dies, when it drifts more than 2048 units from them, when its fuel timer
// (fuser1) expires, or when iuser1 is set (which is how NeoTFJetpack cancels
// it). Clearing EntInfo.JetpackOn is what lets the player fire another one.
// ---------------------------------------------------------------------------
bool NeoTFJetpackThink(edict_t *pEntity)
{
	bool bDone;
	edict_t *pOwner;
	float flDist;

	bDone = false;
	pOwner = pEntity->v.owner;

	if(pEntity->v.iuser1)
	{
		bDone = true;
	}
	else if(!pOwner || !OFFSET(pOwner))
	{
		bDone = true;
	}
	else if(pOwner->free || pOwner->v.deadflag)
	{
		bDone = true;
	}
	else
	{
		flDist = (pEntity->v.origin - pOwner->v.origin).Length();
		if(flDist >= 2048 || pEntity->v.fuser1 < gpGlobals->time)
			bDone = true;
	}

	if(bDone)
	{
		EntInfo[ENTINDEX(pOwner)].JetpackOn = 0;
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.5;
	return 1;
}

//=============================================================================
// MEDIC -- MEDIKIT INFECTION SCANNER AND BIOCANNON INFECTION
//=============================================================================

// ---------------------------------------------------------------------------
// NTF_MedicHealScanner @ 00118180
//
// Read from binary. Held +attack with the medikit out draws a beam from the
// medic to every infected team mate, brightness falling off with distance, and
// prints a count. Rate limited by PlayerVar[].medscandelay and switched off
// entirely by PlayerVar[].medscanoff.
//
// RECONSTRUCTED: the "In range: %d" report is emitted from inside the player
// loop in the Hex-Rays output (it sits on the shared LABEL_14 fallthrough of
// the "slot is empty" test), which cannot be what the source said. It is
// hoisted out of the loop here.
// ---------------------------------------------------------------------------
void NTF_MedicHealScanner(edict_t *pEntity)
{
	int i;
	int iIndex;
	int iCount;
	bool bAny;
	float flDist;
	float flBright;
	edict_t *pPlayer;
	char szMsg[128];

	if(!NeoTFIsPlayer(pEntity))
		return;

	iIndex = ENTINDEX(pEntity);

	if(PlayerVar[iIndex - 1].medscanoff)
		return;

	if(EntInfo2[iIndex].CurWeapon != 3)	// 3 == medikit
		return;

	if(!(pEntity->v.button & IN_ATTACK))
		return;

	if(gpGlobals->time - EntTimes[iIndex].LastRadar <= PlayerVar[iIndex - 1].medscandelay)
		return;

	bAny = false;
	iCount = 0;

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer || !pPlayer->v.netname)
			continue;
		if(ENTINDEX(pPlayer) == iIndex)
			continue;

		if(pPlayer->v.team == pEntity->v.team && (NTF_IsInfected(pPlayer) || NeoTFHasMgInfection(pPlayer)))
		{
			flDist = (pPlayer->v.origin - pEntity->v.origin).Length();
			flBright = NTF_SetInputLimits((8192 - flDist) * 192 / 8192, 16, 255);

			MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pEntity);
				WRITE_BYTE(TE_BEAMENTS);
				WRITE_SHORT(ENTINDEX(pEntity));
				WRITE_SHORT(ENTINDEX(pPlayer));
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(1);				// start frame
				WRITE_BYTE(10);				// frame rate
				WRITE_BYTE(10);				// life
				WRITE_BYTE(12);				// line width
				WRITE_BYTE(0);				// noise amplitude
				WRITE_BYTE(128);			// r
				WRITE_BYTE(0);				// g
				WRITE_BYTE(0);				// b
				WRITE_BYTE((int)flBright);	// brightness
				WRITE_BYTE(2);				// scroll speed
			MESSAGE_END();

			bAny = true;
			iCount++;
		}
	}

	if(bAny)
	{
		sprintf(szMsg, "> In range: %d Infected Team mates.\n", iCount);
		NeoTFNoSpamTalkEntity(pEntity, szMsg);
	}

	EntTimes[iIndex].LastRadar = gpGlobals->time;
}


//=============================================================================
// SCOUT -- TELEPORT DISK AMMO READOUT
//=============================================================================

// ---------------------------------------------------------------------------
// NTF_UpdateTeleAmmo @ 00098ab0
//
// Read from binary. "Disks" counts the two disks the scout may have out, plus
// one if they already have a live "ntf_teleporter" placed; "Jumps left" counts
// down from ntf_disk_charges.
//
// The float argument is the status-bar hold time; when the status bar feature
// is off the readout is only printed as chat text if it is exactly 0, i.e. for
// an explicit query rather than a periodic refresh.
// ---------------------------------------------------------------------------
void NTF_UpdateTeleAmmo(edict_t *pEntity, float flHoldTime)
{
	int iIndex;
	int iCharges;
	int iJumps;
	int iDisks;
	edict_t *pTele;
	char szMsg[128];

	iIndex = ENTINDEX(pEntity);
	iCharges = (int)NTF_SetCvarLimits("ntf_disk_charges", 1, 50);

	iJumps = iCharges - EntInfo[iIndex].UsedTeleCharges;
	iDisks = 2 - EntInfo[iIndex].UsedTeleDisks;

	pTele = UTIL_GetEntityByOwner(pEntity, 0, "ntf_teleporter");
	if(pTele && !pTele->v.deadflag)
		iDisks++;

	if(Features & FEAT_STATUSBAR)
	{
		sprintf(szMsg, "Tele Inventory: Disks: %d, Jumps left: %d\n", iDisks, iJumps);
		NeoTFSendStatusBarText(pEntity, szMsg, (int)flHoldTime, 1);
	}
	else if(flHoldTime == 0)
	{
		sprintf(szMsg, "> Tele Inventory: Disks: %d, Jumps left: %d\n", iDisks, iJumps);
		NeoTFTalkEntity(pEntity, szMsg);
	}
}

// ---------------------------------------------------------------------------
// NeoTFTeleporterDeploy @ 0009742c
//
// Three command paths in one function. Read from pseudocode; all four rejection
// messages were recovered from the raw disassembly (they share a single tail
// call to NeoTFNoSpamTalkEntity at 097a4c, so Hex-Rays drops every argument),
// and every float branch was taken from the mask/cmp shape.
//
//   "buildspecial" / "teleporter"  place a disk, or forward to "tele;" if one
//                                  is already down and charges remain
//   "detspecial"                   flag the disk so its think tears it down
//   "tele" / "warpjump"            warp to the disk
//
// The warp is where the interesting behaviour is: it breaks a cryogen freeze
// (UTIL_KillEntityByOwner mode 2 matches ntf_freezethrower on euser2 == the
// warping player), it can malfunction based on the disk's remaining health,
// and it telefrags the nearest visible enemy within 127 units.
// ---------------------------------------------------------------------------
void NeoTFTeleporterDeploy(edict_t *pEntity)
{
	int iCharges;
	int iIndex;
	int iLeft;
	int iZOfs;
	bool bBlocked;
	float flDist;
	float flBest;
	float flHealthPct;
	edict_t *pDisk;
	edict_t *pBoom;
	CBaseEntity *pCEntity;
	CBaseEntity *pCDisk;
	CBaseEntity *pCBest;
	TraceResult tr;

	iCharges = (int)NTF_SetCvarLimits("ntf_disk_charges", 1, 50);
	iIndex = ENTINDEX(pEntity);

	// =========================================================================
	// BUILD
	// =========================================================================
	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "teleporter"))
	   && !pEntity->v.deadflag)
	{
		if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_teleporter"))
		{
			// a disk is already down -- the same key warps to it
			if(EntInfo[iIndex].UsedTeleCharges < (int)CVAR_GET_FLOAT("ntf_disk_charges"))
				NeoTFExecClientCommand(pEntity, "tele;");
			return;
		}

		if(EntInfo[iIndex].UsedTeleDisks > 1)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You have no more Teleport Disks left.\n");
			return;
		}
		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...cancelling Build.\n");
			return;
		}
		if(NeoTFNoBuild(pEntity) || (pEntity->v.flags & FL_DUCKING))
			return;

		bBlocked = false;
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_teleporter"))
		{
			if((pCEntity->pev->origin - pEntity->v.origin).Length() < 72)
				bBlocked = true;
		}
		if(bBlocked)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Another Disk in Range...cancelling Build.\n");
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_teledisk");

		pDisk = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pDisk);
		pDisk->v.origin = pEntity->v.origin - Vector(0, 0, 36);
		pDisk->v.angles = Vector(0, pEntity->v.v_angle.y + 180, 0);
		if(pDisk->v.angles.y >= 360)
			pDisk->v.angles.y -= 360;	// see the note on NeoTFShadowRing
		pDisk->v.velocity = g_vecZero;
		pDisk->v.max_health = 1000000;
		pDisk->v.health = 1000000;
		pDisk->v.takedamage = DAMAGE_YES;
		pDisk->v.euser1 = pEntity;
		pDisk->v.owner = pEntity;
		pDisk->v.deadflag = 0;
		pDisk->v.iuser2 = 4;			// think counter, fires the ring at once
		pDisk->v.iuser3 = 0;			// set by "detspecial" to skip the loss log
		pDisk->v.movetype = MOVETYPE_NOCLIP;
		pDisk->v.solid = SOLID_SLIDEBOX;
		pDisk->v.team = pEntity->v.team;
		SET_MODEL(pDisk, "models/emp_grenade.mdl");
		NEOFLAG(pDisk, 5);
		UTIL_SetSize(VARS(pDisk), Vector(-1, -1, 0), Vector(1, 1, 1));
		pDisk->v.classname = MAKE_STRING("ntf_teleporter");
		EMIT_SOUND_DYN2(pDisk, CHAN_ITEM, "weapons/mine_deploy.wav", 1.0, 0.8, 0, 100);
		pDisk->v.renderamt = 36;
		pDisk->v.rendermode = kRenderNormal;
		pDisk->v.renderfx = 19;

		switch(pEntity->v.team)
		{
			case 1:  pDisk->v.rendercolor = Vector(0, 0, 255);     break;
			case 2:  pDisk->v.rendercolor = Vector(255, 0, 0);     break;
			case 3:  pDisk->v.rendercolor = Vector(255, 255, 0);   break;
			case 4:  pDisk->v.rendercolor = Vector(0, 255, 0);     break;
			default: pDisk->v.rendercolor = Vector(255, 255, 255); break;
		}

		EntInfo[iIndex].UsedTeleDisks++;
		EntInfo[iIndex].UsedTeleCharges = 0;
		pDisk->v.nextthink = gpGlobals->time + 0.25;
		pDisk->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pDisk, "team_no", UTIL_dtos1(pEntity->v.team));
		NTF_UpdateTeleAmmo(pEntity, 0);
	}

	// =========================================================================
	// DETONATE
	// =========================================================================
	if(FStrEq(Cmd_Argv(0), "detspecial"))
	{
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_teleporter"))
		{
			if(pCEntity->pev->euser1 == pEntity)
			{
				NeoTFLogCommand(pEntity, "ntf_destroyed_teledisk");
				pCEntity->pev->iuser3 = 1;
			}
		}
		return;
	}

	// =========================================================================
	// WARP
	// =========================================================================
	if(!FStrEq(Cmd_Argv(0), "tele") && !FStrEq(Cmd_Argv(0), "warpjump"))
		return;
	if(pEntity->v.deadflag)
		return;
	if(EntInfo[iIndex].UsedTeleCharges >= iCharges)
		return;

	iZOfs = 36;

	pCDisk = NULL;
	while(pCDisk = UTIL_FindEntityByClassname(pCDisk, "ntf_teleporter"))
	{
		if(pCDisk->pev->euser1 != pEntity)
			continue;

		// standing on top of your own disk does nothing
		if((pCDisk->pev->origin - pEntity->v.origin).Length() < 128)
			return;

		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Naughty! Naughty! No Teleportee while carrying flags/keys.\n");
			return;
		}

		EntInfo[iIndex].UsedTeleCharges++;
		iLeft = iCharges - EntInfo[iIndex].UsedTeleCharges;
		NTF_UpdateTeleAmmo(pEntity, 0);

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
		MESSAGE_END();

		pEntity->v.origin.x = pCDisk->pev->origin.x;
		pEntity->v.origin.y = pCDisk->pev->origin.y;
		pEntity->v.origin.z = pCDisk->pev->origin.z + 36;

		// warping out of a cryogen freeze breaks it (mode 2 == match euser2)
		UTIL_KillEntityByOwner(pEntity, 2, "ntf_freezethrower");

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity);
			WRITE_BYTE((int)pEntity->v.armorvalue);
			WRITE_BYTE((int)pEntity->v.health);
			WRITE_LONG(DMG_SHOCK);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.x);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.y);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.z);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
		MESSAGE_END();

		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart2.wav", 1.0, 0.8, 0, 100);

		if(iLeft <= 0)
			NeoTFExecClientCommand(pEntity, "detspecial;");

		// --- malfunction, scaled by how battered the disk is ------------------
		if((int)CVAR_GET_FLOAT("ntf_disk_malfunction"))
		{
			flHealthPct = 100 - ((1000000.0 - pCDisk->pev->health) / -300 * -100);

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity);
				if(flHealthPct < 20)
					WRITE_BYTE(1);
				else
					WRITE_BYTE(0);
				WRITE_STRING("dmg_shock");
				WRITE_BYTE(255);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			if(flHealthPct < 20)
			{
				if(pEntity->v.armorvalue > 0)
					pEntity->v.armorvalue = 0;
				if(pEntity->v.health > 1.0)
					pEntity->v.health = 1.0;

				pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
				m_DispatchSpawn(pBoom);
				pBoom->v.origin = pEntity->v.origin + Vector(0, 0, 36);
				pBoom->v.velocity = g_vecZero;
				pBoom->v.dmg = 10;
				pBoom->v.owner = pEntity;
				pBoom->v.effects |= EF_NODRAW;
				pBoom->v.solid = SOLID_NOT;
				pBoom->v.nextthink = gpGlobals->time;
				pBoom->v.classname = MAKE_STRING("ntf_teleport_malfunction");
			}
		}

		// --- telefrag whatever you landed on ---------------------------------
		if((int)CVAR_GET_FLOAT("ntf_disk_telefrag"))
		{
			pCBest = NULL;
			flBest = 8192;
			pCEntity = NULL;
			while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "player"))
			{
				bBlocked = false;
				UTIL_MakeVectors(pEntity->v.v_angle);
				UTIL_TraceLine(pEntity->v.origin + Vector(0, 0, 48), pCEntity->pev->origin,
				               dont_ignore_monsters, pEntity, &tr);
				if(tr.pHit == pCEntity->pev->pContainingEntity)
				{
					flDist = (pCEntity->pev->origin - pEntity->v.origin).Length();
					if(flBest > flDist && pEntity->v.team != pCEntity->pev->team)
						bBlocked = ((TeamAlly[pEntity->v.team - 1] >> (pCEntity->pev->team - 1)) ^ 1) & 1;
				}
				if(bBlocked)
				{
					flBest = (pCEntity->pev->origin - pEntity->v.origin).Length();
					pCBest = pCEntity;
				}
			}

			if(pCBest && flBest <= 127)
			{
				edict_t *pFragged = pCBest->pev->pContainingEntity;

				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pFragged);
					WRITE_BYTE(1);
					WRITE_STRING("dmg_shock");
					WRITE_BYTE(255);
					WRITE_BYTE(128);
					WRITE_BYTE(0);
				MESSAGE_END();

				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pFragged);
					WRITE_BYTE((int)pEntity->v.armorvalue);
					WRITE_BYTE((int)pEntity->v.health);
					WRITE_LONG(DMG_SHOCK);
					WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.x);
					WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.y);
					WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.z);
				MESSAGE_END();

				if(pCBest->pev->armorvalue > 0)
					pCBest->pev->armorvalue = 0;
				if(pCBest->pev->health > 1.0)
					pCBest->pev->health = 1.0;

				pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
				m_DispatchSpawn(pBoom);

				if(pCBest->pev->flags & FL_DUCKING)
					iZOfs = 0;
				else if(NeoTFIsFeignedSpy(pFragged))
					iZOfs = -32;

				pBoom->v.origin = pCBest->pev->origin + Vector(0, 0, iZOfs);
				pBoom->v.velocity = g_vecZero;
				pBoom->v.dmg = 10;
				pBoom->v.owner = pEntity;
				pBoom->v.effects |= EF_NODRAW;
				pBoom->v.solid = SOLID_NOT;
				pBoom->v.nextthink = gpGlobals->time;
				pBoom->v.classname = MAKE_STRING("ntf_telefrag");

				MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
					WRITE_BYTE(TE_LAVASPLASH);
					WRITE_COORD(pCBest->pev->origin.x);
					WRITE_COORD(pCBest->pev->origin.y);
					WRITE_COORD(pCBest->pev->origin.z);
				MESSAGE_END();
			}
		}

		NeoTFLogCommand(pEntity, "ntf_used_teledisk");
		return;
	}
}

// ---------------------------------------------------------------------------
// NeoTFTeleporterThink @ 00098628
//
// Read from pseudocode, with every condition-code branch re-checked against the
// raw disassembly using the `and ah,0x45 / cmp ah,N` rule.
//
// A placed disk has 300 HP of headroom below the 1000000 marker (the death test
// is <= 999700 and the malfunction FX scales damage over exactly that range).
// iuser2 counts thinks 0..4 so the sparkle fires every fifth one; the ring goes
// red once the disk is under 20% of that headroom.
//
// NOTE the `(sw & 0x44) == 0x40` test masks C2|C3 only, so it is an EQUALITY
// test, not a magnitude one -- the counter is compared against 4 exactly.
// ---------------------------------------------------------------------------
bool NeoTFTeleporterThink(edict_t *pEntity)
{
	edict_t *pOwner;
	edict_t *pBoom;
	bool bGone;
	float flHealthPct;
	float flHold;

	if(pEntity->v.iuser2 != 4)
	{
		pEntity->v.iuser2++;
	}
	else
	{
		if((int)CVAR_GET_FLOAT("ntf_disk_malfunction"))
		{
			// (1000000 - health) / -300 * -100 is the damage taken as a
			// percentage of the disk's 300 HP; kept in that form because that
			// is literally the pair of divides the binary does.
			flHealthPct = 100 - ((1000000.0 - pEntity->v.health) / -300 * -100);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMTORUS);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 128);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(0);		// start frame
				WRITE_BYTE(0);		// frame rate
				WRITE_BYTE(8);		// life
				WRITE_BYTE(2);		// width
				WRITE_BYTE(0);		// noise
				if(flHealthPct < 20)
				{
					WRITE_BYTE(255);
					WRITE_BYTE(0);
					WRITE_BYTE(0);
					WRITE_BYTE(128);
				}
				else
				{
					WRITE_BYTE(255);
					WRITE_BYTE(255);
					WRITE_BYTE(255);
					WRITE_BYTE(30);
				}
				WRITE_BYTE(0);		// speed
			MESSAGE_END();
		}
		pEntity->v.iuser2 = 0;
	}

	pOwner = pEntity->v.euser1;

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone
	   || pOwner->free
	   || pEntity->v.iuser3
	   || pOwner->v.deadflag
	   || pEntity->v.health <= 999700
	   || pEntity->v.team != pOwner->v.team
	   || pOwner->v.playerclass != CLASS_SCOUT)
	{
		if(!bGone && !pOwner->free)
		{
			pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBoom);
			pBoom->v.origin = pEntity->v.origin;
			pBoom->v.velocity = g_vecZero;
			pBoom->v.dmg = -5;		// negative: the pop is cosmetic only
			pBoom->v.owner = pOwner;
			pBoom->v.effects |= EF_NODRAW;
			pBoom->v.nextthink = gpGlobals->time;
			pBoom->v.classname = MAKE_STRING("ntf_teleport_malfunction");

			// iuser3 is set when the owner detonated it deliberately, so only
			// an involuntary loss gets logged.
			if(!pEntity->v.iuser3)
				NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_teledisk", pOwner);
			NeoTFTalkEntity(pOwner, "> Your Teleport Disk was destroyed.\n");

			flHold = 1.0;
			if(2 - EntInfo[ENTINDEX(pOwner)].UsedTeleDisks > 0)
			{
				flHold = 0.0;
				EntInfo[ENTINDEX(pOwner)].UsedTeleCharges = 0;
			}
			pEntity->v.deadflag = 1;
			NTF_UpdateTeleAmmo(pOwner, flHold);
		}
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.25;
	return 1;
}

//=============================================================================
// SOLDIER -- SAM LAUNCHER ACTIVATION / DISMANTLE
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFUpgradeSAM @ 000b45f0
//
// Read from binary. A SAM launcher is built inert; a friendly player (IFF 1 or
// 2) +uses it to bring it online, an enemy (IFF 3) +uses it to dismantle it.
// Either way the separate "ntf_samlauncher_gun" model entity keyed on
// pev->euser1 == the launcher is made visible again on activation.
// ---------------------------------------------------------------------------
void NeoTFUpgradeSAM(edict_t *pEntity, edict_t *pSAM)
{
	int iIFF;
	bool bActivated;
	CBaseEntity *pCGun;

	iIFF = NeoTFGetIFF(pEntity, pSAM->v.euser1);
	if(!iIFF)
		return;

	bActivated = false;

	if(iIFF == 1 || iIFF == 2)
	{
		pSAM->v.fuser1 = gpGlobals->time;
		pSAM->v.iuser2 = 1;
		pSAM->v.nextthink = gpGlobals->time;
		pSAM->v.renderamt = 255;
		pSAM->v.rendermode = kRenderNormal;
		pSAM->v.renderfx = kRenderFxNone;
		pSAM->v.fuser3 = gpGlobals->time;
		NeoTFTalkEntity(pEntity, "> You activated this Surface-to-Air Missile launcher.\n");
		NeoTFTalkEntity(pSAM->v.euser1, "> Your Surface-to-Air Missile launcher was activated.\n");
		NeoTFLogTriggerCommand(pEntity, "Upgraded_inert_S.A.M.Launcher", pSAM->v.euser1);
		bActivated = true;
	}
	else if(iIFF == 3)
	{
		UTIL_SpeakSound(pSAM->v.origin, 512, 32, "turret/tu_spindown.wav");
		UTIL_ComputerGibs(pSAM->v.origin, 352, 3, 10);
		NeoTFTalkEntity(pEntity, "> You dismantled this inert enemy SAM launcher.\n");
		NeoTFTalkEntity(pSAM->v.euser1, "> Your inert Surface-to-Air Missile launcher\n");
		NeoTFTalkEntity(pSAM->v.euser1, ">  was dismantled by the enemy.\n");
		NeoTFLogTriggerCommand(pEntity, "Dismantled_inert_S.A.M.Launcher", pSAM->v.euser1);
		pSAM->v.renderamt = 0;
		pSAM->v.takedamage = DAMAGE_NO;
		pSAM->v.rendermode = kRenderTransAdd;
		pSAM->v.renderfx = kRenderFxNone;
		pSAM->v.solid = SOLID_NOT;
		pSAM->v.movetype = MOVETYPE_NONE;
		EntInfo2[ENTINDEX(pSAM->v.euser1)].UsedSAM = 0;
		pSAM->v.flags |= FL_KILLME;
	}

	if(bActivated)
	{
		UTIL_SpeakSound(pSAM->v.origin, 512, 32, "turret/tu_deploy.wav");
		pCGun = NULL;
		while(pCGun = UTIL_FindEntityByClassname(pCGun, "ntf_samlauncher_gun"))
		{
			if(pCGun->pev->euser1 == pSAM)
			{
				pCGun->pev->rendermode = kRenderNormal;
				pCGun->pev->renderfx = kRenderFxNone;
				pCGun->pev->renderamt = 255;
				return;
			}
		}
	}
}

//=============================================================================
// HWGUY -- AIR POD
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFAirPodTouch @ 000c4520
//
// Read from RAW DISASSEMBLY. The guard is the one condition I refused to guess
// from Hex-Rays on the first pass; the actual instruction sequence is
//
//     fldz
//     fcomp dword ptr [ebx + 0x2d8]     ; 0.0 vs pPod->v.fuser2
//     fnstsw ax
//     and   ah, 0x45
//     cmp   ah, 1
//     je    <exit>
//
// FCOMP sets C0 when ST(0) < the operand, and masking with 0x45 then testing
// for exactly 1 isolates "C0 alone", i.e. strictly-less-than. So the jump is
// taken when 0.0 < fuser2, and the body runs only when fuser2 <= 0.
//
// That reads oddly on its own -- fuser2 is set to now+1 at the end, so the pod
// would bounce once and never again -- but NeoTFAirPodThink @ 000c3800 clears
// fuser2 back to 0 once it expires, so this is a one-second bounce cooldown
// expressed as "the timer is armed while it is positive". Verified against
// that function before porting.
//
// Passing pev->velocity to UTIL_MakeVectors (which expects angles) is likewise
// what the binary does, and the result is never read; kept for fidelity.
// ---------------------------------------------------------------------------
void NeoTFAirPodTouch(edict_t *pPod, edict_t *pOther)
{
	edict_t *pOwner;

	if(pPod->v.fuser2 > 0)
		return;

	if(pOther->v.solid != SOLID_BSP && pOther->v.movetype != MOVETYPE_PUSHSTEP)
		return;

	pOwner = pPod->v.owner;
	pOwner->v.velocity = pOwner->v.velocity * -0.325;
	UTIL_MakeVectors(pOwner->v.velocity);
	pPod->v.fuser2 = gpGlobals->time + 1.0;

	if(pPod->v.solid)
		pPod->v.solid = SOLID_NOT;
}

//=============================================================================
// PYRO -- GASCAN
//=============================================================================

// ---------------------------------------------------------------------------
// NTF_PyroGascan @ 000d96a4
//
// Read from binary, and it really is empty: the shipped 1.9.0 body is eight
// bytes of prologue/epilogue with no code between them. The gascan is entirely
// driven by NTF_PyroGascanThink @ 000d96ac and NTF_PyroGascanTouch @ 000da494,
// which is presumably why the deploy entry point was gutted before release.
// ---------------------------------------------------------------------------
void NTF_PyroGascan(edict_t *pEntity)
{
}

//=============================================================================
// MEDIC -- ANTI-GRENADE SHIELD POD
//
// One build spawns two entities:
//
//   "ntf_shield"  the pod. MOVETYPE_TOSS, thrown forward out of the player,
//                 health 1000000, thinks on NeoTFAntiGrenShieldThink.
//   "ntf_agheal"  a MOVETYPE_NOCLIP healing aura pinned 24 units above the pod
//                 (euser1 = pod, euser2 = builder), thinks on
//                 NeoTFAntiGrenHealThink.
//
// The pod's own think fires homing "ntf_shield_missile" grenades that run
// NeoTFAGMThink, so the group is four functions.
//=============================================================================

// ---------------------------------------------------------------------------
// NeoTFAntiGrenShield @ 00092460
//
// Read from binary; every float comparison below was taken from the x87
// condition-code sequence in the listing, not from the decompile.
//
// Three command words reach this: "shield", "buildspecial" and "_special2".
// The SAME three words are tested a second time at 00092C25 for the "you
// already have one" refusal, and "detspecial" is tested at 00092CD0 for the
// teardown, so one function serves build, refuse and destroy.
//
// EntInfo[].UsedAntiGren is the shared counter. It is incremented at 00092B5D
// (build), zeroed at 00092D10 (detspecial) and decremented at 00093889 inside
// NeoTFAntiGrenShieldThink's teardown. NeoTFAGMThink @ 00093BCD zeroes it too,
// when a shield missile kills someone else's pod.
// ---------------------------------------------------------------------------
void NeoTFAntiGrenShield(edict_t *pEntity)
{
	edict_t *pPod;
	edict_t *pHeal;
	edict_t *pBoom;
	CBaseEntity *pCEntity;
	TraceResult tr;
	Vector vecSrc;
	Vector vecEnd;
	int iArmor;
	int iIndex;
	char szMsg[80];

	if(FStrEq(Cmd_Argv(0), "shield") || FStrEq(Cmd_Argv(0), "buildspecial")
	   || FStrEq(Cmd_Argv(0), "_special2"))
	{
		iIndex = ENTINDEX(pEntity);

		if(EntInfo[iIndex].UsedAntiGren <= 0 && !pEntity->v.deadflag)
		{
			if(NeoTFNoBuild(pEntity))
				return;

			UTIL_MakeVectors(pEntity->v.v_angle);

			// NOTE the probe is 32 units forward but FLAT: the z term of the
			// offset is a literal 0.0 at 00092565 (fldz), not v_forward.z * 32.
			vecSrc = pEntity->v.origin;
			vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 32,
			                         gpGlobals->v_forward.y * 32, 0);
			UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

			// 000925CA  fld tr.flFraction / fld1 / fucompp
			// 000925CE  and ah,44 / xor ah,40 / jnz  ==  "1.0 != flFraction"
			if(tr.flFraction != 1.0)
				return;

			iArmor = (int)NTF_SetCvarLimits("ntf_antigren_armor", 5, 100);

			// 00092629  fcomp pev->armorvalue with ST(0) = (float)iArmor
			// 00092631  and ah,45 / dec ah / cmp ah,40 / jnb  ==  ST(0) > mem
			if((float)iArmor > pEntity->v.armorvalue)
			{
				sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
				NeoTFNoSpamTalkEntity(pEntity, szMsg);
				return;
			}

			NeoTFLogCommand(pEntity, "ntf_built_antigren");
			NeoTFAdjustBuildVariables(pEntity);
			pEntity->v.armorvalue = pEntity->v.armorvalue - iArmor;

			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "debris/beamstart2.wav",
			                1.0, 0.8, 0, 100);

			// --- the pod ------------------------------------------------------
			pPod = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
			m_DispatchSpawn(pPod);
			pPod->v.origin = pEntity->v.origin;

			// angles is copied out of the BUILDER's v_angle, then pitch and roll
			// are thrown away again two instructions later (00092710/0009271A).
			pPod->v.angles.x = pEntity->v.v_angle.x;
			pPod->v.angles.y = pEntity->v.v_angle.y + 180;
			pPod->v.angles.z = pEntity->v.v_angle.z;
			pPod->v.angles.x = 0;
			pPod->v.angles.z = 0;

			// ORIGINAL BUG, reproduced: the >= 360 wrap writes angles.z (esi+0D8h
			// at 00092740), not angles.y. The pod is left with roll -360 instead
			// of a yaw folded back into range.
			if(pPod->v.angles.y >= 360)
				pPod->v.angles.z = -360;

			UTIL_MakeVectors(pEntity->v.v_angle);

			pPod->v.velocity = pEntity->v.velocity * 0.5
			                   + gpGlobals->v_forward * 256 + Vector(0, 0, 128);
			pPod->v.euser1 = pEntity;
			pPod->v.owner = pEntity;
			pPod->v.movetype = MOVETYPE_TOSS;
			pPod->v.solid = SOLID_BBOX;
			pPod->v.takedamage = DAMAGE_YES;
			pPod->v.max_health = 1000000;
			pPod->v.health = 1000000;
			pPod->v.team = pEntity->v.team;
			SET_MODEL(pPod, "models/w_hgun.mdl");
			NEOFLAG(pPod, 5);
			UTIL_SetSize(&pPod->v, Vector(-4, -32, 0), Vector(4, 20, 16));
			pPod->v.classname = MAKE_STRING("ntf_shield");
			pPod->v.nextthink = gpGlobals->time;

			// 0009294A -- stamped against the BUILDER, not the pod
			EntTimes[ENTINDEX(pEntity)].AntiGrenShield = gpGlobals->time + 120;

			pPod->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
			NeoTFSetEntKeyValue(pPod, "team_no", UTIL_dtos1(pEntity->v.team));

			// --- the healing aura ---------------------------------------------
			pHeal = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
			m_DispatchSpawn(pHeal);
			pHeal->v.origin = pPod->v.origin;

			// NOTE this second copy reads the POD's v_angle (esi+0F4h at
			// 000929D4), which nothing has ever written, so the aura always ends
			// up at angles (0, 180, 0). Preserved as written.
			pHeal->v.angles.x = pPod->v.v_angle.x;
			pHeal->v.angles.y = pPod->v.v_angle.y + 180;
			pHeal->v.angles.z = pPod->v.v_angle.z;
			pHeal->v.angles.x = 0;
			pHeal->v.angles.z = 0;
			if(pHeal->v.angles.y >= 360)
				pHeal->v.angles.z = -360;

			UTIL_MakeVectors(pEntity->v.v_angle);

			pHeal->v.euser1 = pPod;
			pHeal->v.takedamage = DAMAGE_NO;
			pHeal->v.euser2 = pPod->v.euser1;
			pHeal->v.owner = pPod;
			pHeal->v.movetype = MOVETYPE_NOCLIP;
			pHeal->v.solid = SOLID_NOT;
			pHeal->v.team = pEntity->v.team;
			SET_MODEL(pHeal, "models/p_medkit.mdl");
			NEOFLAG(pHeal, 1);
			pHeal->v.renderamt = 10;
			pHeal->v.rendermode = kRenderTransAdd;
			pHeal->v.renderfx = kRenderFxStrobeFaster;
			UTIL_SetSize(&pHeal->v, Vector(-8, -8, 0), Vector(8, 8, 16));
			pHeal->v.classname = MAKE_STRING("ntf_agheal");
			pHeal->v.nextthink = gpGlobals->time;

			EntInfo[ENTINDEX(pEntity)].UsedAntiGren++;

			MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
				WRITE_BYTE(TE_SPRITE);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 48);
				WRITE_SHORT(precached_models[18]);
				WRITE_BYTE(15);			// scale
				WRITE_BYTE(100);		// brightness
			MESSAGE_END();
			return;
		}
	}

	// --- "you already have one" -----------------------------------------------
	if(FStrEq(Cmd_Argv(0), "shield") || FStrEq(Cmd_Argv(0), "buildspecial")
	   || FStrEq(Cmd_Argv(0), "_special2"))
	{
		if(EntInfo[ENTINDEX(pEntity)].UsedAntiGren > 0 && !pEntity->v.deadflag)
		{
			NeoTFNoSpamTalkEntity(pEntity,
			                      "> You already have a anti-grenade shield pod.\n");
			return;
		}
	}

	// --- "detspecial" ---------------------------------------------------------
	if(!FStrEq(Cmd_Argv(0), "detspecial"))
		return;

	// The counter is cleared BEFORE the search loop (00092D10), so it goes to
	// zero even if the player owns no pod.
	EntInfo[ENTINDEX(pEntity)].UsedAntiGren = 0;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityByClassname(pCEntity, "ntf_shield"))
	{
		if(pCEntity->pev->euser1 != pEntity)
			continue;

		NeoTFLogCommand(pEntity, "ntf_destroyed_antigren");
		pCEntity->pev->flags |= FL_KILLME;

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pCEntity->pev->origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = 75;
		pBoom->v.owner = pEntity;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_shield_detonation");

		NeoTFTalkEntity(pEntity,
		                "> Your anti-grenade shield pod was destroyed.\n");
		UTIL_BloodDrips(pBoom->v.origin, g_vecZero, 195, 120);
	}
}

// ---------------------------------------------------------------------------
// NeoTFAntiGrenShieldThink @ 00092e48
//
// Read from binary. Sweeps a 784-unit sphere for incoming ordnance and answers
// each piece with one homing grenade, then runs the pod's own teardown.
//
// Which classnames count is split across three cvars, read fresh every pass at
// 00092F35 / 00092F5C / 00092F8E:
//
//   ntf_ag_destroys_ng       gates the four BUILDABLES (shield, teleporter,
//                            amm, amlauncher)
//   ntf_ag_destroys_missile  gates the four rockets
//   ntf_ag_destroys_misc     gates detpack / gl grenade / mirv bomblet / mines
//
// The eight hand grenades and the flashgren are UNCONDITIONAL -- no cvar can
// switch them off. That asymmetry is in the binary, not a transcription slip.
// ---------------------------------------------------------------------------
bool NeoTFAntiGrenShieldThink(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	edict_t *pOwner;
	edict_t *pMissile;
	edict_t *pBoom;
	edict_t *pTarget;
	TraceResult tr;
	const char *pszName;
	bool bNG;
	bool bMissile;
	bool bMisc;
	bool bGone;
	bool bHit;
	float flDist;

	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	   || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 10;

	pCEntity = NULL;
	while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 784))
	{
		if(!pCEntity->pev->owner || !OFFSET(pCEntity->pev->owner))
			continue;
		if(pCEntity->pev->pContainingEntity->free)
			continue;
		if(!pEntity->v.euser1 || !OFFSET(pEntity->v.euser1))
			continue;

		pTarget = pCEntity->pev->pContainingEntity;

		UTIL_TraceLine(pEntity->v.origin, pCEntity->pev->origin,
		               dont_ignore_monsters, pEntity, &tr);

		// each is fistp'd through a truncating control word (00092F3C etc.)
		// BEFORE the test, so a cvar of 0.5 counts as OFF. Keep the (int).
		bNG      = ((int)CVAR_GET_FLOAT("ntf_ag_destroys_ng") != 0);
		bMissile = ((int)CVAR_GET_FLOAT("ntf_ag_destroys_missile") != 0);
		bMisc    = ((int)CVAR_GET_FLOAT("ntf_ag_destroys_misc") != 0);

		pszName = STRING(pCEntity->pev->classname);

		bHit = FStrEq(pszName, "tf_weapon_concussiongrenade")
		    || FStrEq(pszName, "tf_weapon_gasgrenade")
		    || FStrEq(pszName, "tf_weapon_empgrenade")
		    || FStrEq(pszName, "tf_weapon_mirvgrenade")
		    || FStrEq(pszName, "tf_weapon_nailgrenade")
		    || FStrEq(pszName, "tf_weapon_napalmgrenade")
		    || FStrEq(pszName, "tf_weapon_caltrop")
		    || FStrEq(pszName, "ntf_flashgren")
		    || (FStrEq(pszName, "ntf_airstrike_missile") && bMissile)
		    || (FStrEq(pszName, "tf_ic_rocket") && bMissile)
		    || (FStrEq(pszName, "tf_rpg_rocket") && bMissile)
		    || (FStrEq(pszName, "ntf_laserrocket") && bMissile)
		    || (FStrEq(pszName, "detpack") && bMisc)
		    || (FStrEq(pszName, "tf_gl_grenade") && bMisc)
		    || (FStrEq(pszName, "tf_weapon_mirvbomblet") && bMisc)
		    || (FStrEq(pszName, "ntf_sensormine") && bMisc)
		    || (FStrEq(pszName, "ntf_mine") && bMisc)
		    || (FStrEq(pszName, "ntf_shield") && bNG)
		    || (FStrEq(pszName, "ntf_teleporter") && bNG)
		    || (FStrEq(pszName, "ntf_amm") && bNG)
		    || (FStrEq(pszName, "ntf_amlauncher") && bNG);

		if(!bHit)
			continue;

		// the OWNER's team decides, not the projectile's (00093338)
		if(pCEntity->pev->owner->v.team == pEntity->v.team)
			continue;
		if(!(((TeamAlly[pEntity->v.team - 1]
		       >> (pCEntity->pev->owner->v.team - 1)) ^ 1) & 1))
			continue;

		if(!FVisible(pEntity->v.origin, pTarget))
			continue;

		// 000933D0  fcomp 64.0 / and ah,45 / cmp ah,1 / jnz  ==  ST(0) < mem.
		// ST(0) is the distance from the TRACE ENDPOINT, not from the pod.
		flDist = (tr.vecEndPos - pCEntity->pev->origin).Length();
		if(!(flDist < 64))
			continue;

		// iuser1 is the "already answered" latch on the incoming round
		if(pCEntity->pev->iuser1)
			continue;
		pCEntity->pev->iuser1 = 1;

		EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "agrunt/ag_fire1.wav",
		                1.0, 0.8, 0, 100);

		pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pMissile);
		pMissile->v.origin = pEntity->v.origin + Vector(0, 0, 18);
		pMissile->v.owner = pEntity->v.euser1;
		pMissile->v.angles = Vector(90, 0, 0);
		pMissile->v.velocity = Vector(0, 0, 512);
		pMissile->v.gravity = 0.1;
		pMissile->v.euser1 = pTarget;
		pMissile->v.movetype = MOVETYPE_BOUNCEMISSILE;
		pMissile->v.classname = MAKE_STRING("ntf_shield_missile");
		pMissile->v.fuser1 = gpGlobals->time + 4;
		pMissile->v.nextthink = gpGlobals->time;
		pMissile->v.dmg = 75;

		// ORIGINAL BUG, reproduced: 00093580 is `and dword ptr [ebx+198h], 40h`
		// -- an AND, not an OR. A freshly spawned grenade has effects 0, so this
		// masks the field down to 0 and the intended EF_LIGHT flare never
		// appears. Written as the binary writes it.
		pMissile->v.effects &= EF_LIGHT;

		SET_MODEL(pMissile, "models/bomblet.mdl");

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y + 10);
			WRITE_COORD(pEntity->v.origin.z + 20);
			WRITE_SHORT(precached_models[18]);
			WRITE_BYTE(15);			// scale
			WRITE_BYTE(30);			// frame rate
			WRITE_BYTE(4);			// flags
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMCYLINDER);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + 392);
			WRITE_SHORT(precached_models[17]);
			WRITE_BYTE(0);			// start frame
			WRITE_BYTE(0);			// frame rate
			WRITE_BYTE(10);			// life
			WRITE_BYTE(30);			// width
			WRITE_BYTE(0);			// noise
			WRITE_BYTE(255);
			WRITE_BYTE(255);
			WRITE_BYTE(192);
			WRITE_BYTE(128);		// brightness
			WRITE_BYTE(0);			// speed
		MESSAGE_END();
	}

	// --- expiry ---------------------------------------------------------------
	// 000937F1  fld EntTimes[builder].AntiGrenShield / fcomp gpGlobals->time
	// 000937FB  and ah,45 / dec ah / cmp ah,40 / jnb skips  ==  store on <=
	if(EntTimes[ENTINDEX(pEntity->v.euser1)].AntiGrenShield <= gpGlobals->time)
		pEntity->v.health = -1;

	// --- teardown -------------------------------------------------------------
	pOwner = pEntity->v.euser1;
	bGone = (!pOwner || !OFFSET(pOwner));

	if(bGone
	   || pOwner->free
	   || pEntity->v.health <= 999700
	   || NeoTFClientDisconnected(pOwner)
	   || pEntity->v.team != pOwner->v.team
	   || pOwner->v.playerclass != CLASS_MEDIC)
	{
		if(EntInfo[ENTINDEX(pEntity->v.euser1)].UsedAntiGren > 0)
			EntInfo[ENTINDEX(pEntity->v.euser1)].UsedAntiGren--;

		pBoom = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBoom);
		pBoom->v.origin = pEntity->v.origin;
		pBoom->v.velocity = g_vecZero;
		pBoom->v.dmg = 75;
		pBoom->v.owner = pEntity->v.euser1;
		pBoom->v.effects |= EF_NODRAW;
		pBoom->v.nextthink = gpGlobals->time;
		pBoom->v.classname = MAKE_STRING("ntf_shield_detonation");

		UTIL_BloodDrips(pBoom->v.origin, g_vecZero, 195, 120);

		bGone = (!pEntity->v.euser1 || !OFFSET(pEntity->v.euser1));
		if(!bGone && !pEntity->v.euser1->free)
		{
			NeoTFLogTriggerCommand(pEntity->v.euser1, "ntf_destroyed_antigren",
			                       pEntity->v.euser1);
			NeoTFNoSpamTalkEntity(pEntity->v.euser1,
			                      "> Your anti-grenade shield pod was destroyed.\n");
		}

		pEntity->v.flags |= FL_KILLME;
	}

	// Once the pod has landed it stops belonging to anybody more than 72 units
	// away, which is what lets a teammate walk it out of the owner's way.
	if(pEntity->v.flags & FL_ONGROUND)
	{
		if((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() > 72)
			pEntity->v.owner = NULL;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.05;
	return true;
}

// ---------------------------------------------------------------------------
// NeoTFAGMThink @ 00093a94  ("anti-grenade missile")
//
// Read from binary. euser1 is the thing being chased, owner is the medic who
// built the pod. Within 32 units it decrements whichever build counter the
// victim belongs to, logs, and flags the victim FL_KILLME; otherwise it steers.
//
// The return value matters: NeoTFDispatchThink treats `true` as "handled", so
// the missile only stays under NeoTF control while gpGlobals->time is still
// inside fuser1. After that it returns false and TFC's own gl-grenade think
// takes it over and detonates it -- that is the missile's self-destruct.
// ---------------------------------------------------------------------------
bool NeoTFAGMThink(edict_t *pEntity)
{
	edict_t *pTarget;
	edict_t *pBuilder;
	const char *pszName;
	Vector vecDir;
	bool bGone;
	char szCmd[64];

	pTarget = pEntity->v.euser1;

	bGone = (!pEntity->v.owner || !OFFSET(pEntity->v.owner));
	if(bGone || pEntity->v.owner->free)
		return false;

	bGone = (!pTarget || !OFFSET(pTarget));
	if(bGone || pTarget->free)
		return false;

	// 00093B67  fcomp 32.0 / and ah,45 / cmp ah,1 / jnz  ==  ST(0) < mem
	if((pEntity->v.origin - pTarget->v.origin).Length() < 32)
	{
		pBuilder = pTarget->v.euser1;
		pszName = STRING(pTarget->v.classname);

		if(FStrEq(pszName, "ntf_shield"))
			EntInfo[ENTINDEX(pBuilder)].UsedAntiGren = 0;
		else if(FStrEq(pszName, "ntf_sensormine"))
			EntInfo[ENTINDEX(pBuilder)].UsedSensorMines--;
		else if(FStrEq(pszName, "ntf_mine"))
			EntInfo[ENTINDEX(pBuilder)].UsedLandMines--;
		else if(FStrEq(pszName, "ntf_teleporter"))
			EntInfo[ENTINDEX(pBuilder)].UsedTeleCharges = 0;
		else if(FStrEq(pszName, "ntf_amlauncher"))
			EntInfo[ENTINDEX(pBuilder)].UsedAntiMissile--;
		else
			pBuilder = pTarget->v.owner;	// anything else: blame the owner

		if(pBuilder)
		{
			// NOTE the binary sprintfs into a buffer Hex-Rays sizes at 4 bytes
			// (`char s[4]` at ebp-9Ch); it actually overlaps the float scratch
			// used by the OTHER arm of this if, which never runs in the same
			// pass. A properly sized buffer is used here rather than reproducing
			// the aliasing.
			szCmd[0] = 0;
			sprintf(szCmd, "ntf_antigren_destroyed_%s", pszName);
			NeoTFLogTriggerCommand(pEntity->v.owner, szCmd, pBuilder);
		}

		pTarget->v.flags |= FL_KILLME;
		return false;
	}

	vecDir = (pTarget->v.origin - pEntity->v.origin).Normalize();
	pEntity->v.velocity = pEntity->v.velocity * 0.2 + vecDir * 2500;

	if(pEntity->v.velocity.Length() > 2000)
		pEntity->v.velocity = pEntity->v.velocity.Normalize() * 2000;

	pEntity->v.nextthink = gpGlobals->time + 0.05;

	// 00093FCC  fcomp pev->fuser1 with ST(0) = gpGlobals->time
	// 00093FD4  and ah,45 / jz -> return 0   ==  ST(0) > mem
	return (gpGlobals->time <= pEntity->v.fuser1);
}

// ---------------------------------------------------------------------------
// NeoTFAntiGrenHealThink @ 00093ff0
//
// Read from binary. The "ntf_agheal" aura: it re-pins itself 24 units above the
// pod, then once a second cures one status effect per nearby friendly and tops
// their health up.
//
// The cure ladder is an if/else chain, so exactly ONE thing is cured per player
// per second, in this priority order:
//     1. biocannon plague     2. cryogen freeze     3. leg damage
//     4. burning              5. TFC infection
// and only if none of those fired does the plain max-heal run.
// ---------------------------------------------------------------------------
bool NeoTFAntiGrenHealThink(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	edict_t *pPod;
	edict_t *pOwner;
	edict_t *pVictim;
	infotfgoal_t itg;
	int iCured;
	bool bDidSomething;
	bool bUsedITG;
	bool bGone;
	char szMsg[256];

	bGone = (!pEntity->v.euser1 || !OFFSET(pEntity->v.euser1));
	if(bGone || pEntity->v.euser1->free)
		pEntity->v.flags |= FL_KILLME;

	// DIVERGENCE, deliberate: the binary falls straight through here and
	// dereferences euser1 unconditionally at 00094069, which is a null
	// dereference on the path it just flagged. Nothing can reach it in practice
	// (euser1 is written at spawn and never cleared), and reproducing a null
	// deref is not reproducing a bug, it is reproducing undefined behaviour.
	// FL_KILLME is already set, so bailing out here costs one frame of aura.
	if(bGone)
	{
		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return true;
	}

	pPod = pEntity->v.euser1;
	pOwner = pEntity->v.euser2;

	// 000940A0  fld dist / fld 24.0 / fcom st(1) / and ah,45 / cmp ah,1
	//           ==  ST(0) < ST(1)  ==  24.0 < dist
	if(24.0 < (pPod->v.origin - pEntity->v.origin).Length())
		pEntity->v.origin = pPod->v.origin + Vector(0, 0, 24);

	iCured = 0;
	bDidSomething = false;

	// 00094129  fld pev->fuser1 / fcomp gpGlobals->time / and ah,45 / cmp ah,1
	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		pCEntity = NULL;
		while(pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 256))
		{
			if(!FStrEq(STRING(pCEntity->pev->classname), "player"))
				continue;

			pVictim = pCEntity->pev->pContainingEntity;
			bUsedITG = false;

			if(!pCEntity->pev->team)
				continue;
			if(!pCEntity->pev->playerclass)
				continue;

			// 000941B9  dec eax / cmp eax,1 / ja  ==  IFF is 1 or 2
			if((unsigned int)(NeoTFGetIFF(pEntity, pVictim) - 1) > 1)
				continue;
			if(!FVisible(pEntity->v.origin, pVictim))
				continue;
			if(pCEntity->pev->deadflag)
				continue;

			iCured = 0;

			if(UTIL_FindEntityByOwner(pVictim, 2 /* euser2 match */,
			                          "ntf_biocannon_infection"))
			{
				bDidSomething = true;
				UTIL_KillEntityByOwner(pVictim, 2,
				                       "ntf_biocannon_infection");
				if(ENTINDEX(pVictim) != ENTINDEX(pOwner))
				{
					iCured = 1;
					NeoTFLogTriggerCommand(pOwner,
					                       "Medic_Antigren_Healed_BioCannon_Plague",
					                       pVictim);
					EntTimes[ENTINDEX(pVictim)].InfectImmune = gpGlobals->time + 4;
				}
			}
			else if(UTIL_FindEntityByOwner(pVictim, 2,
			                               "ntf_freezethrower"))
			{
				bDidSomething = true;
				UTIL_KillEntityByOwner(pVictim, 2,
				                       "ntf_freezethrower");
				if(ENTINDEX(pVictim) != ENTINDEX(pOwner))
				{
					iCured = 2;
					NeoTFLogTriggerCommand(pOwner,
					                       "Medic_Antigren_Healed_FreezeTBD",
					                       pVictim);
				}
			}
			else if(EntBool[ENTINDEX(pVictim)].AntiGrenHeal)
			{
				// LIVE BRANCH. EntBool[].AntiGrenHeal (+16) is the "is currently
				// caltropped / leg-damaged" flag: pfnWriteString SETS it to 1 at
				// 0011BD8D when TFC sends a StatusIcon message for "dmg_caltrop"
				// with LastIntArg == 1, and CLEARS it at 0011BDD5 when the icon
				// goes away. The three zero stores in NeoTFClientPutInServer
				// (00100D8D), NeoTFDispatchSpawn (00101A09) and
				// NeoTFClientDisConnect (00102BBE) are lifecycle resets, not the
				// only writers -- so this read at 00094372 does fire in the
				// shipped game and the leg-damage cure below is reachable.
				//
				// CAVEAT, the same one neotf.h already records for SnarkCamOn:
				// both pfnWriteString stores go through a base register (ebx,
				// loaded once at 0011BD63 / 0011BDAB), so they carry NO
				// relocation of their own. An addend scan over .rel.text
				// therefore sees only the three zero stores and mis-reports the
				// field as write-only. Relocation scans find candidate writers;
				// they never prove a writer's absence. Do not re-derive "dead"
				// from one.
				//
				// The field name is a misnomer -- it means "is caltropped", not
				// "has been healed" -- but neotf.h is shared, so it stays.
				NTF_Init_ITG(&itg);
				itg.wait = 5;
				itg.health = 10;
				itg.goal_activation = 0;
				itg.goal_effects = 1;
				itg.goal_result = 0;
				NTF_SetUseITG(pVictim, itg, true);
				bUsedITG = true;
				bDidSomething = true;
				if(ENTINDEX(pVictim) != ENTINDEX(pOwner))
				{
					iCured = 8;
					NeoTFLogTriggerCommand(pOwner, "Medic_Antigren_Healed_LegDmg",
					                       pVictim);
				}
			}
			// 00094463  fld 0.0 / fcomp EntTimes[..]+132 / and ah,45 / cmp ah,1
			//           ==  0.0 < burn timer
			else if(0.0 < EntTimes[ENTINDEX(pVictim)].NextHeal)
			{
				bDidSomething = true;
				pCEntity->pev->waterlevel = 3;		// the classic "put it out"
				EntTimes[ENTINDEX(pVictim)].NextHeal = 0;
				if(ENTINDEX(pVictim) != ENTINDEX(pOwner))
				{
					iCured = 4;
					NeoTFLogTriggerCommand(pOwner, "Medic_Antigren_Healed_Flames",
					                       pVictim);
				}
			}
			else if(NTF_IsInfected(pVictim) && !NeoTFIsInvulnerable(pVictim))
			{
				NTF_Init_ITG(&itg);
				itg.wait = 5;
				itg.invincible_finished = 3;
				itg.goal_activation = 0;
				itg.goal_effects = 1;
				itg.goal_result = 0;
				NTF_SetUseITG(pVictim, itg, true);
				bUsedITG = true;
				bDidSomething = true;
				if(ENTINDEX(pVictim) != ENTINDEX(pOwner))
				{
					iCured = 16;
					NeoTFLogTriggerCommand(pOwner,
					                       "Medic_Antigren_Healed_TFC_Infection",
					                       pVictim);
				}
			}

			// 00094603  fcomp pev->health with ST(0) = pev->max_health
			// 0009460B  and ah,45 / jnz skips  ==  max_health > health
			if(!bUsedITG && pCEntity->pev->max_health > pCEntity->pev->health)
			{
				bDidSomething = true;
				NTF_PlayerMaxHeal(pVictim, 10);
			}

			if(iCured & 8)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "%s's AG Pod cured %s's Leg Damage.\n",
				        STRING(pOwner->v.netname), STRING(pCEntity->pev->netname));
				UTIL_HudPrintAll(1, szMsg, pOwner->v.team, true);
			}
			if(iCured & 1)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "%s's AG Pod cured %s's Plague infection.\n",
				        STRING(pOwner->v.netname), STRING(pCEntity->pev->netname));
				UTIL_HudPrintAll(1, szMsg, pOwner->v.team, true);
			}
			if(iCured & 2)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "%s's AG Pod cured %s's Cryogen Freeze.\n",
				        STRING(pOwner->v.netname), STRING(pCEntity->pev->netname));
				UTIL_HudPrintAll(1, szMsg, pOwner->v.team, true);
			}
			if(iCured & 4)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "%s's AG Pod put out %s's fire.\n",
				        STRING(pOwner->v.netname), STRING(pCEntity->pev->netname));
				UTIL_HudPrintAll(1, szMsg, pOwner->v.team, true);
			}
			if(iCured & 16)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "%s's AG Pod cured %s's infection.\n",
				        STRING(pOwner->v.netname), STRING(pCEntity->pev->netname));
				UTIL_HudPrintAll(1, szMsg, pOwner->v.team, true);
			}
		}

		// NOTE iCured survives the loop, so the frag is awarded on whatever the
		// LAST player in the sphere happened to get cured of -- 0x13 is plague,
		// cryogen or TFC infection.
		if(iCured & 0x13)
			pOwner->v.frags = pOwner->v.frags + 1;

		if(bDidSomething)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/medshot4.wav",
			                1.0, 0.8, 0, 100);
			pEntity->v.renderamt = 255;
			pEntity->v.avelocity = Vector(0, 180, 0);
			pEntity->v.effects &= ~EF_NODRAW;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMTORUS);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 256);
				WRITE_SHORT(precached_models[0]);
				WRITE_BYTE(0);			// start frame
				WRITE_BYTE(0);			// frame rate
				WRITE_BYTE(5);			// life
				WRITE_BYTE(4);			// width
				WRITE_BYTE(0);			// noise
				WRITE_BYTE(0);
				WRITE_BYTE(20);
				WRITE_BYTE(255);
				WRITE_BYTE(255);		// brightness
				WRITE_BYTE(0);			// speed
			MESSAGE_END();
		}
		else
		{
			pEntity->v.avelocity = g_vecZero;
			pEntity->v.renderamt = 0;
			pEntity->v.effects |= EF_NODRAW;
		}

		pEntity->v.fuser1 = gpGlobals->time + 1;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return true;
}
