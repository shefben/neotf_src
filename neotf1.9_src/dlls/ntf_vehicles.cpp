// ===========================================================================
// ntf_vehicles.cpp -- NeoTF 1.9.0 vehicle / transport / turret code.
//
// Recovered from NeoTF_i486.so (the unstripped Linux build).  The eight
// functions here are the banshee (apache) gunship, the ntf_view_ent camera
// that rides it, the TransBeacon osprey drop, the laser-target designator,
// the nail-reflect helper, the animation-test turret and the league cvar
// lock-down table.
//
// Conventions (identical to ntf_think.cpp):
//   * every `edict + N` in the pseudocode is `pev + (N - 128)`, so e.g.
//     edict+788 == pev->euser1, edict+536 == pev->owner, edict+549 is the
//     second byte of pev->flags (FL_ONGROUND), edict+551 the fourth
//     (FL_KILLME).
//   * float comparison polarity was taken from the x87 status-word mask in
//     the disassembly, NOT from Hex-Rays' rendering.  The VA of the mask
//     site is quoted wherever the operator is not obvious.
//   * per-entity state array fields are named against the structs in neotf.h.
//
// RETURN TYPES: g++ 2.x does not mangle the return type, so it had to be read
// out of the epilogue.  NTF_AnimTestDeploy and NTF_DeployBanshee never set eax
// deliberately and are void.  The four *Think handlers and NTF_ReflectNail all
// set `al` on at least one path, so they are NOT void; they follow the tree's
// existing think-handler convention (`int`, exactly as ntf_think.cpp declares
// NTF_AnimTestThink even though that one is also byte-sized in the binary).
// NTF_ReflectNail returns a real 0/1 and is declared bool.
// ===========================================================================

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
#include "ntf_anim.h"
#include "ntf_monsters.h"
#include "ntf_multigun.h"
#include "ntf_specials.h"
#include "ntf_trails.h"

// ---------------------------------------------------------------------------
// Helpers that live in translation units which have not been ported yet.  The
// mangled names in the 1.9 binary are quoted so the eventual definitions can
// be matched against them.
// ---------------------------------------------------------------------------

// UTIL_ParametricRocket2__FP7edict_sG6VectorT1T0 @ 0012989c.  The tree only
// has the entvars_t form (UTIL_ParametricRocket in util.cpp); the "2" variant
// takes an edict and is still unported.
extern void UTIL_ParametricRocket2(edict_t *pEntity, Vector vecOrigin,
                                   Vector vecAngles, edict_t *pOwner);

// Defined in neotf.cpp (declared there, not in a header).
extern edict_t *NTF_BeamCreate(const char *pszSprite, int iWidth);          // 000c7654
extern void     NTF_BeamPointEntInit(edict_t *pBeam, const Vector &vecStart,
                                     int iEndEnt);                          // 000c7cfc
extern edict_t *NTF_DeployViewEnt(edict_t *pPlayer, edict_t *pTank,
                                  const Vector &vecOrigin,
                                  const Vector &vecView);                   // 000e83d0
extern float    NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax); // 00113ad4
extern bool     NeoTFIsAuthorized(edict_t *pEntity, int iRequired);         // 00088f40
extern int      precached_models[256];

// ---------------------------------------------------------------------------
// Local prototypes.
// ---------------------------------------------------------------------------
void NTF_AnimTestDeploy(edict_t *pPlayer);
void NTF_DeployBanshee(edict_t *pPlayer);
bool NTF_ReflectNail(edict_t *pNail, edict_t *pOther);
int  NTF_LTDThink(edict_t *pSpot);
int  NTF_ViewEntThink(edict_t *pView);
int  NTF_BansheeThink(edict_t *pBanshee);
int  NTF_TransBeaconThink(edict_t *pBeacon);
void NeoTFSetLeagueCVARS(void);

// ===========================================================================
// NTF_AnimTestDeploy @ 000c8da4  ("turret_anim_test")
//
// Spawns the ntf_test_turret 64 units in front of the player.  Gated on the
// per-player AnimTest counter (max 5) and on the shared build cooldown.
// ===========================================================================
void NTF_AnimTestDeploy(edict_t *pPlayer)
{
	char s[128];
	int  iIndex = ENTINDEX(pPlayer);

	// 000c8dc9 -- EntInfo2[i].AnimTest is EntInfo2 + 84*i + 52.
	if (EntInfo2[iIndex].AnimTest > 4)
	{
		sprintf(s, "> You have %d Turrets(s) already.\n", 5);
		NeoTFNoSpamTalkEntity(pPlayer, s);
		return;
	}

	// 000c8df5: fld time / fcomp EntTimes[i].NextBuild / and ah,45h / cmp ah,1
	// -> "time < NextBuild".
	if (gpGlobals->time < EntTimes[ENTINDEX(pPlayer)].NextBuild)
	{
		int iWait = (int)(EntTimes[ENTINDEX(pPlayer)].NextBuild - gpGlobals->time);
		sprintf(s, "> You have less than %d second(s) for next Turret deployment.\n",
		        iWait + 1);
		NeoTFNoSpamTalkEntity(pPlayer, s);
		return;
	}

	if (NeoTFNoBuild(pPlayer))
		return;

	UTIL_MakeVectors(pPlayer->v.v_angle);

	Vector vecSrc = pPlayer->v.origin;
	Vector vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 64,
	                                gpGlobals->v_forward.y * 64, 0);

	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, pPlayer, &tr);

	// 000c8f22: and ah,44h / xor ah,40h / jnz -> "flFraction == 1.0".
	if (tr.flFraction != 1.0)
		return;

	if (!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))
		return;

	NeoTFLogCommand(pPlayer, "Turret_anim_test");

	edict_t *pTurret = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	NeoTFSetEntKeyValue(pTurret, "team_no", UTIL_dtos1(pPlayer->v.team));
	m_DispatchSpawn(pTurret);

	pTurret->v.origin = tr.vecEndPos;

	UTIL_MakeVectors(pPlayer->v.v_angle);
	pTurret->v.angles = pPlayer->v.v_angle;
	pTurret->v.angles.x = 0;
	pTurret->v.angles.z = 0;
	pTurret->v.angles.y = pTurret->v.angles.y + 180.0;
	// 000c9052: and ah,05h / jnz-skip -> the store runs when angles.y >= 360.
	// The binary really does write angles.z (edict+216) here, not angles.y;
	// reproduced verbatim.
	if (pTurret->v.angles.y >= 360.0)
		pTurret->v.angles.z = -360.0;

	UTIL_MakeVectors(pTurret->v.angles);

	pTurret->v.takedamage = 1.0;
	pTurret->v.max_health = 1000000.0;
	pTurret->v.health     = 1000000.0;
	pTurret->v.deadflag   = 0;
	pTurret->v.movetype   = 6;                 // MOVETYPE_TOSS
	pTurret->v.solid      = 2;                 // SOLID_BBOX
	pTurret->v.velocity   = Vector(0, 0, 0);
	pTurret->v.team       = pPlayer->v.team;
	pTurret->v.fuser1     = 0;
	pTurret->v.euser1     = pPlayer;
	pTurret->v.owner      = pPlayer;
	pTurret->v.enemy      = NULL;
	pTurret->v.fuser2     = gpGlobals->time + 15.0;
	pTurret->v.fuser3     = pTurret->v.health;
	pTurret->v.fuser4     = gpGlobals->time + 3.0;
	pTurret->v.air_finished  = 0;
	pTurret->v.pain_finished = 0;
	pTurret->v.view_ofs   = Vector(0, 0, 48);
	pTurret->v.impulse    = 0;
	pTurret->v.iuser1     = 0;
	pTurret->v.iuser2     = 0;
	pTurret->v.iuser3     = 0;
	pTurret->v.iuser4     = 0;
	pTurret->v.weapons    = 0;
	pTurret->v.weaponanim = 0;
	pTurret->v.vuser1     = Vector(0, pTurret->v.angles.y, 0);
	pTurret->v.vuser2     = Vector(0, 0, 0);
	pTurret->v.vuser3     = Vector(0, 0, 0);
	pTurret->v.ideal_yaw  = 30.0;
	pTurret->v.yaw_speed  = 30.0;
	pTurret->v.fov        = pTurret->v.angles.y;

	SET_MODEL(pTurret, "models/sentry.mdl");
	NEOFLAG(pTurret, 13);
	UTIL_SetSize(&pTurret->v, Vector(-16, -16, 0), Vector(16, 16, 64));
	EMIT_SOUND_DYN2(pTurret, 3, "weapons/building.wav", 1.0, 0.8, 0, 100);

	pTurret->v.frame     = 0;
	pTurret->v.framerate = 0;
	pTurret->v.renderamt = 255.0;
	pTurret->v.sequence  = 0;
	pTurret->v.rendermode = 0;
	pTurret->v.renderfx   = 0;

	NTF_ResetSequenceInfo(pTurret);
	NTF_SetController(pTurret, 0, 0.0);
	NTF_SetController(pTurret, 1, 0.0);

	pTurret->v.classname = MAKE_STRING("ntf_test_turret");
	pTurret->v.nextthink = gpGlobals->time + 3.0;

	EntInfo2[ENTINDEX(pPlayer)].AnimTest++;
	EntTimes[ENTINDEX(pPlayer)].NextBuild = gpGlobals->time + 3.0;

	pTurret->v.colormap = NTF_GetTeamColormap(pPlayer->v.team);
	NeoTFSetEntKeyValue(pTurret, "team_no", UTIL_dtos1(pPlayer->v.team));
}

