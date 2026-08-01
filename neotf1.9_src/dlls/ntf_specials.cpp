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
// NeoTFFlashThink @ 001057b0
//
// 1.9 body. REPLACES the 1.1 body from neotf.cpp. The deadline now comes from
// EntTimes[grenade].FlashDetonateTime; on detonation 1.9 additionally draws a
// TE_BEAMCYLINDER shockwave to each affected client and a TE_SPRITE flash at
// the grenade, and logs the hit.
// ---------------------------------------------------------------------------
void NeoTFFlashThink(edict_t *pEntity)
{
	CBaseEntity *pCEntity;
	edict_t *pVictim;
	int i;

	if(gpGlobals->time >= EntTimes[ENTINDEX(pEntity)].FlashDetonateTime)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart15.wav", 1.0, 0.8, 0, 100);

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pCEntity = UTIL_PlayerByIndex(i);
			if(pCEntity == NULL)
				continue;

			pVictim = pCEntity->pev->pContainingEntity;

			if(FVisible(pEntity->v.origin, pVictim)
			   && ((pEntity->v.origin - pCEntity->pev->origin).Length() < FLASHGREN_RANGE)
			   && ((ENTINDEX(pVictim) == ENTINDEX(pEntity->v.owner))
			       || (pCEntity->pev->team != pEntity->v.owner->v.team
			           && !(TeamAlly[pEntity->v.owner->v.team - 1] & (1 << pCEntity->pev->team)))
			       || CVAR_GET_FLOAT("ntf_flashgren_hurt_team")))
			{
				MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pVictim);
					WRITE_BYTE(TE_BEAMCYLINDER);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z + FLASHGREN_RANGE);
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

				// always fade fully to white -- 1.1 already commented that the
				// distance-scaled alpha "wasn't powerful enough"
				pCEntity->ScreenFade(Vector(255, 255, 255), 255, 5, 3, FFADE_IN);

				if(ENTINDEX(pVictim) == ENTINDEX(pEntity->v.owner))
					NeoTFLogCommand(pEntity->v.owner, "ntf_flashgren_against_self");
				else
					NeoTFLogTriggerCommand(pEntity->v.owner, "ntf_flashgren", pVictim);
			}
		}

		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pEntity->v.origin);
			WRITE_BYTE(TE_SPRITE);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_SHORT(precached_models[0]);
			WRITE_BYTE(3);				// scale
			WRITE_BYTE(255);			// brightness
		MESSAGE_END();

		pEntity->v.flags |= FL_KILLME;
	}
	else
	{
		if(pEntity->v.flags & FL_ONGROUND)
			pEntity->v.velocity = pEntity->v.velocity * 0.5;
		if(pEntity->v.waterlevel)
			pEntity->v.velocity = pEntity->v.velocity * 0.5;
	}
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
// comparisons there, so the literal decompile is self-contradictory. The
// constants (15 / 2.5 / 2.0) and both wav names are read, the nesting is not.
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

	NTF_SetCvarLimits("ntf_shadowring_time", 15, 25);

	pOwner = pEntity->v.euser1;
	flRemaining = EntTimes[ENTINDEX(pOwner)].ShadowRingEnd - gpGlobals->time;

	if(flRemaining < 15 && flRemaining >= 2.5)
	{
		// Steady "you are invisible" hum, rate limited by fuser1 below.
		if(pEntity->v.fuser1 < gpGlobals->time)
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "items/inv1.wav", 1.0, 0.8, 0, 100);
	}
	else if(flRemaining < 2.5 && flRemaining >= 2.0)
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
// Read from pseudocode; all four messages recovered from the raw disassembly.
// Sticks a mine to whatever world surface the player is looking at within 96
// units, oriented to the surface normal. Refuses on anything that is not
// "worldspawn", inside a respawn, or within 20 units of another mine.
// ---------------------------------------------------------------------------
void NTF_StickyLandMineDeploy(edict_t *pEntity)
{
	int iMax;
	int iArmor;
	int iIndex;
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
		}
	}

	if(!bPlaced)
		NeoTFNoSpamTalkEntity(pEntity, "> Error: Can't place Sticky Mines here!\n");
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

// ---------------------------------------------------------------------------
// NeoTFBioCannonInfect @ 000d6ae8
//
// Read from binary. Attaches an "ntf_biocannon_infection" marker to the victim,
// makes them say the HEV blood-toxins sentence, hangs a skull trail on them and
// raises the dmg_poison status icon.
//
// InfectImmune (EntTimes + 184) gates re-infection; it is cleared to 0 on a
// successful infection, so whoever grants immunity (NeoTFMedicHeal) is the only
// thing that ever raises it.
// ---------------------------------------------------------------------------
void NeoTFBioCannonInfect(edict_t *pOwner, edict_t *pVictim)
{
	edict_t *pInfect;
	int iVictim;

	if(!IsAlive(pVictim) && !(pVictim->v.health > 0 && NeoTFIsFeignedSpy(pVictim)))
		return;

	iVictim = ENTINDEX(pVictim);

	if(EntTimes[iVictim].InfectImmune >= gpGlobals->time)
		return;

	pInfect = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	DispatchSpawn(pInfect);
	pInfect->v.origin = pVictim->v.origin + Vector(0, 0, 40);
	pInfect->v.angles = Vector(0, pOwner->v.v_angle.y + 180, 0);
	if(pInfect->v.angles.y >= 360)
		pInfect->v.angles.y -= 360;	// see the note on NeoTFShadowRing
	pInfect->v.velocity = g_vecZero;
	pInfect->v.takedamage = DAMAGE_NO;
	pInfect->v.health = 1000000;
	pInfect->v.owner = pOwner;
	pInfect->v.euser1 = pOwner;
	pInfect->v.euser2 = pVictim;
	pInfect->v.iuser2 = 12;
	pInfect->v.movetype = MOVETYPE_NOCLIP;
	pInfect->v.solid = SOLID_NOT;
	pInfect->v.team = pOwner->v.team;
	pInfect->v.effects &= EF_LIGHT;	// yes, AND -- read from the binary
	pInfect->v.classname = MAKE_STRING("ntf_biocannon_infection");
	NEOFLAG(pInfect, 21);
	pInfect->v.nextthink = gpGlobals->time + 1.0;

	NeoTFExecClientCommand(pVictim, "speak fvox/_period._period._period.blood_toxins.seek_medic;");
	NeoTFAddSkullTrail(pVictim);

	EntTimes[iVictim].InfectImmune = 0;

	if(EntTimes[iVictim].InfectionEnd == 0)
	{
		EntTimes[iVictim].InfectionEnd = gpGlobals->time + 4.0;
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pVictim);
			WRITE_BYTE(1);
			WRITE_STRING("dmg_poison");
			WRITE_BYTE(255);
			WRITE_BYTE(0);
			WRITE_BYTE(255);
		MESSAGE_END();
	}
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