// ===========================================================================
// NTF_DeployBanshee @ 000e9394  ("banshee" / "xwing" / "detspecial")
//
// Spawns an ntf_banshee apache gunship 64 units in front of the player.
// The trailing "detspecial" block is shared with the deploy path and runs on
// every call, exactly as in the binary.
// ===========================================================================
void NTF_DeployBanshee(edict_t *pPlayer)
{
	if ((!strcmp(Cmd_Argv(0), "banshee") || !strcmp(Cmd_Argv(0), "xwing"))
	 && !pPlayer->v.deadflag)
	{
		if (NeoTFIsAuthorized(pPlayer, 512))
		{
			bool bBusy = false;

			edict_t *pViewing = NeoTFPlayerView(pPlayer);
			if (pViewing != pPlayer)
			{
				if (strcmp(STRING(pViewing->v.classname), "ntf_banshee"))
					return;
				bBusy = true;
			}

			if (!bBusy && UTIL_FindEntityByOwner(pPlayer, 0, "ntf_banshee"))
				bBusy = true;

			if (!bBusy && !NeoTFNoBuild(pPlayer))
			{
				UTIL_MakeVectors(pPlayer->v.v_angle);

				Vector vecSrc = pPlayer->v.origin;
				Vector vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 64,
				                                gpGlobals->v_forward.y * 64, 0);

				TraceResult tr;
				UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, pPlayer, &tr);

				// 000e9538: and ah,44h / xor ah,40h -> "flFraction == 1.0".
				if (tr.flFraction == 1.0
				 && UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))
				{
					edict_t *pBanshee = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
					NeoTFLogCommand(pPlayer, "ntf_banshee");
					m_DispatchSpawn(pBanshee);

					pBanshee->v.classname = MAKE_STRING("ntf_banshee");
					pBanshee->v.movetype  = 0;                 // MOVETYPE_NONE
					pBanshee->v.origin    = tr.vecEndPos;
					pBanshee->v.v_angle   = pPlayer->v.v_angle;
					pBanshee->v.angles    = pPlayer->v.v_angle;
					pBanshee->v.angles.x  = 0;
					pBanshee->v.angles.z  = 0;
					pBanshee->v.ideal_yaw = pBanshee->v.angles.y;

					UTIL_MakeVectors(pPlayer->v.v_angle);
					pBanshee->v.velocity   = gpGlobals->v_forward * 200.0;
					pBanshee->v.avelocity  = Vector(0, 0, 0);
					pBanshee->v.health     = 1000000.0;
					pBanshee->v.max_health = 1000000.0;
					pBanshee->v.takedamage = 2.0;              // DAMAGE_AIM
					pBanshee->v.solid      = 2;                // SOLID_BBOX

					SET_MODEL(pBanshee, "models/neotf/neo_apache.mdl");
					UTIL_SetSize(&pBanshee->v, Vector(-48, -48, -36), Vector(48, 48, 24));

					pBanshee->v.frame     = 0;
					pBanshee->v.framerate = 1.0;
					pBanshee->v.friction  = 0;
					pBanshee->v.sequence  = 0;
					pBanshee->v.owner     = pPlayer;
					pBanshee->v.euser1    = pPlayer;
					pBanshee->v.enemy     = NULL;
					pBanshee->v.team      = pPlayer->v.team;
					pBanshee->v.dmg       = -5.0;
					pBanshee->v.fuser1    = pBanshee->v.health;
					pBanshee->v.fuser2    = 0;
					pBanshee->v.fuser3    = 0;
					pBanshee->v.speed     = 0;
					pBanshee->v.iuser1    = 0;
					pBanshee->v.iuser2    = 0;
					pBanshee->v.iuser3    = 0;
					pBanshee->v.iuser4    = 0;
					pBanshee->v.weapons   = 0;
					pBanshee->v.button    = 40;
					pBanshee->v.playerclass = 0;
					pBanshee->v.dmgtime   = gpGlobals->time + 1.0;
					pBanshee->v.impulse   = 0;

					EntTimes[ENTINDEX(pPlayer)].NextBuild = 0;

					pBanshee->v.nextthink = gpGlobals->time + 1.0;
					NEOFLAG(pBanshee, 5);
					EMIT_SOUND_DYN2(pBanshee, 5, "apache/ap_rotor4.wav", 1.0, 0.8, 0, 100);
				}
				else
				{
					NeoTFNoSpamTalkEntity(pPlayer, "> Not enough room to build here.\n");
				}
			}
		}
		else
		{
			return;
		}
	}

	// 000e98c6 -- shared tail: "detspecial" self-destructs the banshee.
	if (!strcmp(Cmd_Argv(0), "detspecial") && !pPlayer->v.deadflag)
	{
		edict_t *pBanshee = UTIL_GetEntityByOwner(pPlayer, 0, "ntf_banshee");
		if (pBanshee)
			pBanshee->v.iuser1 = 2;
	}
}

// ===========================================================================
// NTF_ReflectNail @ 00116198
//
// Scout-only nail ricochet.  Called from the nail touch path with the entity
// that was hit.  Returns true when the nail was reflected.
// ===========================================================================
bool NTF_ReflectNail(edict_t *pNail, edict_t *pOther)
{
	if (!pNail->v.owner || !OFFSET(pNail->v.owner))
		return false;

	edict_t *pOwner = pNail->v.owner;
	if (pOwner->free)
		return false;
	if (GETPLAYERUSERID(pOwner) == -1)
		return false;
	if (!pOwner->v.playerclass)
		return false;
	if (!pOwner->v.team)
		return false;
	if (UTIL_PointContents(pNail->v.origin) == CONTENTS_SKY)
		return false;
	if (pOwner->v.playerclass != 1)                 // PC_SCOUT
		return false;

	// 00116255 -- the binary computes &pOther->v.classname with a NULL check
	// but then dereferences it unconditionally.  Guard it (VA 00116261).
	if (!pOther)
		return false;

	if (strcmp(STRING(pOther->v.classname), "worldspawn")
	 && pOther->v.solid != 4                        // SOLID_BSP
	 && pOther->v.movetype != 13)                   // MOVETYPE_PUSHSTEP
		return false;

	ALERT(at_console, "Touched %s.\n", STRING(pOther->v.classname));

	if (pNail->v.iStepLeft > 2)
	{
		pNail->v.nextthink = gpGlobals->time;
		return false;
	}

	if (pNail->v.effects & 0x80)                    // EF_NODRAW
	{
		SET_MODEL(pNail, "models/nail.mdl");
		pNail->v.effects &= ~0x80;
		pNail->v.renderfx    = 19;                  // kRenderFxGlowShell
		pNail->v.rendercolor = Vector(255, 0, 0);
		pNail->v.renderamt   = 96.0;
	}

	if (pNail->v.movetype != 11)                    // MOVETYPE_BOUNCEMISSILE
	{
		pNail->v.movetype = 11;
		ALERT(at_console, "NAIL: Setting movetype 'BOUNCEMISSILE' .\n");
	}

	if (pNail->v.flags & FL_ONGROUND)
	{
		pNail->v.origin.z = pNail->v.origin.z + 1.0;
		pNail->v.flags &= ~FL_ONGROUND;
	}

	Vector vecVel = pNail->v.velocity;
	pNail->v.velocity = g_vecZero;

	Vector vecDir = vecVel.Normalize();

	TraceResult tr;
	UTIL_TraceLine(pNail->v.origin - vecDir * 64.0,
	               pNail->v.origin + vecDir * 64.0,
	               dont_ignore_monsters, pNail, &tr);

	// 001164f4: and ah,45h / dec ah / cmp ah,40h / jb -> bail when the trace
	// hit nothing (flFraction >= 1.0).
	if (tr.flFraction >= 1.0)
		return false;

	float flDot = -(tr.vecPlaneNormal.x * vecDir.x
	              + tr.vecPlaneNormal.y * vecDir.y
	              + tr.vecPlaneNormal.z * vecDir.z);

	// 00116522: and ah,45h / cmp ah,1 -> "flDot < 0.96592581" (cos 15 deg).
	if (!(flDot < 0.96592581))
		return false;

	ALERT(at_console, "reflect %f\n", (double)flDot);

	UTIL_SetOrigin(&pNail->v, pNail->v.origin - vecDir * 4.0);

	vecDir = vecDir + tr.vecPlaneNormal * 2.0 * flDot;

	pNail->v.iStepLeft = pNail->v.iStepLeft + 1;
	UTIL_Ricochet(pNail->v.origin, (float)pNail->v.iStepLeft);

	pNail->v.velocity = vecDir.Normalize() * 1000.0;
	pNail->v.speed    = 1000.0;
	pNail->v.angles   = UTIL_VecToAngles(pNail->v.velocity);

	if (pNail->v.iStepLeft == 3)
	{
		pNail->v.nextthink = gpGlobals->time;
		UTIL_DecalTrace(&tr, RANDOM_LONG(0, 4));
	}
	else
	{
		pNail->v.nextthink = pNail->v.nextthink + 6.0;

		Vector vecEnd = pNail->v.origin + vecDir * 64.0;

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(102);                        // TE_SHOWLINE
			WRITE_COORD(pNail->v.origin.x);
			WRITE_COORD(pNail->v.origin.y);
			WRITE_COORD(pNail->v.origin.z);
			WRITE_COORD(vecEnd.x);
			WRITE_COORD(vecEnd.y);
			WRITE_COORD(vecEnd.z);
		MESSAGE_END();
	}

	return true;
}

// ===========================================================================
// NTF_LTDThink @ 00115028  (ntf_laser_spot -- the Laser Target Designator)
//
// Projects the owner's aim onto the world and steers every tf_rpg_rocket the
// owner fired towards the resulting spot.
// ===========================================================================
int NTF_LTDThink(edict_t *pSpot)
{
	int iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");

	edict_t *pOwner = pSpot->v.euser1;
	bool bDead = false;

	if (!pOwner || !OFFSET(pOwner))
		bDead = true;

	if (bDead
	 || pOwner->free
	 || !pOwner->v.playerclass
	 || pOwner->v.playerclass != pSpot->v.playerclass
	 || pOwner->v.deadflag
	 || pSpot->v.health <= 999990.0              // 001150c7: and ah,05h
	 || pSpot->v.iuser1 == 187)
	{
		if (pOwner && OFFSET(pOwner) && !pOwner->free)
			NeoTFLogCommand(pOwner, "ntf_destroyed_laser_spot");

		if (iDev > 2)
			UTIL_LogPrintf("DEBUG LTD: Killing Laser Spot.\n");

		pSpot->v.flags |= FL_KILLME;
		return 0;
	}

	int iWeapon = EntInfo2[ENTINDEX(pOwner)].CurWeapon;

	if (pOwner->v.playerclass == 3)
	{
		if (iWeapon != 14)
			pSpot->v.iuser2 = 1;
	}
	else if (pOwner->v.playerclass == 7)
	{
		if (iWeapon != 15)
			pSpot->v.iuser2 = 1;
	}

	if (pSpot->v.iuser2)
	{
		// suspended -- hide the spot
		if (!(pSpot->v.effects & 0x80))
		{
			pSpot->v.effects |= 0x80;               // EF_NODRAW
			if (iDev > 2)
				UTIL_LogPrintf("DEBUG LTD: SUSPENDING Laser Spot.\n");
		}
	}
	else
	{
		if (pSpot->v.effects & 0x80)
		{
			if (iDev > 2)
				UTIL_LogPrintf("DEBUG LTD: RESTORING Laser Spot.\n");
			pSpot->v.effects &= ~0x80;
		}

		UTIL_MakeVectors(pOwner->v.v_angle);

		Vector vecSrc = pOwner->v.origin + pOwner->v.view_ofs;
		Vector vecEnd = vecSrc + gpGlobals->v_forward * 8192.0;

		TraceResult tr;
		UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, pOwner, &tr);
		UTIL_SetOrigin(&pSpot->v, tr.vecEndPos);

		float flBest = 4096.0;

		CBaseEntity *pRocket = NULL;
		while ((pRocket = UTIL_FindEntityByClassname(pRocket, "tf_rpg_rocket")) != NULL)
		{
			if (pRocket->pev->owner != pOwner)
				continue;

			SERVER_PRINT("LTD: GOT RPG.\n");
			if (iDev > 3)
				UTIL_LogPrintf("DEBUG LTD: Found RPG Rocket.\n");

			UTIL_MakeAimVectors(pRocket->pev->angles);

			TraceResult trLos;
			UTIL_TraceLine(pSpot->v.origin, pRocket->pev->origin,
			               ignore_monsters, pSpot, &trLos);

			if (!FInViewCone2(pSpot, pRocket->pev->pContainingEntity, 0.5))
				continue;

			Vector vecDelta = pSpot->v.origin - pRocket->pev->origin;
			float  flDist   = vecDelta.Length();
			Vector vecDir   = vecDelta.Normalize();

			float flDot = gpGlobals->v_forward.x * vecDir.x
			            + gpGlobals->v_forward.y * vecDir.y
			            + gpGlobals->v_forward.z * vecDir.z;

			// 00115493: fldz / fcomp st(1) / and ah,45h / cmp ah,1 -> "flDot > 0".
			if (!(flDot > 0.0))
				continue;

			// 001154b3: and ah,45h / cmp ah,1 -> "flScore < flBest".
			float flScore = flDist * (1.0 - flDot);
			if (!(flScore < flBest))
				continue;

			flBest = flScore;

			pRocket->pev->angles = UTIL_VecToAngles(vecDir);

			float flSpeed = pRocket->pev->velocity.Length();
			Vector vecNew = pRocket->pev->velocity * 0.2 + vecDir * flSpeed * 0.798;

			// 001155fe: bare and ah,45h -> "> 900".
			if (vecNew.Length() > 900.0)
				vecNew = vecNew.Normalize() * 900.0;

			// 001156f9: and ah,45h / cmp ah,1 -> "< 600".
			if (vecNew.Length() < 600.0)
				vecNew = vecNew.Normalize() * 600.0;

			pRocket->pev->velocity = vecNew;

			UTIL_ParametricRocket2(pRocket->pev->pContainingEntity,
			                       pRocket->pev->origin,
			                       pRocket->pev->angles,
			                       pRocket->pev->owner);

			// 0011585a: fuser1 != 0 AND fuser1 < time -> respawn the smoke trail.
			if (pRocket->pev->fuser1 != 0.0
			 && pRocket->pev->fuser1 < gpGlobals->time)
			{
				int iSmoke = PRECACHE_MODEL("sprites/smoke.spr");

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(99);                 // TE_KILLBEAM
					WRITE_SHORT(ENTINDEX(pRocket->pev->pContainingEntity));
				MESSAGE_END();

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(22);                 // TE_BEAMFOLLOW
					WRITE_SHORT(ENTINDEX(pRocket->pev->pContainingEntity));
					WRITE_SHORT(iSmoke);
					WRITE_BYTE(20);
					WRITE_BYTE(5);
					WRITE_BYTE(224);
					WRITE_BYTE(224);
					WRITE_BYTE(255);
					WRITE_BYTE(128);
				MESSAGE_END();

				pRocket->pev->fuser1 = gpGlobals->time + 2.0;
			}

			SERVER_PRINT("LTD: MODIFYING RPG VELOCITY.\n");
			if (iDev > 2)
				UTIL_LogPrintf("DEBUG LTD: MODIFYING RPG VELOCITY.\n");
		}
	}

	pSpot->v.nextthink = gpGlobals->time + 0.1;
	return 0;
}

// ===========================================================================
// NTF_ViewEntThink @ 000e85dc  (ntf_view_ent)
//
// The chase camera used by the banshee, the tank and the spy undisguise.
// pev->iuser2 is the state machine; pev->owner is the player it belongs to
// and pev->euser1 is the vehicle it is tracking.
// ===========================================================================
int NTF_ViewEntThink(edict_t *pView)
{
	edict_t *pPlayer = pView->v.owner;
	edict_t *pTank   = pView->v.euser1;

	bool bDead = false;
	if (!pPlayer || !OFFSET(pPlayer))
		bDead = true;

	if (!bDead
	 && !pPlayer->free
	 && GETPLAYERUSERID(pPlayer) != -1
	 && strcmp(NeoTFGetTeamName(pPlayer->v.team), "SPECTATOR")
	 && !pPlayer->v.deadflag
	 && pPlayer->v.playerclass)
	{
		bool bNoTank = false;
		if (!pTank || !OFFSET(pTank))
			bNoTank = true;

		// 000e86c0: and ah,05h -> "health > 999990".
		if (!bNoTank && !pTank->free && pView->v.health > 999990.0)
		{
			// 000e8724: and ah,45h / dec ah / cmp ah,40h / jnb-skip -> ">= 360".
			if (pView->v.angles.y >= 360.0)
				pView->v.angles.y = pView->v.angles.y - 360.0;
			if (pView->v.angles.y < 0.0)
				pView->v.angles.y = pView->v.angles.y + 360.0;

			int iState = pView->v.iuser2;

			if (iState == 0)
			{
				UTIL_SetOrigin(&pView->v, pPlayer->v.origin + pPlayer->v.view_ofs);
				pView->v.angles.x  = -pPlayer->v.angles.x;
				pView->v.angles.y  = pPlayer->v.angles.y;
				pView->v.angles.z  = 0;
				pView->v.velocity  = pPlayer->v.velocity;
				pView->v.avelocity = g_vecZero;
			}
			else if (iState == 1 || iState == 3)
			{
				// Both states are the same "fly to the target" code; state 1
				// chases the vehicle, state 3 chases the player.
				edict_t *pTarget = (iState == 1) ? pTank : pPlayer;

				Vector vecDelta = pTarget->v.origin - pView->v.origin;
				float  flDist2D = sqrt(vecDelta.x * vecDelta.x + vecDelta.y * vecDelta.y);

				// 000e8870 / 000e8f8e: bare and ah,45h -> "> 8.0".
				if (!(flDist2D > 8.0))
				{
					pView->v.avelocity = g_vecZero;
					pView->v.iuser2 = (iState == 1) ? 2 : 4;
					if (iState == 3)
						SERVER_PRINT("DEBUG VIEWENT> Setting STATE: CAMLOCK_PLR\n");
				}
				else
				{
					Vector vecAng = UTIL_VecToAngles(pTarget->v.origin - pView->v.origin);
					vecAng.x = -vecAng.x;

					if (pView->v.angles.y > 360.0)
						pView->v.angles.y = pView->v.angles.y - 360.0;
					if (pView->v.angles.y < 0.0)
						pView->v.angles.y = pView->v.angles.y + 360.0;

					float flPitch = vecAng.x - pView->v.angles.x;
					if (flPitch < -180.0) flPitch = flPitch + 360.0;
					if (flPitch >  180.0) flPitch = flPitch - 360.0;

					float flYaw = vecAng.y - pView->v.angles.y;
					if (flYaw < -180.0) flYaw = flYaw + 360.0;
					if (flYaw >  180.0) flYaw = flYaw - 360.0;

					pView->v.avelocity.x = flPitch * 40.0 * gpGlobals->frametime;
					pView->v.avelocity.y = flYaw   * 40.0 * gpGlobals->frametime;

					Vector vecDir = (pTarget->v.origin - pView->v.origin).Normalize();

					// 000e8a14 / 000e9145: and ah,45h / cmp ah,1 -> "dist > 500".
					float flSpeed = 500.0;
					if (flDist2D > 500.0)
						flSpeed = flDist2D;

					pView->v.velocity = vecDir * flSpeed;
				}
			}
			else if (iState == 2)
			{
				UTIL_MakeVectors(pPlayer->v.v_angle);

				pView->v.angles.x = -pPlayer->v.angles.x * 3.0;
				pView->v.angles.y = pPlayer->v.angles.y;
				pView->v.angles.z = 0;

				Vector vecFwd   = g_vecZero;
				Vector vecRight = g_vecZero;
				Vector vecUp    = g_vecZero;

				// The engine call fills the three offsets from the TANK's
				// angles, but every component whose view_ofs term is non-zero
				// is then overwritten with the PLAYER's makevectors basis.
				g_engfuncs.pfnAngleVectors(pTank->v.angles, vecFwd, vecRight, vecUp);

				if (pView->v.view_ofs.x != 0.0)
					vecFwd = gpGlobals->v_forward * pView->v.view_ofs.x;
				if (pView->v.view_ofs.y != 0.0)
					vecRight = gpGlobals->v_right * pView->v.view_ofs.y;
				if (pView->v.view_ofs.z != 0.0)
					vecUp = gpGlobals->v_up * pView->v.view_ofs.z;

				Vector vecEnd = pTank->v.origin + vecFwd + vecRight + vecUp;
				Vector vecPos = vecEnd;

				TraceResult tr;
				UTIL_TraceLine(pTank->v.origin, vecEnd, dont_ignore_monsters, pTank, &tr);

				// 000e8cfa / 000e8d24: equal -> use the ideal spot, less ->
				// pull it back along the forward axis, greater -> snap to the
				// tank's eye position.
				if (tr.flFraction == 1.0)
				{
					vecPos = vecEnd;
				}
				else if (tr.flFraction < 1.0)
				{
					float f = -pView->v.view_ofs.z;
					vecPos.x = vecPos.x + f * vecFwd.x * tr.flFraction * 0.95;
					vecPos.y = vecPos.y + f * vecFwd.y * tr.flFraction * 0.95;
					vecPos.z = vecPos.z + tr.flFraction * (f * vecFwd.z) * 0.95;
				}
				else
				{
					vecPos = pTank->v.origin + pTank->v.view_ofs;
				}

				if (UTIL_PointContents(vecPos) == CONTENTS_SOLID
				 || UTIL_PointContents(vecPos) == CONTENTS_SKY
				 || FVisible(pTank->v.origin + pTank->v.view_ofs, pView) != 1)
				{
					vecPos = pTank->v.origin + Vector(0, 0, pTank->v.maxs.z - 2.0);
				}

				if (!FVectorEq(pView->v.origin, vecPos))
					pView->v.origin = vecPos;

				float flSp = sqrt(pTank->v.velocity.x * pTank->v.velocity.x
				                + pTank->v.velocity.y * pTank->v.velocity.y);

				// 000e8ed4: and ah,45h / cmp ah,1 -> "> 1.0".
				if (flSp > 1.0)
					pView->v.velocity = pTank->v.velocity;
				else
					pView->v.velocity = g_vecZero;

				if (pView->v.iuser3 == 1)
					pView->v.health = -2.0;
			}
			else if (iState == 4)
			{
				pView->v.angles.x = -pPlayer->v.angles.x * 3.0;
				pView->v.angles.y = pPlayer->v.angles.y;
				pView->v.angles.z = 0;
				pView->v.v_angle  = pPlayer->v.v_angle;
				pView->v.velocity = pPlayer->v.velocity;

				Vector vecPos = pPlayer->v.origin + pView->v.view_ofs;

				if (UTIL_PointContents(pView->v.origin) == CONTENTS_SOLID
				 || UTIL_PointContents(pView->v.origin) == CONTENTS_SKY)
				{
					int iUp = 33;
					vecPos.x = pPlayer->v.origin.x;
					vecPos.y = pPlayer->v.origin.y;
					if (pPlayer->v.flags & 0x4000)          // FL_DUCKING
						iUp = 16;
					vecPos.z = (float)iUp + pPlayer->v.origin.z;
					SERVER_PRINT("DEBUG VIEWENT> LOW CEILING: Modifying height\n");
				}

				pView->v.origin = vecPos;

				if (pView->v.iuser3 == 1)
					pView->v.health = -2.0;
			}
			else if (iState == 5)
			{
				pView->v.velocity  = g_vecZero;
				pView->v.avelocity = g_vecZero;
			}
			else if (iState == 6)
			{
				pView->v.health = -2.0;
			}

			pView->v.nextthink = gpGlobals->time;
			return 1;
		}
	}

	// 000e86c5 -- teardown.
	if (pPlayer && OFFSET(pPlayer) && !pPlayer->free)
	{
		SET_VIEW(pPlayer, pPlayer);
		NeoTFLogTriggerCommand(pPlayer, "ntf_destroyed_view_ent", pPlayer);
	}

	pView->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NTF_BansheeThink @ 000e991c  (ntf_banshee)
//
// The apache gunship.  pev->euser1 is the pilot, pev->playerclass doubles as
// the "is somebody seated" flag, pev->speed is the forward throttle and
// pev->iuser4 is the afterburner latch.
// ===========================================================================
int NTF_BansheeThink(edict_t *pBanshee)
{
	entvars_t *pev     = &pBanshee->v;
	edict_t   *pDriver = pev->euser1;
	edict_t   *pOwner  = pev->owner;

	bool bAlive = false;

	if (pev->iuser1 == 0
	 && pDriver && OFFSET(pDriver)
	 && pOwner  && OFFSET(pOwner)
	 && !pDriver->free
	 && !pOwner->free
	 && GETPLAYERUSERID(pOwner) != -1
	 && !pOwner->v.deadflag
	 && pOwner->v.playerclass
	 && pev->health > 999600.0)                 // 000e99dd: dec ah / cmp ah,40h / jnb
		bAlive = true;

	if (!bAlive)
	{
		if (pDriver && OFFSET(pDriver) && !pDriver->free)
		{
			if (!pDriver->v.deadflag)
			{
				pDriver->v.rendermode = 0;
				pDriver->v.renderamt  = 255.0;
				pDriver->v.gravity    = 1.0;
				pDriver->v.movetype   = 3;          // MOVETYPE_WALK
				pDriver->v.solid      = 2;          // SOLID_BBOX
			}

			NTF_GiveClassTFCWeapon(pDriver);

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
				WRITE_STRING("grenade");
			MESSAGE_END();

			UTIL_KillEntityByOwner(pDriver, 5, "ntf_view_ent");

			if (EntBool[ENTINDEX(pDriver)].DrivingVehicle)
				EntBool[ENTINDEX(pDriver)].DrivingVehicle = 0;

			NeoTFLogTriggerCommand(pDriver, "ntf_destroyed_banshee", pDriver);
		}

		EMIT_SOUND_DYN2(pBanshee, 5, "apache/ap_rotor4.wav", 0, 0, 32, 100);

		int iGibs = PRECACHE_MODEL("models/computergibs.mdl");

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(107);                        // TE_EXPLODEMODEL
			WRITE_COORD(pev->origin.x);
			WRITE_COORD(pev->origin.y);
			WRITE_COORD(pev->origin.z);
			WRITE_COORD(350.0);
			WRITE_SHORT(iGibs);
			WRITE_SHORT(6);
			WRITE_BYTE(25);
		MESSAGE_END();

		pev->flags |= FL_KILLME;
		return 0;
	}

	// ---- damage feedback -------------------------------------------------
	if (pev->fuser1 != pev->health)
	{
		pev->fuser1   = pev->health;
		pev->renderfx = 19;                         // kRenderFxGlowShell

		switch (pev->team)
		{
		case 1:  pev->rendercolor = Vector(0, 0, 255);     break;
		case 2:  pev->rendercolor = Vector(255, 0, 0);     break;
		case 3:  pev->rendercolor = Vector(255, 255, 0);   break;
		case 4:  pev->rendercolor = Vector(0, 255, 0);     break;
		default: pev->rendercolor = Vector(255, 255, 255); break;
		}

		float flPct = NeoTFGetEntityHealthPercent(pev->health, 400);
		// 000e9d52: fldz / fcomp st(1) / and ah,45h / cmp ah,1 -> "> 0".
		if (flPct > 0.0)
		{
			// The binary's buffer is 16 bytes and this string does not fit;
			// widened here rather than reproducing the overflow.
			char s[64];
			s[0] = 0;
			sprintf(s, "Aircraft Health: %.f%%%%.\n", (double)flPct);
			ClientPrint(pev->owner, 1, s);
		}
	}
	else
	{
		pev->renderfx    = 0;
		pev->rendercolor = Vector(0, 0, 0);
	}

	// ---- ground / forward probes ----------------------------------------
	pev->v_angle = pev->owner->v.v_angle;
	UTIL_MakeVectors(pev->angles);

	Vector vecSrc = pev->origin;

	TraceResult trFwd, trDown;
	UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 72.0,
	               ignore_monsters, pBanshee, &trFwd);
	UTIL_TraceLine(vecSrc, vecSrc - gpGlobals->v_up * 80.0,
	               ignore_monsters, pBanshee, &trDown);

	// 000e9f38: and ah,45h / cmp ah,40h -> "== 1.0".
	if (trDown.flFraction == 1.0)
		pev->fuser4 = 0;
	else
		pev->fuser4 = (trDown.vecEndPos - pev->origin).Length();

	if (pev->playerclass)
	{
		// ------------------------------------------------------------------
		// Somebody is flying it.
		// ------------------------------------------------------------------
		if (pev->movetype != 5)
			pev->movetype = 5;                      // MOVETYPE_FLY

		UTIL_SetOrigin(&pOwner->v, pev->origin);

		pev->v_angle   = pOwner->v.v_angle;
		pev->angles.y  = pOwner->v.v_angle.y;
		pev->angles.x  = -pOwner->v.v_angle.x;

		int btn = pDriver->v.button;

		if (btn & 32)                               // IN_USE -- dismount
		{
			// 000ea048: and ah,45h / cmp ah,1 -> "dmgtime < time".
			if (pev->dmgtime < gpGlobals->time)
			{
				pDriver->v.button   = btn & ~32;
				pev->speed          = 0;
				pev->angles.x       = 0;
				pev->angles.z       = 0;
				pev->playerclass    = 0;
				pev->velocity       = Vector(0, 0, -153.6);
				pev->avelocity      = g_vecZero;
				pev->dmgtime        = gpGlobals->time + 8.0;
				pev->fuser3         = gpGlobals->time + 8.0;
				pev->solid          = 0;            // SOLID_NOT

				edict_t *pViewEnt = UTIL_GetEntityByOwner(pDriver, 5, "ntf_view_ent");
				if (pViewEnt)
				{
					pViewEnt->v.iuser2 = 3;
					pViewEnt->v.iuser3 = 1;

					MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pDriver->v.origin);
						WRITE_BYTE(11);             // TE_TELEPORT
						WRITE_COORD(pDriver->v.origin.x);
						WRITE_COORD(pDriver->v.origin.y);
						WRITE_COORD(pDriver->v.origin.z);
					MESSAGE_END();
				}

				pDriver->v.rendermode = 1;
				pDriver->v.rendermode = 0;
				pDriver->v.renderamt  = 255.0;
				pDriver->v.gravity    = 1.0;
				pDriver->v.movetype   = 3;
				pDriver->v.solid      = 2;
				pDriver->v.avelocity  = g_vecZero;

				NTF_GiveClassTFCWeapon(pDriver);

				if (EntBool[ENTINDEX(pDriver)].DrivingVehicle)
					EntBool[ENTINDEX(pDriver)].DrivingVehicle = 0;

				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
					WRITE_STRING("grenade");
				MESSAGE_END();

				pev->nextthink = gpGlobals->time + 2.0;
				return 1;
			}
		}

		// ---- throttle ----------------------------------------------------
		int btn2 = pDriver->v.button;
		if (btn2 & 8)                               // IN_FORWARD
		{
			if (pev->flags & FL_ONGROUND)
			{
				pev->origin.z = pev->origin.z + 0.05;
				pev->flags &= ~FL_ONGROUND;
			}
			pev->speed = pev->speed + 10.0;
			// 000ea36e: bare and ah,45h -> "> 800".
			if (pev->speed > 800.0)
				pev->speed = 800.0;
		}
		else if (btn2 & 16)                         // IN_BACK
		{
			if (pev->flags & FL_ONGROUND)
			{
				pev->origin.z = pev->origin.z + 0.05;
				pev->flags &= ~FL_ONGROUND;
			}
			if (!pev->iuser4)
			{
				pev->speed = pev->speed - 10.0;
				// 000ea3dc: and ah,45h / cmp ah,1 -> "< -300".
				if (pev->speed < -300.0)
					pev->speed = -300.0;
			}
		}
		else if (btn2 & 2)                          // IN_JUMP -- afterburner
		{
			if (pev->fuser2 < gpGlobals->time)
			{
				pev->iuser4  = 1;
				pev->speed   = 800.0;
				pev->fuser2  = gpGlobals->time + 4.0;
			}
		}
		else
		{
			if (pev->speed != 0.0 && !pev->iuser4)
				pev->speed = pev->speed - 10.0;
			// 000ea46c: fldz / fcom speed / and ah,45h / jz -> "speed < 0".
			if (pev->speed < 0.0)
				pev->speed = 0.0;
		}

		// ---- primary fire ------------------------------------------------
		if (pDriver->v.button & 1)                  // IN_ATTACK
		{
			// 000ea4a6: and ah,45h / cmp ah,1 -> "pain_finished < time".
			if (pev->pain_finished < gpGlobals->time && pev->iuser4 == 0)
			{
				UTIL_MakeAimVectors(pev->angles);

				Vector vecMuzzle = pev->origin + gpGlobals->v_forward * 64.0;
				// The binary also builds (vecMuzzle + v_right*128) here and
				// then never uses it; kept for fidelity.
				Vector vecUnused = vecMuzzle + gpGlobals->v_right * 128.0;
				Vector vecVel    = pev->velocity + gpGlobals->v_forward * 1500.0;

				edict_t *pRocket = NTF_SpawnRocket(pev->origin, vecVel, 25, pBanshee);
				if (pRocket)
				{
					UTIL_MakeAimVectors(pev->angles);

					pRocket->v.classname = MAKE_STRING("ntf_banshee_blaster");
					pRocket->v.velocity  = pev->velocity + gpGlobals->v_forward * 1600.0;

					// 000ea6da: bare and ah,45h -> "> 1600".
					if (pRocket->v.velocity.Length() > 1600.0)
						pRocket->v.velocity = pRocket->v.velocity.Normalize() * 1600.0;

					pRocket->v.angles = UTIL_VecToAngles(pRocket->v.velocity);
					pRocket->v.euser1 = pev->owner;

					EMIT_SOUND_DYN2(pRocket, 2, "agrunt/ag_fire1.wav", 1.0, 0.8, 0, 100);
					SET_MODEL(pRocket, "models/nail.mdl");

					pRocket->v.effects |= 64;
					pRocket->v.nextthink = gpGlobals->time + 3.0;
				}

				pev->pain_finished = gpGlobals->time + 0.5;
			}
		}
	}
	else
	{
		// ------------------------------------------------------------------
		// Parked.  Wait for a +use from the owner.
		// ------------------------------------------------------------------
		if (pev->movetype != 6)
		{
			int f = pev->flags;
			pev->movetype = 6;                      // MOVETYPE_TOSS
			if (f & FL_ONGROUND)
				pev->flags = f & ~FL_ONGROUND;
			pev->velocity.x = 0;
			pev->velocity.y = 0;
			pev->avelocity  = g_vecZero;
		}

		if (pev->flags & FL_ONGROUND)
		{
			// 000ea8ff: and ah,45h / cmp ah,1 -> "dmgtime < time".
			if (pev->dmgtime < gpGlobals->time)
			{
				bool bBoard = false;
				CBaseEntity *pEnt = NULL;

				while ((pEnt = UTIL_FindEntityByClassname(pEnt, "player")) != NULL)
				{
					Vector d = pEnt->pev->origin - pev->origin;

					// 000ea972: bare and ah,45h / jz-skip -> "<= 256".
					if (d.Length() <= 256.0
					 && !pEnt->pev->deadflag
					 && (pEnt->pev->button & 32)
					 && !EntBool[ENTINDEX(pEnt->pev->pContainingEntity)].DrivingVehicle
					 && pEnt->pev->pContainingEntity == pev->euser1)
						bBoard = true;

					if (bBoard)
						break;
				}

				if (bBoard)
				{
					pev->dmgtime = gpGlobals->time + 5.0;

					int b = pDriver->v.button;
					if (b & 32)
						pDriver->v.button = b & ~32;

					if (pev->flags & FL_ONGROUND)
						pev->flags &= ~FL_ONGROUND;

					pev->velocity.z  = 0;
					pev->playerclass = 1;

					EntBool[ENTINDEX(pDriver)].DrivingVehicle = 1;

					if (!UTIL_WeaponStrip(pDriver))
						SERVER_PRINT("DEBUG BANSHEE> ERROR Removing player weapons.\n");

					NTF_SetInputLimits(CVAR_GET_FLOAT("ntf_test_value1"), 0.0, 255.0);

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdWeaponList, NULL, pDriver);
						WRITE_STRING("weapon_gauss");
						WRITE_BYTE(0);
						WRITE_BYTE(-1);
						WRITE_BYTE(-1);
						WRITE_BYTE(-1);
						WRITE_BYTE(5);
						WRITE_BYTE(0);
						WRITE_BYTE(29);
						WRITE_BYTE(1);
					MESSAGE_END();

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdCurWeapon, NULL, pDriver);
						WRITE_BYTE(1);
						WRITE_BYTE(29);
						WRITE_BYTE(30);
					MESSAGE_END();

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdAmmoX, NULL, pDriver);
						WRITE_BYTE(0);
						WRITE_BYTE(69);
					MESSAGE_END();

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
						WRITE_STRING("d_skull");
					MESSAGE_END();

					pev->friction = CVAR_GET_FLOAT("ntf_test_value2");

					edict_t *pViewEnt = NTF_DeployViewEnt(pDriver, pBanshee,
					                                      pDriver->v.origin + Vector(0, 0, 128),
					                                      Vector(-84, 0, 24));
					if (pViewEnt)
					{
						pViewEnt->v.iuser2   = 1;
						pDriver->v.rendermode = 1;
						pDriver->v.renderamt  = 0;
						pDriver->v.gravity    = 0.1;
						pDriver->v.movetype   = 8;   // MOVETYPE_FOLLOW
						pDriver->v.solid      = 0;
						pDriver->v.avelocity  = g_vecZero;

						MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pDriver->v.origin);
							WRITE_BYTE(11);          // TE_TELEPORT
							WRITE_COORD(pDriver->v.origin.x);
							WRITE_COORD(pDriver->v.origin.y);
							WRITE_COORD(pDriver->v.origin.z);
						MESSAGE_END();
					}
				}
			}
		}
		else
		{
			// 000eae1b: and ah,45h / cmp ah,1 -> "time < dmgtime".
			if (gpGlobals->time < pev->dmgtime)
			{
				pev->velocity.z = pev->velocity.z - 76.8;
				if (pev->velocity.z < -1024.0)
					pev->velocity.z = -1024.0;
			}
		}
	}

	// ---- throttle -> velocity -------------------------------------------
	int iSpeed = 0;
	if (pev->iuser3 == 0)
	{
		if (pev->iuser4 == 0)
		{
			iSpeed = (int)pev->speed;
		}
		else if (pev->iuser4 == 1)
		{
			// 000eaec1: bare and ah,45h -> the "fuser2 > time" fall-through
			// keeps the doubled speed; otherwise the burn ends.
			if (pev->fuser2 > gpGlobals->time)
			{
				iSpeed = (int)(pev->speed + pev->speed);
			}
			else
			{
				pev->iuser4 = 0;
				pev->fuser2 = 0;
				iSpeed = (int)pev->speed;
			}
		}
	}

	UTIL_MakeVectors(pev->v_angle);

	// 000eaf63: and ah,45h / cmp ah,40h / setz -> 1.0 when nothing was hit.
	float flBlocked = (trFwd.flFraction == 1.0) ? 1.0f : 0.0f;
	pev->velocity = gpGlobals->v_forward * (float)iSpeed * flBlocked;

	if (pev->playerclass)
	{
		if (pDriver->v.button & 4)                  // IN_DUCK -- climb
		{
			if (pev->iuser4 == 0)
			{
				if (pev->flags & FL_ONGROUND)
				{
					pev->flags &= ~FL_ONGROUND;
					SERVER_PRINT("DEBUG BANSHEE> Clearing FL_ONGROUND flag.\n");
				}
				pev->velocity.z = pev->velocity.z + 115.2;
			}
		}
		else
		{
			pev->velocity.z = pev->velocity.z - 76.8;
		}

		int b = pDriver->v.button;
		if (b & 0x400)                              // IN_MOVERIGHT
		{
			// 000eb093: and ah,45h / cmp ah,1 -> "< 96".
			if (pev->avelocity.z < 96.0)
				pev->avelocity.z = pev->avelocity.z + 16.0;
		}
		else if (b & 0x200)                         // IN_MOVELEFT
		{
			// 000eb0c5: bare and ah,45h -> "> -96".
			if (pev->avelocity.z > -96.0)
				pev->avelocity.z = pev->avelocity.z - 16.0;
		}
		else
		{
			pev->avelocity.z = 0;

			if (pev->angles.z > 360.0)
				pev->angles.z = pev->angles.z - 360.0;
			// 000eb11e: and ah,45h / dec ah / cmp ah,40h / jnb-skip -> "<= -360".
			if (pev->angles.z <= -360.0)
				pev->angles.z = pev->angles.z + 360.0;

			if (pev->angles.z > 2.0)
				pev->angles.z = pev->angles.z - 2.0;
			else if (pev->angles.z < -2.0)
				pev->angles.z = pev->angles.z + 2.0;
			else
				pev->angles.z = 0;
		}
	}

	// 000eb192 / 000eb1a4: fuser3 != 0 AND fuser3 < time -> re-solidify.
	if (pev->fuser3 != 0.0 && pev->fuser3 < gpGlobals->time)
	{
		if (pev->solid != 2)
			pev->solid = 2;
		pev->fuser3 = 0;
	}

	pev->nextthink = gpGlobals->time + 0.05;
	return 1;
}

// ===========================================================================
// NTF_TransBeaconThink @ 000e3450  (ntf_trans_beacon)
//
// The TransBeacon: pings, then traces straight up, drops an osprey model on
// the ceiling, fades it in, spawns four rappelling hgrunts on rope beams and
// finally fades out.  pev->iuser2 is the state machine, pev->iuser1 the ping
// counter and pev->fuser3 the model's bone controller angle.
// ===========================================================================
int NTF_TransBeaconThink(edict_t *pBeacon)
{
	entvars_t *pev  = &pBeacon->v;
	int        iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");

	// 000e348c -- buried in the world or inside a no-build area: bleed out.
	if (UTIL_PointContents(pev->origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pBeacon, 64))
	{
		if (pev->iuser2)
		{
			if (!pev->iuser3)
				NeoTFTalkEntity(pev->euser1, "TransBeacon: ERROR!! Ceiling TOO LOW!!\n");
			pev->iuser2 = 0;
		}
		pev->health = pev->health - 10.0;
	}

	edict_t *pOwner = pev->euser1;
	bool bBad = false;
	if (!pOwner || !OFFSET(pOwner))
		bBad = true;

	// 000e3540: and ah,05h -> the kill path runs when health <= 999700.
	if (bBad
	 || pOwner->free
	 || !pOwner->v.playerclass
	 || pev->health <= 999700.0
	 || NeoTFClientDisconnected(pOwner)
	 || pev->team != pOwner->v.team)
	{
		if (iDev)
			UTIL_LogPrintf("DEBUG: TRANSBEACON: Killing Beacon entity.\n");

		if (!bBad && !pOwner->free)
		{
			if (EntInfo2[ENTINDEX(pOwner)].TransBeacon > 0)
				EntInfo2[ENTINDEX(pOwner)].TransBeacon--;

			NeoTFLogTriggerCommand(pOwner, "ntf_destroyed_trans_beacon", pOwner);
			NeoTFTalkEntity(pOwner, "> Your TransBeacon was destroyed.\n");
		}

		for (int i = 0; i <= 3; i++)
		{
			edict_t *pGrunt = LinkList[ENTINDEX(pBeacon)].pChild[i];
			if (pGrunt)
			{
				Vector vecTest = pGrunt->v.origin + pGrunt->v.size * 0.5;
				if (!DROP_TO_FLOOR(pGrunt)
				 || UTIL_PointContents(vecTest) == CONTENTS_SOLID)
				{
					pGrunt->v.health = -1.0;
					if (iDev)
						UTIL_LogPrintf("DEBUG: TRANSBEACON: Killing Stuck Grunt.\n");
				}
			}
		}

		EMIT_SOUND_DYN2(pBeacon, 5, "apache/ap_rotor4.wav", 0, 0, 32, 100);

		if (!pev->iuser3)
			UTIL_ComputerGibs(pev->origin, 352.0, 3, 10.0);

		pev->flags |= FL_KILLME;
		return 0;
	}

	int iState = pev->iuser2;

	if (iState == 1)
	{
		// ---- PING --------------------------------------------------------
		if (pev->iuser1 > 2)
		{
			if (pev->iuser1 == 3)
			{
				if (iDev)
					UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state MAKEBEAM.\n");
				pev->iuser2 = 2;
			}
		}
		// 000e3798: and ah,45h / cmp ah,1 -> "fuser1 < time".
		else if (pev->fuser1 < gpGlobals->time)
		{
			EMIT_SOUND_DYN2(pBeacon, 1, "buttons/bell1.wav", 1.0, 0.8, 0, 100);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pev->origin);
				WRITE_BYTE(19);                     // TE_BEAMTORUS
				WRITE_COORD(pev->origin.x);
				WRITE_COORD(pev->origin.y);
				WRITE_COORD(pev->origin.z);
				WRITE_COORD(pev->origin.x);
				WRITE_COORD(pev->origin.y);
				WRITE_COORD(pev->origin.z + 256.0);
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(10);
				WRITE_BYTE(2);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(40);
				WRITE_BYTE(0);
			MESSAGE_END();

			if (pev->iuser1 == 1)
			{
				UTIL_ClientSpeak(pev->euser1,
				                 "hgrunt/clik(p120) (t40) roger, hold position clik");
				NeoTFNoSpamTalkEntity(pev->euser1,
				                      "(CENTRAL-CONTROL): Roger, Hold position, on our way!\n");
			}

			pev->iuser1 = pev->iuser1 + 1;
			pev->fuser1 = gpGlobals->time + 1.0;
		}
	}
	else if (iState == 3)
	{
		// ---- MAKETRANS: fade the osprey in -------------------------------
		// 000e412c: bare and ah,45h -> the fade continues while amt < 255.
		if (pev->renderamt < 255.0)
		{
			pev->renderamt = pev->renderamt + 15.0;
		}
		else
		{
			pev->renderamt  = 255.0;
			pev->rendermode = 0;
			pev->iuser2     = 4;
			if (iDev)
				UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state MAKEGRUNTS.\n");
		}
	}
	else if (iState == 4)
	{
		// ---- MAKEGRUNTS --------------------------------------------------
		static Vector m_vecOrig[4];

		UTIL_MakeAimVectors(pev->angles);

		Vector vecFwd   = gpGlobals->v_forward;
		Vector vecRight = gpGlobals->v_right;
		Vector vecUp    = gpGlobals->v_up;
		Vector vecAng   = Vector(0, pev->angles.y, 0);

		// The binary traces 4096 units straight down here and throws the
		// result away; kept for fidelity.
		TraceResult trGround;
		UTIL_TraceLine(pev->origin, pev->origin + Vector(0, 0, -4096),
		               dont_ignore_monsters, pBeacon, &trGround);

		static const float flFwdOfs[4]   = {  16.0f, -60.0f,  16.0f, -60.0f };
		static const float flRightOfs[4] = {  50.0f,  50.0f, -50.0f, -50.0f };

		for (int g = 0; g < 4; g++)
		{
			// -196, not -200: the constant at 00141630 is the f32 -196.0, and
			// all four unrolled copies of this block (000E4310, 000E4509,
			// 000E4702, 000E48F9) push that same slot as RANDOM_FLOAT's first
			// argument. The loop here stands in for those four blocks.
			Vector vecVel = Vector(0, 0, RANDOM_FLOAT(-196.0, -128.0));

			Vector vecPos = pev->origin
			              + vecFwd   * flFwdOfs[g]
			              + vecRight * flRightOfs[g]
			              + vecUp    * -80.0;

			m_vecOrig[g] = vecPos;

			LinkList[ENTINDEX(pBeacon)].pChild[g] =
				NTF_CreateHGrunt(pev->euser1, vecPos, vecAng, vecVel, g);
		}

		for (int i = 0; i <= 3; i++)
		{
			edict_t *pGrunt = LinkList[ENTINDEX(pBeacon)].pChild[i];
			if (!pGrunt)
				continue;

			pGrunt->v.movetype = 5;                 // MOVETYPE_FLY
			pGrunt->v.iuser1   = 1;
			NTF_SetActivity(pGrunt, 51);

			edict_t *pBeam = NTF_BeamCreate("sprites/rope.spr", 10);
			if (pBeam)
			{
				Vector vecStart = m_vecOrig[i] + Vector(0, 0, 84);

				NTF_BeamPointEntInit(pBeam, vecStart, ENTINDEX(pGrunt));

				pBeam->v.euser1  = pGrunt;
				pGrunt->v.euser2 = pBeam;

				pBeam->v.renderamt   = 255.0;
				pBeam->v.rendercolor = Vector(255, 255, 255);
				pBeam->v.rendermode  = (pBeam->v.rendermode & 0xF) | 0x20;
				pBeam->v.animtime    = 255.0;
				pBeam->v.nextthink   = gpGlobals->time + 1.0;
			}
			else
			{
				char s[128];
				s[0] = 0;
				sprintf(s, "DEBUG TRANSBEACON: ERROR attaching beam to grunt.\n");
				SERVER_PRINT(s);
				UTIL_LogPrintf(s);
			}
		}

		if (pev->iuser2 == 4)
			pev->iuser2 = 5;
		if (iDev)
			UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state FADETRANS.\n");
	}
	else if (iState == 5)
	{
		// ---- FADETRANS ---------------------------------------------------
		float flFade;

		// 000e4d29: and ah,45h / cmp ah,1 -> "> 75".
		if (pev->renderamt > 75.0)
		{
			flFade = 3.0;
		}
		// 000e4d59: and ah,45h / cmp ah,1 -> "> 0".
		else if (pev->renderamt > 0.0)
		{
			flFade = 5.0;

			UTIL_MakeVectors(pev->angles);

			int r = RANDOM_LONG(32, 48);
			pev->velocity = pev->velocity + gpGlobals->v_forward * (float)r;

			pev->fuser3 = pev->fuser3 - 7.5;
			// 000e4e44: and ah,45h / cmp ah,1 -> "< -90".
			if (pev->fuser3 < -90.0)
				pev->fuser3 = -90.0;
		}
		else
		{
			pev->rendermode = 5;
			flFade          = 0.0;
			pev->renderamt  = 0.0;
			if (pev->iuser2 == 5)
				pev->iuser2 = 6;
			if (iDev)
				UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state DEATH.\n");
		}

		pev->renderamt = pev->renderamt - flFade;
		NTF_SetController(pBeacon, 0, pev->fuser3);
	}
	else if (iState == 6)
	{
		// ---- DEATH -------------------------------------------------------
		// 000e4ef5: and ah,45h / cmp ah,40h -> "health != 0".
		if (pev->health != 0.0)
		{
			pev->health = -1.0;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pev->origin);
				WRITE_BYTE(21);                     // TE_BEAMCYLINDER
				WRITE_COORD(pev->origin.x);
				WRITE_COORD(pev->origin.y);
				WRITE_COORD(pev->origin.z);
				WRITE_COORD(pev->origin.x);
				WRITE_COORD(pev->origin.y);
				WRITE_COORD(pev->origin.z + 256.0);
				WRITE_SHORT(precached_models[PMDL_XENOBEAM]);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(8);
				WRITE_BYTE(40);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
			MESSAGE_END();
		}
	}
	else if (iState == 0 || iState == 2)
	{
		// ---- MAKEBEAM: probe the ceiling ---------------------------------
		bool bTooLow = false;
		bool bPlace  = false;

		UTIL_MakeVectors(pev->angles);

		Vector vecSrc = pev->origin;
		Vector vecEnd = vecSrc + gpGlobals->v_up * 800.0;

		TraceResult tr;
		UTIL_TraceLine(vecSrc, vecEnd, ignore_monsters, pBeacon, &tr);

		Vector vecHit = tr.vecEndPos;
		int    iCont  = UTIL_PointContents(vecHit);

		int iMul = 1;
		vecHit.z = vecHit.z - 32.0;
		if (UTIL_PointContents(vecHit) != CONTENTS_EMPTY)
			iMul = 5;

		Vector vecPos    = tr.vecEndPos + tr.vecPlaneNormal * (float)iMul * 32.0;
		float  flHeight  = (tr.vecEndPos - vecSrc).Length();

		// 000e3c22 / 000e3c33 / 000e3c48 -- three-way on the trace fraction.
		if (tr.flFraction < 1.0)
		{
			if (flHeight < 256.0)
				bTooLow = true;
			else
				bPlace = true;
		}
		else if (tr.flFraction == 1.0)
		{
			bPlace = true;
		}

		if (iDev > 2)
		{
			char s[256];
			s[0] = 0;
			sprintf(s, "TRANSBEACON: In MAKEBEAM, fraction: %.2f, height: %.2f, Offset: %d, Conts: %d\n",
			        tr.flFraction, flHeight, iMul, iCont);
			UTIL_LogPrintf(s);
			s[0] = 0;
			sprintf(s, "TRANSBEACON: In MAKEBEAM, EndPos: Vector(%d,%d,%d), mod.z: %d\n",
			        (int)tr.vecEndPos.x, (int)tr.vecEndPos.y, (int)tr.vecEndPos.z,
			        (int)vecPos.z);
			UTIL_LogPrintf(s);
		}

		if (bTooLow)
			pev->health = pev->health - 75.0;

		if (bPlace)
		{
			EMIT_SOUND_DYN2(pBeacon, 5, "apache/ap_rotor4.wav", 1.0, 0.8, 0, 100);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pev->origin);
				WRITE_BYTE(0);                      // TE_BEAMPOINTS
				WRITE_COORD(vecSrc.x);
				WRITE_COORD(vecSrc.y);
				WRITE_COORD(vecSrc.z);
				WRITE_COORD(vecPos.x);
				WRITE_COORD(vecPos.y);
				WRITE_COORD(vecPos.z);
				WRITE_SHORT(precached_models[PMDL_XENOBEAM]);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(20);
				WRITE_BYTE(160);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(136);
				WRITE_BYTE(24);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			int iFlare = PRECACHE_MODEL("sprites/xflare1.spr");

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pev->origin);
				WRITE_BYTE(17);                     // TE_SPRITE
				WRITE_COORD(vecPos.x);
				WRITE_COORD(vecPos.y);
				WRITE_COORD(vecPos.z - 2.0);
				WRITE_SHORT(iFlare);
				WRITE_BYTE(7);
				WRITE_BYTE(255);
			MESSAGE_END();

			pev->takedamage = 0;
			pev->origin     = vecPos;
			pev->renderamt  = 0;
			pev->rendermode = 5;
			pev->renderfx   = 0;
			pev->movetype   = 8;                    // MOVETYPE_FOLLOW
			pev->solid      = 0;

			SET_MODEL(pBeacon, "models/neotf/neo_osprey.mdl");

			pev->skin = 2;
			NTF_SetController(pBeacon, 0, pev->fuser3);

			pev->frame     = 0;
			pev->framerate = 1.0;
			pev->sequence  = 0;

			UTIL_SetSize(&pBeacon->v, Vector(-48, -48, -8), Vector(48, 48, 0));
			UTIL_SetOrigin(&pBeacon->v, vecPos);

			pev->iuser3 = 1;
			if (pev->iuser2 == 2)
				pev->iuser2 = 3;
			if (iDev)
				UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state MAKETRANS.\n");
		}
	}

	// ---- LABEL_106: arm the beacon once the owner has walked away -------
	if (pev->flags & FL_ONGROUND)
	{
		Vector d = pev->origin - pev->euser1->v.origin;

		// 000e50e2: bare and ah,45h -> "> 72".
		if (d.Length() > 72.0)
		{
			if (pev->owner)
			{
				pev->owner  = NULL;
				pev->fuser1 = gpGlobals->time + 0.5;
				if (iDev)
					UTIL_LogPrintf("DEBUG: TRANSBEACON: Setting state PING.\n");
				if (!pev->iuser2)
					pev->iuser2 = 1;
			}
		}
	}

	pev->nextthink = gpGlobals->time + RANDOM_FLOAT(0.1, 0.3);
	return 1;
}

// ===========================================================================
// NeoTFSetLeagueCVARS @ 00087e5c
//
// Pins every gameplay cvar to a fixed value by calling NTF_SetCvarLimits with
// min == max.  Reproduced in binary order, including the four cvars that are
// clamped twice with different values (ntf_disk_charges, ntf_max_snarks and
// ntf_saberdisc_charge); the later call wins.
// ===========================================================================
void NeoTFSetLeagueCVARS(void)
{
	NTF_SetCvarLimits("ntf_feature_spychat",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_radar",          1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_flashgren",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_noplayerscores", 1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_sgcamera",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_laserrocket",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_antimissile",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_location",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_meddisp",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_airstrike",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_share_hwguy",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_exclusive",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_flashgren_hurt_team",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_landmine",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_sensormines",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_antigren",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_jetpack",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_teledisk",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_freezethrower",  1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_statusbar",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_shadowring",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_bouncepad",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_samlauncher",    1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_hoverboard",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_mortar",         1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_saberdisc",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_beamladder",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_tripmine",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_airpod",         1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_hudtarget",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_flare",          1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_hlmp3",          1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_powerup",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_multigun",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_teslacoil",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_flamegun",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_grenlaunch",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_rocklaunch",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_lrlaunch",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_crowbarmg",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_displacer",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_biocannon",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_capture_mg",             1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_togglemenu",     1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_custommodels",   1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_voxtime",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_feature_admin",          0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_admintools",     0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_devmode",        0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_share_spy",      0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_funkytrails",    0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_aquaspy",        0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_undisguise",     0.0, 0.0);
	NTF_SetCvarLimits("ntf_logengmsg",              0.0, 0.0);
	NTF_SetCvarLimits("ntf_disabled",               0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_mapweapon",      0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_mappowerup",     0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_glyphs",         0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_tentacle",       0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_barnacle",       0.0, 0.0);
	NTF_SetCvarLimits("ntf_feature_xentree",        0.0, 0.0);
	NTF_SetCvarLimits("ntf_max_remotes",            1.0, 1.0);
	NTF_SetCvarLimits("ntf_apache_ammo",            6.0, 6.0);
	NTF_SetCvarLimits("ntf_max_multiguns",          1.0, 1.0);
	NTF_SetCvarLimits("ntf_max_antimissile",        1.0, 1.0);
	NTF_SetCvarLimits("ntf_max_landmines",          2.0, 2.0);
	NTF_SetCvarLimits("ntf_max_sensormines",        2.0, 2.0);
	NTF_SetCvarLimits("ntf_airstrike_interval",    60.0, 60.0);
	NTF_SetCvarLimits("ntf_flashgren_ammo",         4.0, 4.0);
	NTF_SetCvarLimits("ntf_max_cryogen",            4.0, 4.0);
	NTF_SetCvarLimits("ntf_disk_charges",           4.0, 4.0);
	NTF_SetCvarLimits("ntf_max_snarks",             3.0, 3.0);
	NTF_SetCvarLimits("ntf_saberdisc_charge",      10.0, 10.0);
	NTF_SetCvarLimits("ntf_max_cages",              0.0, 0.0);
	NTF_SetCvarLimits("ntf_mg_armor",              50.0, 50.0);
	NTF_SetCvarLimits("ntf_landmine_armor",        25.0, 25.0);
	NTF_SetCvarLimits("ntf_antigren_armor",       100.0, 100.0);
	NTF_SetCvarLimits("ntf_antimissile_armor",     50.0, 50.0);
	NTF_SetCvarLimits("ntf_sensormine_armor",      25.0, 25.0);
	NTF_SetCvarLimits("ntf_jetpack_armor",         30.0, 30.0);
	NTF_SetCvarLimits("ntf_bouncepad_armor",       50.0, 50.0);
	NTF_SetCvarLimits("ntf_usebounce_armor",       25.0, 25.0);
	NTF_SetCvarLimits("ntf_samlauncher_armor",     75.0, 75.0);
	NTF_SetCvarLimits("ntf_hoverboard_armor",      10.0, 10.0);
	NTF_SetCvarLimits("ntf_hoverboard_armordrain",  3.0, 3.0);
	NTF_SetCvarLimits("ntf_saberdisc_charge",      10.0, 10.0);
	NTF_SetCvarLimits("ntf_snark_armor",           10.0, 10.0);
	NTF_SetCvarLimits("ntf_mortar_armor",          50.0, 50.0);
	NTF_SetCvarLimits("ntf_beamladder_armor",      50.0, 50.0);
	NTF_SetCvarLimits("ntf_airpod_armor",          50.0, 50.0);
	NTF_SetCvarLimits("ntf_cage_armor",          1000.0, 1000.0);
	NTF_SetCvarLimits("ntf_helptype",               2.0, 2.0);
	NTF_SetCvarLimits("ntf_disk_malfunction",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_disk_telefrag",          1.0, 1.0);
	NTF_SetCvarLimits("ntf_ag_destroys_misc",       1.0, 1.0);
	NTF_SetCvarLimits("ntf_shadowring_noflag",      1.0, 1.0);
	NTF_SetCvarLimits("ntf_shadowring_time",       20.0, 20.0);
	NTF_SetCvarLimits("ntf_hoverboard_speed",     300.0, 300.0);
	NTF_SetCvarLimits("ntf_mortar_interval",        3.0, 3.0);
	NTF_SetCvarLimits("ntf_saberdisc_range",      768.0, 768.0);
	NTF_SetCvarLimits("ntf_vox_interval",          60.0, 60.0);
	NTF_SetCvarLimits("ntf_disk_charges",           4.0, 4.0);
	NTF_SetCvarLimits("ntf_max_snarks",             2.0, 2.0);
	NTF_SetCvarLimits("ntf_saberdisc_charge",      10.0, 10.0);
	NTF_SetCvarLimits("ntf_nailgren_fix",           1.0, 1.0);
	NTF_SetCvarLimits("ntf_auth_default",           0.0, 0.0);
	NTF_SetCvarLimits("ntf_old_remotes",            0.0, 0.0);
	NTF_SetCvarLimits("ntf_ag_destroys_ng",         0.0, 0.0);
	NTF_SetCvarLimits("ntf_ag_destroys_missile",    0.0, 0.0);
	NTF_SetCvarLimits("ntf_cage_recage",            0.0, 0.0);
	NTF_SetCvarLimits("ntf_cage_cmdkill",           0.0, 0.0);
	NTF_SetCvarLimits("ntf_cage_torture1",          0.0, 0.0);
	NTF_SetCvarLimits("ntf_cage_torture2",          0.0, 0.0);
	NTF_SetCvarLimits("ntf_cage_torture3",          0.0, 0.0);
	NTF_SetCvarLimits("ntf_llamasounds",            0.0, 0.0);
}
