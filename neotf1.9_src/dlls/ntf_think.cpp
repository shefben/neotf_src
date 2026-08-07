// ===========================================================================
// ntf_think.cpp -- NeoTF 1.9.0 think dispatcher and the think handlers that
// have no other home yet.
//
// Everything here was recovered from NeoTF_i486.so (the unstripped Linux
// build).  NeoTFDispatchThink @ 000f137c is the classname -> handler table
// that TFC's DispatchThink is trampolined into; the eighteen handlers below
// are the ones it calls that did not yet exist anywhere in the tree.
//
// Conventions used throughout:
//   * every `edict + N` in the pseudocode is `pev + (N - 128)`, so e.g.
//     edict+788 == pev->euser1, edict+536 == pev->owner, edict+549 is the
//     second byte of pev->flags (FL_ONGROUND), edict+551 the fourth
//     (FL_KILLME).
//   * float comparison polarity was taken from the x87 status-word mask in
//     the disassembly, NOT from Hex-Rays' rendering.  See the per-site
//     comments where the operator is not obvious.
//   * per-entity state array fields are named against the structs in neotf.h.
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
extern void  NeoTFCageTorture1(edict_t *pEntity);                    // 00090900 NeoTFCageTorture1__FP7edict_s
extern void  NeoTFCageTorture2(edict_t *pEntity);                    // 00090b34 NeoTFCageTorture2__FP7edict_s
extern void  NeoTFCageTorture3(edict_t *pEntity);                    // 00090c1c NeoTFCageTorture3__FP7edict_s
extern void  NeoTFMakeCivilian(edict_t *pEntity);                    // 00090dc4 NeoTFMakeCivilian__FP7edict_s
extern void  NeoTFLlamaRestore(edict_t *pEntity, bool bFlag);        // 00090e80 NeoTFLlamaRestore__FP7edict_sb
extern void  NeoTFDisplayRemoteAmmo(edict_t *pEntity, int iAmmo);    // 0008da64 NeoTFDisplayRemoteAmmo__FP7edict_si
extern bool  NTF_MoveTestTuret(edict_t *pEntity);                    // 000cad28 NTF_MoveTestTuret__FP7edict_s
extern int   UTIL_GetArmorClass(edict_t *pEntity);                   // 0012d15c (defined in neotf.cpp)

// NeoTFIsAlly has two overloads in the binary: NeoTFIsAlly__FP7edict_sT0
// @001126fc (defined in neotf.cpp) and NeoTFIsAlly__Fii @00112738, the
// team-number form NTF_PyroGascanThink uses.  Only the edict form is ported.
extern bool  NeoTFIsAlly(int iTeamA, int iTeamB);                    // 00112738

// NTF_DmgTFCBuilding has TWO overloads; ntf_monsters.h only declares the
// three-argument one.  The five-argument form is
// NTF_DmgTFCBuilding__FP7edict_sfbT0PCc @000c5f3c and is already defined in
// neotf.cpp with `int bGibs`, so the parameter type here matches that.
extern float  NTF_DmgTFCBuilding(edict_t *pEntity, float flDamage, int bGibs,
                                edict_t *pAttacker, const char *pszWeapon);  // 000c5f3c

// ---------------------------------------------------------------------------
// Local prototypes for the eighteen handlers, so NeoTFDispatchThink at the
// bottom of the file can see them all.
// ---------------------------------------------------------------------------
int NTF_AnimTestThink(edict_t *pEntity);
int NTF_HWPowerUpThink(edict_t *pEntity);
int NTF_PyroGascanThink(edict_t *pEntity);
int NTF_RestockThink(edict_t *pEntity);
int NeoTFAirPodThink(edict_t *pEntity);
int NeoTFBouncePadThink(edict_t *pEntity);
int NeoTFDiscoBall2Think(edict_t *pEntity);
int NeoTFDiscoBallThink(edict_t *pEntity);
int NeoTFLLamaCageThink(edict_t *pEntity);
int NeoTFLadderThink(edict_t *pEntity);
int NeoTFMortarMarkerThink(edict_t *pEntity);
int NeoTFMortarThink(edict_t *pEntity);
int NeoTFRemoteThinkElvis(edict_t *pEntity);
int NeoTFRemoteThinkNew(edict_t *pEntity);
int NeoTFRemoteThinkOld(edict_t *pEntity);
int NeoTFSAMGunThink(edict_t *pEntity);
int NeoTFSAMLauncherThink(edict_t *pEntity);
int NeoTFSAMThink(edict_t *pEntity);

// ---------------------------------------------------------------------------
// The blast-entity idiom.  Eight of the handlers destroy themselves by
// spawning a hidden tf_gl_grenade at their own origin with a fixed dmg value
// and then renaming it; TFC's grenade code does the radius damage.  A dmg of
// -5 means "make the explosion harmless" (used when the owner changed team).
// Byte-identical in NeoTFDiscoBallThink, NeoTFDiscoBall2Think,
// NeoTFLLamaCageThink, NeoTFLadderThink, NeoTFBouncePadThink,
// NTF_PyroGascanThink, NeoTFSAMLauncherThink and NeoTFSAMThink.
// ---------------------------------------------------------------------------
static edict_t *NTF_SpawnThinkBlast(const Vector &vecOrigin, float flDmg,
                                    edict_t *pOwner, const char *pszClassname)
{
	edict_t *pBlast = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));

	if (FNullEnt(pBlast))
		return NULL;

	m_DispatchSpawn(pBlast);
	pBlast->v.origin = vecOrigin;
	pBlast->v.velocity = Vector(0, 0, 0);
	pBlast->v.dmg = flDmg;
	pBlast->v.owner = pOwner;
	pBlast->v.effects |= EF_NODRAW;
	pBlast->v.nextthink = gpGlobals->time;
	pBlast->v.classname = MAKE_STRING(pszClassname);
	return pBlast;
}

// CBaseEntity::Instance() inlined by GCC as
// `v = pEntity ? pEntity : INDEXENT(0); priv = v->pvPrivateData;`.
static CBaseEntity *NTF_PrivOf(edict_t *pEntity)
{
	edict_t *pEnt = pEntity;

	if (!pEnt)
		pEnt = INDEXENT(0);
	if (!pEnt)
		return NULL;
	return (CBaseEntity *)pEnt->pvPrivateData;
}

// The TFC private-data word at pvPrivateData+0x38 that NTF_AnimTestThink polls
// after every NTF_StudioFrameAdvance -- CBaseAnimating::m_fSequenceFinished.
// Read as a raw offset because the mod does not own that layout; the binary
// dereferences it unguarded at 000c9d1c and friends.
static int NTF_SequenceFinished(CBaseEntity *pPriv)
{
	if (!pPriv)
		return 0;
	return *(int *)((char *)pPriv + 56);
}

// ===========================================================================
// NTF_AnimTestThink  @ 000c943c  (ntf_test_turret)
//
// The "anim test" sentry turret.  pev->iuser2 is the state machine:
//   0 = inert, 1 = idle/search, 2 = active/firing, 3 = scan, 4 = deploy,
//   5 = retire, 6 = death, 7 = death fade.
// pev->iuser3 requests a spin-up, pev->iuser4 requests a spin-down.
// pev->vuser1 is the aim target point, pev->vuser2 the current gun angles.
// ===========================================================================
int NTF_AnimTestThink(edict_t *pEntity)
{
	CBaseEntity *pCSelf = NTF_PrivOf(pEntity);
	Vector       vecCentre = pEntity->v.origin + pEntity->v.view_ofs;
	float        flExtraThink = 0.0;
	char         s[96];

	// health == -1 is the "already dead, waiting to be removed" marker.
	if (pEntity->v.health != -1.0)
	{
		if (pEntity->v.health != pEntity->v.fuser3)
		{
			pEntity->v.fuser3 = pEntity->v.health;
			if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
			{
				float flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 300);

				if (flPct > 0)
				{
					Vector vecGib;

					s[0] = 0;
					sprintf(s, "Sentry Turret Health: %.f%%%%.\n", flPct);
					ClientPrint(pEntity->v.euser1, 1, s);

					vecGib.x = RANDOM_FLOAT(pEntity->v.absmin.x, pEntity->v.absmax.x);
					vecGib.y = RANDOM_FLOAT(pEntity->v.absmin.y, pEntity->v.absmax.y);
					vecGib.z = RANDOM_FLOAT(pEntity->v.origin.z + 48.0, pEntity->v.absmax.z);
					if (RANDOM_FLOAT(0, 1) >= 0.375)
						UTIL_ComputerGibs(vecGib, 352.0, 3, 10.0);
				}
			}
		}

		if (pEntity->v.health <= 999700.0 && !pEntity->v.deadflag)
		{
			pEntity->v.takedamage = 0;
			pEntity->v.health = 999700.12;		// literal from 000c96f4
			pEntity->v.iuser1 = 0;
			pEntity->v.iuser3 = 0;
			pEntity->v.iuser4 = 0;
			if (pEntity->v.iuser2 != 6)
			{
				pEntity->v.dmgtime = gpGlobals->time;
				pEntity->v.iuser2 = 6;
				pEntity->v.deadflag = 1;
				NeoTFTalkEntity(pEntity->v.euser1, (char *)"DEBUG: Setting State: DEATH\n");
			}
		}
	}

	// Owner gone / changed team -> destroy.
	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || NeoTFClientDisconnected(pEntity->v.euser1)
	 || pEntity->v.health <= 999700.0
	 || pEntity->v.team != pEntity->v.euser1->v.team)
	{
		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
		{
			EntInfo2[ENTINDEX(pEntity->v.euser1)].AnimTest--;
			NeoTFTalkEntity(pEntity->v.euser1, (char *)"DEBUG: Killing Turret entity\n");
		}
		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/pl_gun3.wav", 0, 0, SND_STOP, 100);
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	switch (pEntity->v.iuser2)
	{
	case 0:
		break;

	case 1:		// IDLE -- look for someone to shoot.
		{
			NTF_StudioFrameAdvance(pEntity, 0.0);
			if (pEntity->v.enemy && !IsAlive(pEntity->v.enemy))
				pEntity->v.enemy = NULL;
			if (!pEntity->v.enemy)
			{
				CBaseEntity *pClosest = GetClosestEnemy(pCSelf, vecCentre, 1320.0, -1.0, TRUE);

				if (pClosest)
				{
					pEntity->v.enemy = pClosest->pev->pContainingEntity;
					EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/turrspot.wav", 0.5, 0.8, 0, 100);
				}
			}
			if (pEntity->v.enemy && pEntity->v.iuser2 != 4)
			{
				pEntity->v.iuser2 = 4;
				UTIL_SpeakSound(vecCentre, 512, 32, "turret/tu_alert");
			}
		}
		break;

	case 2:		// ACTIVE -- track and fire.
		{
			bool bDone = false;

			NTF_StudioFrameAdvance(pEntity, 0.0);

			if (!pEntity->v.weapons || !pEntity->v.enemy)
			{
				pEntity->v.enemy = NULL;
				pEntity->v.fuser2 = gpGlobals->time + 15.0;
				if (pEntity->v.iuser2 != 3)
					pEntity->v.iuser2 = 3;
				bDone = true;
			}

			if (!bDone && !IsAlive(pEntity->v.enemy))
			{
				// fuser2 == 0 -> re-arm the 0.5s grace timer, else wait it out.
				if (pEntity->v.fuser2 != 0.0)
				{
					if (pEntity->v.fuser2 < gpGlobals->time)
					{
						pEntity->v.enemy = NULL;
						pEntity->v.fuser2 = gpGlobals->time + 15.0;
						if (pEntity->v.iuser2 != 3)
							pEntity->v.iuser2 = 3;
						bDone = true;
					}
				}
				else
				{
					pEntity->v.fuser2 = gpGlobals->time + 0.5;
				}
			}

			if (!bDone)
			{
				Vector vecGun = pEntity->v.origin + pEntity->v.view_ofs;
				Vector vecTarget = pEntity->v.enemy->v.origin;
				Vector vecDelta;
				Vector vecAngles;
				float  flDist;
				bool   bVisible;

				bVisible = FBoxVisible(pEntity, pEntity->v.enemy, vecTarget, 0.0) ? true : false;
				vecDelta = vecTarget - vecGun;
				flDist = vecDelta.Length();
				vecAngles = UTIL_VecToAngles(vecDelta);

				if (bVisible && flDist <= 1320.0)
				{
					pEntity->v.vuser1 = vecTarget;
				}
				else
				{
					if (pEntity->v.fuser2 != 0.0)
					{
						if (pEntity->v.fuser2 < gpGlobals->time)
						{
							pEntity->v.enemy = NULL;
							pEntity->v.fuser2 = gpGlobals->time + 15.0;
							if (pEntity->v.iuser2 != 3)
								pEntity->v.iuser2 = 3;
							bDone = true;
						}
					}
					else
					{
						pEntity->v.fuser2 = gpGlobals->time + 0.5;
					}
					bVisible = false;
				}

				if (!bDone)
				{
					Vector vecDir = vecDelta;
					float  flLen = vecDelta.Length();
					float  flDot;

					UTIL_MakeAimVectors(pEntity->v.vuser2);

					if (flLen != 0.0)
						vecDir = vecDelta * (1.0 / flLen);
					else
						vecDir = Vector(0, 0, 1);

					flDot = vecDir.x * gpGlobals->v_forward.x
					      + vecDir.y * gpGlobals->v_forward.y
					      + vecDir.z * gpGlobals->v_forward.z;

					if (pEntity->v.weaponanim
					 && (!(flDot < 0.866) || pEntity->v.impulse))
					{
						Vector vecSrc, vecAtt;

						// GET_ATTACHMENT(pEntity, 0, vecSrc, vecAtt)
						(*g_engfuncs.pfnGetAttachment)(pEntity, 0, vecSrc, vecAtt);
						SetTurretAnim(pEntity, 1);
						if (RANDOM_FLOAT(0, 1) >= 0.375)
							EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/pl_gun3.wav", 1.0, 0.8, 0, 100);

						// 000c9f64 really does pass the UNNORMALISED delta as
						// vecDirShooting (ebp-0x74), not the unit vector it
						// computed into ebp-0x5c a few lines earlier.
						NTF_FireBullets(pEntity, 1, vecSrc, vecDelta,
						                Vector(0.13053, 0.13053, 0.13053),
						                1320.0, 7, 1, 4,
						                pEntity->v.euser1, "ntf_turret");

						if (pEntity->v.fuser1 < gpGlobals->time)
						{
							Vector vecLead = pEntity->v.enemy->v.origin
							               + pEntity->v.enemy->v.velocity * 0.375;
							Vector vecFrom = pEntity->v.origin + pEntity->v.view_ofs;
							Vector vecAim  = vecLead - vecFrom;
							edict_t *pRocket = NTF_SpawnRocket(vecSrc, vecAim, 100, pEntity);

							if (pRocket)
							{
								float flLen2 = vecAim.Length();
								Vector vecUnit;

								pRocket->v.classname = MAKE_STRING("ntf_turret_rpg");
								if (flLen2 != 0.0)
									vecUnit = vecAim * (1.0 / flLen2);
								else
									vecUnit = Vector(0, 0, 1);
								pRocket->v.velocity = vecUnit * 1500.0;
								pRocket->v.angles = UTIL_VecToAngles(vecSrc);
								pRocket->v.euser1 = pEntity->v.euser1;

								EMIT_SOUND_DYN2(pRocket, CHAN_VOICE, "weapons/rocketfire1.wav", 1.0, 0.8, 0, 100);
								MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
									WRITE_BYTE(TE_BEAMFOLLOW);
									WRITE_SHORT(ENTINDEX(pRocket));
									WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
									WRITE_BYTE(10);
									WRITE_BYTE(2);
									WRITE_BYTE(255);
									WRITE_BYTE(255);
									WRITE_BYTE(255);
									WRITE_BYTE(128);
								MESSAGE_END();
							}
							pEntity->v.fuser1 = (float)RANDOM_LONG(2, 4) + gpGlobals->time;
						}
					}
					else
					{
						SetTurretAnim(pEntity, 2);
					}

					if (pEntity->v.impulse && !RANDOM_LONG(0, 9))
					{
						pEntity->v.vuser1.y = RANDOM_FLOAT(0, 360.0);
						pEntity->v.vuser1.x = RANDOM_FLOAT(0, 90.0) - 90.0;
						bDone = true;
					}

					if (!bDone)
					{
						if (bVisible)
						{
							float flYaw = vecAngles.y;
							float flPitch = vecAngles.x;

							if (flYaw > 360.0)
								flYaw -= 360.0;
							if (flYaw < 0.0)
								flYaw += 360.0;
							if (flPitch < -180.0)
								flPitch += 360.0;
							if (flPitch > 180.0)
								flPitch -= 360.0;
							if (flPitch > 90.0)
								flPitch = 90.0;
							else if (flPitch < -60.0)
								flPitch = -60.0;

							pEntity->v.vuser1.y = flYaw;
							pEntity->v.vuser1.x = flPitch;
						}
						pEntity->v.iuser3 = 1;
						NTF_MoveTestTuret(pEntity);
					}
				}
			}
		}
		break;

	case 3:		// SCAN.
		{
			SetTurretAnim(pEntity, 2);
			NTF_StudioFrameAdvance(pEntity, 0.0);
			pEntity->v.fuser4 = gpGlobals->time + 5.0;

			if (pEntity->v.pain_finished <= gpGlobals->time)
			{
				EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "turret/tu_ping.wav", 1.0, 0.8, 0, 100);
				pEntity->v.pain_finished = gpGlobals->time + 1.0;
			}

			if (pEntity->v.enemy && !IsAlive(pEntity->v.enemy))
				pEntity->v.enemy = NULL;
			if (!pEntity->v.enemy)
			{
				CBaseEntity *pClosest = GetClosestEnemy(pCSelf, vecCentre, 1320.0, -1.0, TRUE);

				if (pClosest)
				{
					pEntity->v.enemy = pClosest->pev->pContainingEntity;
					EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/turrspot.wav", 0.5, 0.8, 0, 100);
				}
			}

			if (pEntity->v.enemy)
			{
				pEntity->v.fuser2 = 0;
				pEntity->v.fuser4 = 0;
				if (pEntity->v.iuser2 != 2)
					pEntity->v.iuser2 = 2;
				break;
			}

			if (gpGlobals->time <= pEntity->v.fuser2)
			{
				if (pEntity->v.fuser4 != 0.0 && pEntity->v.fuser4 < gpGlobals->time)
					pEntity->v.iuser4 = 1;
			}
			else
			{
				pEntity->v.fuser2 = 0;
				pEntity->v.fuser4 = 0;
				if (pEntity->v.iuser2 != 5)
					pEntity->v.iuser2 = 5;
			}

			pEntity->v.vuser1.y += pEntity->v.yaw_speed * 0.1;
			if (pEntity->v.vuser1.y >= 360.0)
				pEntity->v.vuser1.y -= 360.0;
			NTF_MoveTestTuret(pEntity);
		}
		break;

	case 4:		// DEPLOY.
		NTF_StudioFrameAdvance(pEntity, 0.0);
		if (pEntity->v.sequence != 3)
		{
			pEntity->v.weapons = 1;
			SetTurretAnim(pEntity, 3);
			UTIL_SpeakSound(vecCentre, 512, 32, "turret/tu_deploy");
		}
		if (NTF_SequenceFinished(pCSelf))
		{
			pEntity->v.vuser2.x = 0;
			pEntity->v.vuser2.y = UTIL_AngleMod(pEntity->v.angles.y);
			SetTurretAnim(pEntity, 2);
			pEntity->v.framerate = 0;
			if (pEntity->v.iuser2 != 3)
				pEntity->v.iuser2 = 3;
		}
		pEntity->v.fuser2 = gpGlobals->time + 15.0;
		break;

	case 5:		// RETIRE.
		pEntity->v.vuser1.x = 0;
		pEntity->v.vuser1.y = pEntity->v.angles.y;
		NTF_StudioFrameAdvance(pEntity, 0.0);
		if (NTF_MoveTestTuret(pEntity))
		{
			SetTurretAnim(pEntity, 2);
		}
		else if (pEntity->v.weaponanim)
		{
			pEntity->v.iuser4 = 1;
		}
		else if (pEntity->v.sequence == 4)
		{
			if (NTF_SequenceFinished(pCSelf))
			{
				NeoTFTalkEntity(pEntity->v.euser1, (char *)"DEBUG: In RETIRE, seq finished\n");
				pEntity->v.fuser2 = 0;
				pEntity->v.weapons = 0;
				SetTurretAnim(pEntity, 0);
				if (pEntity->v.iuser2 != 1)
					pEntity->v.iuser2 = 1;
			}
		}
		else
		{
			SetTurretAnim(pEntity, 4);
			UTIL_SpeakSound(vecCentre, 512, 32, "turret/tu_deploy");
		}
		break;

	case 6:		// DEATH.
		{
			Vector vecAtt, vecAttAng;

			NTF_StudioFrameAdvance(pEntity, 0.0);
			if (pEntity->v.deadflag == 1)
			{
				float flRoll = RANDOM_FLOAT(0, 1);

				pEntity->v.deadflag = 2;
				if (flRoll <= 0.33)
					UTIL_SpeakSound(vecCentre, 256, 32, "turret/tu_die");
				else if (flRoll <= 0.66)
					UTIL_SpeakSound(vecCentre, 256, 32, "turret/tu_die2");
				else
					UTIL_SpeakSound(vecCentre, 256, 32, "turret/tu_die3");

				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/pl_gun3.wav", 0, 0, SND_STOP, 100);
				NTF_SetController(pEntity, 0, 0.0);
				NTF_SetController(pEntity, 1, 0.0);
				SetTurretAnim(pEntity, 5);
				pEntity->v.solid = SOLID_NOT;
				pEntity->v.angles.y = (float)(120 * RANDOM_LONG(0, 2)) + pEntity->v.angles.y;
				UTIL_AngleMod(pEntity->v.angles.y);
			}

			(*g_engfuncs.pfnGetAttachment)(pEntity, 1, vecAtt, vecAttAng);

			if (RANDOM_FLOAT(0, 2.0) + pEntity->v.dmgtime > gpGlobals->time)
			{
				int iSmoke = PRECACHE_MODEL("sprites/steam1.spr");

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(TE_SMOKE);
					WRITE_COORD(RANDOM_FLOAT(-32.0, 32.0) + vecAtt.x);
					WRITE_COORD(RANDOM_FLOAT(-32.0, 32.0) + vecAtt.y);
					WRITE_COORD(vecAtt.z - 32.0);
					WRITE_SHORT(iSmoke);
					WRITE_BYTE(15);
					WRITE_BYTE(8);
				MESSAGE_END();
			}
			if (RANDOM_FLOAT(0, 5.0) + pEntity->v.dmgtime > gpGlobals->time)
				UTIL_Sparks(vecAtt);

			if (NTF_SequenceFinished(pCSelf))
			{
				if (pEntity->v.dmgtime + 5.0 < gpGlobals->time)
				{
					pEntity->v.framerate = 0;
					if (pEntity->v.iuser2 != 7)
					{
						pEntity->v.renderamt = 255.0;
						pEntity->v.rendermode = kRenderTransAdd;
						pEntity->v.renderfx = kRenderFxNone;
						pEntity->v.iuser2 = 7;
						NeoTFTalkEntity(pEntity->v.euser1, (char *)"DEBUG: In DEATH, Setting State: DEATHFADE\n");
					}
				}
			}
		}
		break;

	case 7:		// DEATH FADE.
		if (pEntity->v.renderamt != 0.0)
			pEntity->v.renderamt = pEntity->v.renderamt - 10.0;
		if (0.0 >= pEntity->v.renderamt)
		{
			pEntity->v.renderamt = 0;
			pEntity->v.fuser1 = gpGlobals->time;
			if (pEntity->v.iuser2)
				pEntity->v.iuser2 = 0;
			pEntity->v.health = -1.0;
		}
		break;
	}

	// Spin up.
	if (pEntity->v.iuser3)
	{
		NTF_StudioFrameAdvance(pEntity, 0.0);
		pEntity->v.iuser1 = 0;
		pEntity->v.iuser4 = 0;
		if (!pEntity->v.weaponanim)
		{
			SetTurretAnim(pEntity, 2);
			if (pEntity->v.air_finished != 0.0)
			{
				if (pEntity->v.framerate > 1.0)
				{
					pEntity->v.air_finished = 0;
					pEntity->v.weaponanim = 1;
					if (pEntity->v.iuser2 != 2)
					{
						pEntity->v.iuser3 = 0;
						pEntity->v.iuser2 = 2;
					}
				}
				else
				{
					pEntity->v.framerate = pEntity->v.framerate + 0.075;
				}
			}
			else
			{
				flExtraThink = 2.0;
				UTIL_SpeakSound(vecCentre, 256, 32, "turret/tu_spinup");
				pEntity->v.air_finished = 1.0;
				pEntity->v.framerate = 0.1;
				pEntity->v.fuser1 = gpGlobals->time + 5.0;
			}
		}
		if (pEntity->v.weaponanim)
		{
			pEntity->v.iuser3 = 0;
			if (pEntity->v.iuser2 != 2)
				pEntity->v.iuser2 = 2;
		}
	}

	// Spin down.
	if (pEntity->v.iuser4)
	{
		pEntity->v.iuser1 = 0;
		pEntity->v.iuser3 = 0;
		if (pEntity->v.weaponanim)
		{
			SetTurretAnim(pEntity, 2);
			if (pEntity->v.framerate == 1.0)
			{
				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/pl_gun3.wav", 0, 0, SND_STOP, 100);
				UTIL_SpeakSound(vecCentre, 256, 32, "turret/tu_spindown");
			}
			pEntity->v.framerate = pEntity->v.framerate - 0.02;
			if (pEntity->v.framerate <= 0.0)
			{
				pEntity->v.framerate = 0.0;
				pEntity->v.weaponanim = 0;
				pEntity->v.iuser4 = 0;
			}
		}
	}

	if (pEntity->v.flags & FL_ONGROUND)
	{
		if (pEntity->v.owner)
		{
			if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() >= 64.0)
				pEntity->v.owner = NULL;
		}
		else if (!pEntity->v.deadflag && !pEntity->v.iuser2)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/turrset.wav", 0.5, 0.8, 0, 100);
			pEntity->v.iuser2 = 1;
			NeoTFTalkEntity(pEntity->v.euser1, (char *)"DEBUG: Setting State: IDLE\n");
		}
	}

	pEntity->v.nextthink = flExtraThink + gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NTF_HWPowerUpThink  @ 000ce978  (ntf_hw_powerup)
//
// The HWGuy-dropped powerup backpack.  pev->euser1 is the HWGuy who made it,
// pev->euser2 the player currently carrying it, pev->iuser1 the playerclass
// the carrier must still be, pev->iuser2 the "discarded" flag,
// pev->fuser1 the lifetime deadline and pev->fuser2 the per-class restock gate.
// ===========================================================================
int NTF_HWPowerUpThink(edict_t *pEntity)
{
	Vector vecBOrigin = VecBModelOrigin(pEntity);

	if (UTIL_PointContents(vecBOrigin) == CONTENTS_SOLID)
		pEntity->v.health = pEntity->v.health - 1.0;

	// Drop the carrier if he is no longer eligible.
	if (pEntity->v.euser2)
	{
		edict_t *pCarrier = pEntity->v.euser2;

		if (FNullEnt(pCarrier)
		 || pCarrier->free
		 || NeoTFClientDisconnected(pCarrier)
		 || !pCarrier->v.playerclass
		 || pCarrier->v.health < 1.0
		 || (pCarrier->v.deadflag && !NeoTFIsFeignedSpy(pCarrier))
		 || pEntity->v.iuser1 != pCarrier->v.playerclass
		 || NeoTFGetIFF(pEntity, pCarrier) == 3)
		{
			pEntity->v.euser2 = NULL;
			pEntity->v.health = -1.0;
		}
	}

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || NeoTFClientDisconnected(pEntity->v.euser1)
	 || pEntity->v.euser1->v.playerclass != CLASS_HWGUY
	 || pEntity->v.euser1->v.team != pEntity->v.team
	 || pEntity->v.iuser2
	 || pEntity->v.fuser1 <= gpGlobals->time
	 || pEntity->v.health <= 999990.0)
	{
		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
		{
			if (EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp > 0)
				EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp--;
			NeoTFLogTriggerCommand(pEntity->v.euser1, (char *)"ntf_returned_powerup", pEntity->v.euser1);
			NeoTFTalkEntity(pEntity->v.euser1, (char *)"> Your PowerUp was returned.\n");
		}

		if (!FNullEnt(pEntity->v.euser2) && !pEntity->v.euser2->free)
		{
			if (pEntity->v.iuser2)
			{
				// Thrown away by the carrier: toss the battery model out.
				int    iModel = PRECACHE_MODEL("models/w_battery.mdl");
				Vector vecSrc;
				Vector vecEnd;

				UTIL_MakeVectors(pEntity->v.euser2->v.v_angle);
				vecSrc = pEntity->v.euser2->v.velocity * 0.75;
				vecEnd = vecSrc + gpGlobals->v_forward * 256.0;

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(TE_MODEL);
					WRITE_COORD(pEntity->v.euser2->v.origin.x);
					WRITE_COORD(pEntity->v.euser2->v.origin.y);
					WRITE_COORD(pEntity->v.euser2->v.origin.z);
					WRITE_COORD(vecEnd.x);
					WRITE_COORD(vecEnd.y);
					WRITE_COORD(vecEnd.z);
					WRITE_ANGLE((float)RANDOM_LONG(-120, 120));
					WRITE_SHORT(iModel);
					WRITE_BYTE(0);
					WRITE_BYTE(20);
				MESSAGE_END();
				NeoTFTalkEntity(pEntity->v.euser2, (char *)"> You discarded your PowerUp.\n");
			}
			else
			{
				NeoTFTalkEntity(pEntity->v.euser2, (char *)"> Your PowerUp has expired.\n");
			}
		}

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (pEntity->v.euser2 && !pEntity->v.owner)
	{
		edict_t *pCarrier = pEntity->v.euser2;
		int      iIndex   = ENTINDEX(pCarrier);
		// CurrAmmo[][] holds TFC's cached ammo counts.  The four slots the
		// powerup reads have no recovered names -- indices only.
		int      iAmmoA   = CurrAmmo[iIndex][1];
		int      iAmmoB   = CurrAmmo[iIndex][2];
		int      iAmmoC   = CurrAmmo[iIndex][4];
		int      iAmmoD   = CurrAmmo[iIndex][33];
		infotfgoal_t itg;

		switch (pCarrier->v.playerclass)
		{
		case CLASS_SCOUT:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				NTF_Init_ITG(&itg);
				itg.wait = 30.0;
				itg.super_damage_finished = 5.0;
				itg.goal_activation = 0;
				itg.goal_effects = 1;
				itg.goal_result = 1;
				strcpy(itg.message, "PowerUp:\nYou have Mini QUAD!!");
				strcpy(itg.noise, "items/damage2.wav");
				NTF_SetUseITG(pCarrier, itg, true);
				SERVER_PRINT("DEBUG POWERUP: Scout Quad.\n");
				pEntity->v.fuser2 = gpGlobals->time + 15.0;
			}
			break;

		case CLASS_SNIPER:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				int iMax = (int)NTF_SetCvarLimits("ntf_flashgren_ammo", 0.0, 4.0);

				if (iMax && EntInfo[iIndex].UsedFlashGren > 0)
				{
					CurrAmmo[iIndex][37] = CurrAmmo[iIndex][33];
					CurrAmmo[iIndex][33] = iMax;
					EntInfo[iIndex].UsedFlashGren = 0;
					// EntBool byte 13 -- neotf.h has no recovered name for it
					// (it is shared with NTF_RestockTouch / NeoTFFlashGren).
					EntBool[iIndex].unk_13 = 0;
					EMIT_SOUND_DYN2(pCarrier, CHAN_ITEM, "weapons/scock1.wav", 1.0, 0.8, 0, 100);
					pEntity->v.fuser2 = gpGlobals->time + 15.0;
					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdHudText, NULL, pCarrier);
						WRITE_STRING("PowerUp:\nRestocking Flashgrens!!");
					MESSAGE_END();
				}
			}
			break;

		case CLASS_SOLDIER:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				if (iAmmoA <= 99 || iAmmoC <= 49)
				{
					NTF_Init_ITG(&itg);
					itg.wait = 30.0;
					itg.ammo_shells = 10;
					itg.ammo_rockets = 5;
					itg.goal_activation = 0;
					itg.goal_effects = 1;
					itg.goal_result = 1;
					strcpy(itg.message, "PowerUp:\nRestocking Ammo!!");
					strcpy(itg.noise, "items/ammopickup2.wav");
					NTF_SetUseITG(pCarrier, itg, true);
					SERVER_PRINT("DEBUG POWERUP: Soldier Ammo restock.\n");
				}
				pEntity->v.fuser2 = gpGlobals->time + 5.0;
			}
			break;

		case CLASS_DEMOMAN:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				NTF_Init_ITG(&itg);
				itg.wait = 30.0;
				itg.ammo_detpack = 1;
				itg.goal_activation = 0;
				itg.goal_effects = 1;
				itg.goal_result = 1;
				strcpy(itg.message, "PowerUp:\nRestocking Detpack!!");
				strcpy(itg.noise, "weapons/scock1.wav");
				NTF_SetUseITG(pCarrier, itg, true);
				SERVER_PRINT("DEBUG POWERUP: Demo Detpack restock.\n");
				pEntity->v.fuser2 = gpGlobals->time + 45.0;
			}
			break;

		case CLASS_MEDIC:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				if (iAmmoD <= 2)
				{
					NTF_Init_ITG(&itg);
					itg.wait = 30.0;
					itg.no_grenades_2 = 1;
					itg.goal_activation = 0;
					itg.goal_effects = 1;
					itg.goal_result = 1;
					strcpy(itg.message, "PowerUp:\nRestocking Conc Grenade!!");
					strcpy(itg.noise, "weapons/scock1.wav");
					NTF_SetUseITG(pCarrier, itg, true);
					SERVER_PRINT("DEBUG POWERUP: Medic Conc restock.\n");
				}
				pEntity->v.fuser2 = gpGlobals->time + 15.0;
			}
			break;

		case CLASS_HWGUY:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				if (iAmmoA <= 199)
				{
					NTF_Init_ITG(&itg);
					itg.wait = 30.0;
					itg.ammo_shells = 15;
					itg.goal_activation = 0;
					itg.goal_effects = 1;
					itg.goal_result = 1;
					strcpy(itg.message, "PowerUp:\nRestocking Shells!!");
					strcpy(itg.noise, "items/ammopickup2.wav");
					NTF_SetUseITG(pCarrier, itg, true);
					SERVER_PRINT("DEBUG POWERUP: HWGuy shell ammo restock.\n");
				}
				pEntity->v.fuser2 = gpGlobals->time + 10.0;
			}
			break;

		case CLASS_PYRO:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				if (iAmmoB <= 199 || iAmmoC <= 19)
				{
					NTF_Init_ITG(&itg);
					itg.wait = 30.0;
					itg.ammo_cells = 15;
					itg.ammo_rockets = 2;
					itg.goal_activation = 0;
					itg.goal_effects = 1;
					itg.goal_result = 1;
					strcpy(itg.message, "PowerUp:\nRestocking FT/IC Ammo!!");
					strcpy(itg.noise, "weapons/flmfire2.wav");
					NTF_SetUseITG(pCarrier, itg, true);
					SERVER_PRINT("DEBUG POWERUP: Pyro ammo restock.\n");
				}
				pEntity->v.fuser2 = gpGlobals->time + 5.0;
			}
			break;

		case CLASS_SPY:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				NTF_PlayerMaxHeal(pCarrier, 5.0);
				pEntity->v.fuser2 = gpGlobals->time + 2.0;
			}
			break;

		case CLASS_ENGINEER:
			if (pEntity->v.fuser2 <= gpGlobals->time)
			{
				if (iAmmoB <= 199)
				{
					NTF_Init_ITG(&itg);
					itg.wait = 30.0;
					itg.ammo_cells = 25;
					itg.goal_activation = 0;
					itg.goal_effects = 1;
					itg.goal_result = 1;
					strcpy(itg.message, "PowerUp:\nRestocking Cells!!");
					strcpy(itg.noise, "items/ammopickup2.wav");
					NTF_SetUseITG(pCarrier, itg, true);
					SERVER_PRINT("DEBUG POWERUP: Engineer Cell restock.\n");
				}
				pEntity->v.fuser2 = gpGlobals->time + 5.0;
			}
			break;

		case CLASS_CIVILIAN:
			// Only while not caged, and only on jump+duck with duck time left.
			if (EntTimes[iIndex].LlamaTime == 0.0
			 && pEntity->v.fuser2 <= gpGlobals->time)
			{
				if ((pCarrier->v.button & (IN_JUMP | IN_DUCK)) == (IN_JUMP | IN_DUCK)
				 && pCarrier->v.flDuckTime > 0)
				{
					if (pCarrier->v.velocity.Length() > 50.0)
					{
						pCarrier->v.punchangle.x = -5.0;
						UTIL_MakeVectors(pCarrier->v.v_angle);
						pCarrier->v.velocity.x = gpGlobals->v_forward.x * 350.0 * 1.6;
						pCarrier->v.velocity.y = 1.6 * (350.0 * gpGlobals->v_forward.y);
						if (pCarrier->v.v_angle.x >= -60.0)
						{
							pCarrier->v.velocity.z = sqrt(89600.0);
							SERVER_PRINT("DEBUG POWERUP: Civilian Long Jump.\n");
						}
						else
						{
							pCarrier->v.velocity.z = sqrt(537600.0);
							SERVER_PRINT("DEBUG POWERUP: Civilian High Jump.\n");
						}
						EMIT_SOUND_DYN2(pCarrier, CHAN_VOICE, "doors/aliendoor3.wav", 1.0, 0.8, 0, 100);
						pEntity->v.fuser2 = gpGlobals->time + 2.0;
						MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pCarrier);
							WRITE_STRING("item_longjump");
						MESSAGE_END();
					}
				}
			}
			break;

		default:
			break;
		}
	}

	if (pEntity->v.flags & FL_ONGROUND)
	{
		if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() > 72.0)
			pEntity->v.owner = NULL;
	}

	pEntity->v.nextthink = RANDOM_FLOAT(0.1, 0.15) + gpGlobals->time;
	return 1;
}

// ===========================================================================
// NTF_PyroGascanThink  @ 000d96ac  (ntf_gascan)
//
// The pyro's gas can.  pev->iuser2 is the state (0 = unplaced, 1 = armed,
// 2 = ignited, 3 = burning, 4 = spent), pev->iuser3 the "explode on death"
// flag, pev->fuser1 the lifetime, pev->fuser2 the state timer and
// pev->dmgtime the per-tick flame timer.
// ===========================================================================
int NTF_PyroGascanThink(edict_t *pEntity)
{
	bool bWrongTeam;

	if (UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 10.0;

	if (pEntity->v.fuser1 <= gpGlobals->time)
		pEntity->v.health = -1.0;

	// 000d9773 reads euser1->v.team before validating euser1; guarded here.
	bWrongTeam = !FNullEnt(pEntity->v.euser1)
	          && (pEntity->v.team != pEntity->v.euser1->v.team);

	if (!FNullEnt(pEntity->v.euser1)
	 && !pEntity->v.euser1->free
	 && pEntity->v.health > 999950.0
	 && !NeoTFClientDisconnected(pEntity->v.euser1)
	 && !bWrongTeam
	 && pEntity->v.euser1->v.playerclass == CLASS_PYRO)
	{
		// The owner walked away from a can he was still holding.
		if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() > 64.0
		 && pEntity->v.owner)
		{
			pEntity->v.owner = NULL;
			if (!pEntity->v.iuser2)
			{
				pEntity->v.iuser2 = 1;
				SERVER_PRINT(UTIL_VarArgs("DEBUG: GASCAN#%d, Setting state: Idle.\n", ENTINDEX(pEntity)));
			}
		}

		if (pEntity->v.iuser2)
		{
			switch (pEntity->v.iuser2)
			{
			case 1:		// armed -- wait for a friendly IC rocket to land on it
				{
					CBaseEntity *pRocket = NULL;

					NeoTFEmpDetMine(pEntity);
					pEntity->v.vuser1 = pEntity->v.origin + Vector(-96, -96, -8);
					pEntity->v.vuser2 = pEntity->v.origin + Vector(96, 96, 64);

					while ((pRocket = UTIL_FindEntityByClassname(pRocket, "tf_rpg_rocket")) != NULL)
					{
						Vector vecMe = VecBModelOrigin(pEntity);

						if ((vecMe - pRocket->pev->origin).Length() <= 72.0)
						{
							edict_t *pRocketOwner = pRocket->pev->owner;

							if (pRocketOwner
							 && pRocketOwner->v.playerclass == CLASS_PYRO
							 && !pRocket->pev->iuser1)
							{
								pRocket->pev->iuser1 = 1;
								pEntity->v.iuser1 = 1;
								pEntity->v.iuser2 = 2;
								pEntity->v.fuser2 = gpGlobals->time + 0.5;
								EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/flmfire2.wav", 1.0, 0.8, 0, 100);
								SERVER_PRINT(UTIL_VarArgs("DEBUG: GASCAN#%d: IC Ignition.\n", ENTINDEX(pEntity)));
								m_DispatchTouch(pRocket->pev->pContainingEntity, INDEXENT(0));
							}
						}
					}
				}
				break;

			case 2:		// ignition delay
				if (pEntity->v.fuser2 != 0.0 && pEntity->v.fuser2 <= gpGlobals->time)
				{
					pEntity->v.iuser2 = 3;
					pEntity->v.fuser2 = gpGlobals->time + 10.0;
					pEntity->v.takedamage = 0;
					pEntity->v.dmgtime = gpGlobals->time + 0.1;
					pEntity->v.rendermode = kRenderTransAdd;
					pEntity->v.renderfx = kRenderFxHologram;
					pEntity->v.renderamt = 245.0;
					SERVER_PRINT(UTIL_VarArgs("DEBUG: GASCAN#%d, Setting state: Burn.\n", ENTINDEX(pEntity)));
				}
				if (!(pEntity->v.flags & FL_ONGROUND))
					DROP_TO_FLOOR(pEntity);
				break;

			case 3:		// burning
				if (pEntity->v.dmgtime != 0.0 && pEntity->v.dmgtime <= gpGlobals->time)
				{
					int    iFlame = PRECACHE_MODEL("sprites/playerflame.spr");
					Vector vecFire = VecBModelOrigin(pEntity);

					MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecFire);
						WRITE_BYTE(TE_FIREFIELD);
						WRITE_COORD(vecFire.x);
						WRITE_COORD(vecFire.y);
						WRITE_COORD(vecFire.z);
						WRITE_SHORT(128);
						WRITE_SHORT(iFlame);
						WRITE_BYTE(16);
						WRITE_BYTE(22);
						WRITE_BYTE(6);
					MESSAGE_END();
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "ambience/flameburst1.wav", 1.0, 0.8, 0, 100);
					pEntity->v.dmgtime = gpGlobals->time + 3.0;
				}

				if (pEntity->v.fuser2 == 0.0 || pEntity->v.fuser2 > gpGlobals->time)
				{
					CBaseEntity *pList[32];
					CBaseEntity *pSelf = NTF_PrivOf(pEntity);
					Vector       vecFwd, vecRight, vecUp;
					int          iCount;
					int          i;

					pEntity->v.absmin = pEntity->v.origin + Vector(-96, -96, -8);
					pEntity->v.absmax = pEntity->v.origin + Vector(96, 96, 64);

					iCount = UTIL_EntitiesInBox(pList, 32, pEntity->v.absmin, pEntity->v.absmax, 40);
					// ANGLE_VECTORS(pev->angles, forward, NULL, up)
					(*g_engfuncs.pfnAngleVectors)(pEntity->v.angles, vecFwd, NULL, vecUp);

					for (i = 0; i < iCount; i++)
					{
						CBaseEntity *pVictim = pList[i];
						Vector       vecMe;

						if (pVictim == pSelf)
							continue;

						vecMe = VecBModelOrigin(pEntity);
						if (!FVisible(vecMe, pVictim->pev->pContainingEntity))
							continue;

						if (NeoTFIsPlayer(pVictim->pev->pContainingEntity))
						{
							if ((!pVictim->pev->deadflag
							     || NeoTFIsFeignedSpy(pVictim->pev->pContainingEntity))
							 && pVictim->pev->team
							 && (NeoTFGetIFF(pVictim->pev->pContainingEntity, pEntity->v.euser1) == 3
							  || pVictim->pev->pContainingEntity == pEntity->v.euser1))
							{
								float flLeft = NeoTFGetPlayerDamage(pVictim->pev->pContainingEntity,
								                                   25.0, 1, 1, 0);

								if (flLeft != -1.0)
								{
									pVictim->pev->punchangle = Vector(15.0, 0.0, -5.0);
									pVictim->pev->velocity.x += vecFwd.x * 50.0 + vecUp.x * 25.0;
									pVictim->pev->velocity.y += vecFwd.y * 50.0 + vecUp.y * 25.0;
									pVictim->pev->velocity.z += vecFwd.z * 50.0 + vecUp.z * 25.0;
								}
								else
								{
									NTF_KillPlayer(pVictim->pev->pContainingEntity,
									               pEntity->v.euser1, "ntf_gascan_flames");
								}
							}
						}
						else
						{
							edict_t *pEnt = pVictim->pev->pContainingEntity;

							if (FStrEq(STRING(pEnt->v.classname), "building_sentrygun")
							 || FStrEq(STRING(pEnt->v.classname), "building_teleporter"))
							{
								if (pEntity->v.team)
								{
									int iSGTeam = NeoTFGetSGTeam(pEnt);

									if (iSGTeam != pEntity->v.team
									 && !NeoTFIsAlly(iSGTeam, pEntity->v.team))
										NTF_DmgTFCBuilding(pEnt, 25.0, 1, pEntity->v.euser1, "");
								}
								else
								{
									NTF_DmgTFCBuilding(pEnt, 25.0, 1);
								}
							}
							else
							{
								int iIFF   = NeoTFGetIFF(pEnt, pEntity->v.euser1);
								int iClass = NTF_Classify(pEnt);

								if (iClass && iClass <= 25 && iIFF == 3)
									pVictim->pev->health = pVictim->pev->health - 25.0;
							}
						}
					}
				}
				else
				{
					pEntity->v.fuser2 = 0.0;
					pEntity->v.iuser2 = 4;
				}
				break;

			case 4:		// spent
				if (pEntity->v.health != 0.0)
				{
					pEntity->v.iuser3 = 0;
					pEntity->v.health = -1.0;
				}
				break;
			}
		}

		pEntity->v.nextthink = RANDOM_FLOAT(0.1, 0.15) + gpGlobals->time;
		return 1;
	}

	// Teardown.
	if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
	{
		if (EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp > 0)
			EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp--;
		NeoTFLogTriggerCommand(pEntity->v.euser1, (char *)"ntf_destroyed_gascan", pEntity->v.euser1);
		NeoTFTalkEntity(pEntity->v.euser1, (char *)"> Your GasCan was destroyed.\n");
	}

	if (pEntity->v.iuser3)
	{
		edict_t *pBlast = NTF_SpawnThinkBlast(pEntity->v.origin,
		                                      bWrongTeam ? -5.0f : 50.0f,
		                                      pEntity->v.euser1,
		                                      "ntf_gascan_blast");

		if (pBlast)
		{
			MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
				WRITE_BYTE(TE_EXPLOSION);
				WRITE_COORD(pBlast->v.origin.x);
				WRITE_COORD(pBlast->v.origin.y);
				WRITE_COORD(pBlast->v.origin.z + 56.0);
				WRITE_SHORT(precached_models[PMDL_BLAST]);
				WRITE_BYTE(40);
				WRITE_BYTE(30);
				WRITE_BYTE(12);
			MESSAGE_END();
		}
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NTF_RestockThink  @ 000e2b24  (ntf_restock)
//
// The floating restock pickup.  It spins while visible and pops back with a
// charge sound when it comes out of EF_NODRAW.
// ===========================================================================
int NTF_RestockThink(edict_t *pEntity)
{
	if (pEntity->v.health > 999990.0)
	{
		if (!(pEntity->v.effects & EF_NODRAW))
		{
			pEntity->v.avelocity.x = 0;
			pEntity->v.avelocity.y = 180.0;
		}
		else
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "items/suitchargeok1.wav", 1.0, 0.8, 0, 150);
			// 000e2bd8: `and al,0x7d` then `or al,2` -- clears EF_NODRAW and
			// EF_MUZZLEFLASH out of the low byte, then re-sets EF_MUZZLEFLASH.
			pEntity->v.effects = (pEntity->v.effects & ~0x82) | 0x02;
			pEntity->v.avelocity.x = 0;
			pEntity->v.avelocity.y = 0;
		}
		pEntity->v.avelocity.z = 0;
		pEntity->v.nextthink = RANDOM_FLOAT(1.1, 2.4) + gpGlobals->time;
		return 1;
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFAirPodThink  @ 000c3800  (ntf_airpod)
//
// The HWGuy air pod the rider straddles.  pev->owner is the rider,
// pev->euser1 the pod's owner (they are the same player in practice; the
// binary uses both slots and this port keeps that split).
// pev->iuser3 counts think ticks for the hiss, pev->iuser4 the "attachment
// spawned" flag, pev->fuser1 the armour drain timer, pev->fuser2 the
// "grounded" timer, pev->fuser3 the model re-attach timer and pev->fuser4 the
// last-reported health.  pev->vuser1 is the last downward trace endpoint.
// ===========================================================================
int NeoTFAirPodThink(edict_t *pEntity)
{
	edict_t *pRider = pEntity->v.owner;
	edict_t *pOwner = pEntity->v.euser1;
	TraceResult tr;
	float    flPitch = 0.0;
	float    flMaxSpeed;
	char     s[80];

	if (pEntity->v.fuser2 == 0.0)
		pEntity->v.origin = pRider->v.origin + Vector(0, 0, 40);

	if (NeoTFIsFlagCarrier(pRider) || pRider->v.armorvalue < 5.0)
		pEntity->v.health = -1.0;

	if (FNullEnt(pRider)
	 || pRider->free
	 || FNullEnt(pOwner)
	 || pEntity->v.iuser2
	 || pOwner->v.playerclass != CLASS_HWGUY
	 || pEntity->v.health <= 999900.0
	 || pEntity->v.team != pOwner->v.team
	 || pRider->v.waterlevel > 1
	 || pRider->v.deadflag)
	{
		if (FNullEnt(pRider) || pRider->free || FNullEnt(pOwner))
		{
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		pOwner->v.movetype = MOVETYPE_WALK;
		pOwner->v.gravity = 1.0;
		EntBool[ENTINDEX(pOwner)].AirPodOut = 0;
		EMIT_SOUND_DYN2(pRider, CHAN_ITEM, "items/airtank1.wav", 0, 0, SND_STOP, 100);
		if (IsAlive(pRider))
			NeoTFExecClientCommand(pRider, (char *)"speak ambience/steamburst1;");

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pRider);
			WRITE_BYTE(0);
			WRITE_STRING("item_longjump");
			switch (pOwner->v.team)
			{
			case 1:  WRITE_BYTE(0);   WRITE_BYTE(32);  WRITE_BYTE(255); break;
			case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
			case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
			case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
			default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
			}
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_KILLPLAYERATTACHMENTS);
			WRITE_BYTE(ENTINDEX(pRider));
		MESSAGE_END();

		UTIL_BloodDrips(pEntity->v.vuser1, g_vecZero, 195, 80);
		if (!pEntity->v.iuser2)
		{
			NeoTFTalkEntity(pRider, (char *)"> Your Airpod was deflated.\n");
			NeoTFLogTriggerCommand(pRider, (char *)"ntf_destroyed_airpod", pRider);
		}

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (pEntity->v.fuser1 <= gpGlobals->time)
	{
		if (pOwner->v.armorvalue >= 5.0)
			pOwner->v.armorvalue = pOwner->v.armorvalue - 5.0;
		else
			pOwner->v.armorvalue = 0;
		pEntity->v.fuser1 = gpGlobals->time + 1.0;
	}

	if (pEntity->v.iuser3 == 10 * (pEntity->v.iuser3 / 10))
	{
		if (pEntity->v.health != pEntity->v.fuser4)
		{
			float flPct;

			pEntity->v.fuser4 = pEntity->v.health;
			flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 100);
			if (flPct > 0)
			{
				s[0] = 0;
				sprintf(s, "AirPod Health: %.f%%%%.\n", flPct);
				ClientPrint(pRider, 1, s);
				UTIL_BloodDrips(pEntity->v.vuser1, g_vecZero, 195, 80);
			}
		}
		if (!pEntity->v.solid)
			pEntity->v.solid = SOLID_SLIDEBOX;
	}

	if (pEntity->v.iuser3 == 30)
	{
		EMIT_SOUND_DYN2(pRider, CHAN_ITEM, "items/airtank1.wav", 1.0, 0.8, 0, 100);
		pEntity->v.iuser3 = 0;
	}
	else
	{
		pEntity->v.iuser3++;
	}

	UTIL_MakeVectors(pRider->v.angles);
	UTIL_MakeVectors(pRider->v.v_angle);

	{
		Vector vecStart = pRider->v.origin + Vector(0, 0, 40);
		Vector vecEnd   = vecStart + Vector(0, 0, 96);

		UTIL_TraceLine(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);
		if (tr.flFraction < 1.0 || tr.fAllSolid || tr.fStartSolid
		 || UTIL_PointContents(tr.vecEndPos) == CONTENTS_SKY)
			pEntity->v.fuser2 = gpGlobals->time + 1.0;
		pEntity->v.vuser1 = tr.vecEndPos;
	}

	if (pEntity->v.fuser2 > 0.0)
	{
		if (!pEntity->v.iuser4)
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_KILLPLAYERATTACHMENTS);
				WRITE_BYTE(ENTINDEX(pRider));
			MESSAGE_END();
			pEntity->v.iuser4 = 1;
		}
		pEntity->v.renderamt = 96.0;
		pEntity->v.fuser2 = 0;
		pEntity->v.fuser3 = gpGlobals->time + 1.0;
		flPitch = 90;
		pEntity->v.origin = pRider->v.origin;
	}

	if (pEntity->v.iuser4 == 1)
	{
		if (pEntity->v.fuser3 <= gpGlobals->time)
		{
			int iModel;

			pEntity->v.renderamt = 0;
			pEntity->v.rendermode = kRenderTransTexture;
			iModel = PRECACHE_MODEL("models/gasbag.mdl");

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_KILLPLAYERATTACHMENTS);
				WRITE_BYTE(ENTINDEX(pRider));
			MESSAGE_END();
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_PLAYERATTACHMENT);
				WRITE_BYTE(ENTINDEX(pRider));
				WRITE_COORD(16.0);
				WRITE_SHORT(iModel);
				WRITE_SHORT(900);
			MESSAGE_END();

			pEntity->v.iuser4 = 0;
			pEntity->v.fuser3 = gpGlobals->time + 90.0;
		}
	}

	if (pEntity->v.fuser3 <= gpGlobals->time)
	{
		pEntity->v.fuser3 = 0;
		pEntity->v.iuser4 = 1;
	}

	pEntity->v.angles.x = (float)flPitch;
	pEntity->v.angles.y = pRider->v.angles.y;
	pEntity->v.angles.z = 0;
	UTIL_MakeVectors(pEntity->v.angles);

	flMaxSpeed = pRider->v.maxspeed * 1.25;

	if (pRider->v.v_angle.x <= -45.0 && !(pRider->v.button & IN_ATTACK))
	{
		float flBoost = 0.0;

		if (pRider->v.button & IN_FORWARD)
			flBoost = 80.0;
		else if (pRider->v.button & IN_BACK)
			flBoost = -80.0;

		if (flMaxSpeed > pRider->v.velocity.z)
		{
			UTIL_MakeVectors(pRider->v.v_angle);
			pRider->v.velocity = pRider->v.velocity + gpGlobals->v_up * flBoost;
		}
	}
	else if (pRider->v.v_angle.x >= 45.0 && !(pRider->v.button & IN_ATTACK))
	{
		float flBoost = 0.0;

		if (pRider->v.button & IN_FORWARD)
			flBoost = -80.0;
		else if (pRider->v.button & IN_BACK)
			flBoost = 80.0;

		UTIL_MakeVectors(pRider->v.v_angle);
		pRider->v.velocity = pRider->v.velocity + gpGlobals->v_up * flBoost;
	}

	// Airbrake: attack with the "airpod brake" weapon selected.
	if ((pRider->v.button & IN_ATTACK)
	 && EntInfo2[ENTINDEX(pRider)].CurWeapon == 17)
	{
		pRider->v.velocity.x = 0;
		pRider->v.velocity.y = 0;
		UTIL_MakeVectors(pRider->v.velocity);
	}

	if (UTIL_PointContents(pEntity->v.vuser1) == CONTENTS_SKY)
	{
		UTIL_MakeVectors(pRider->v.v_angle);
		pRider->v.velocity = pRider->v.velocity - gpGlobals->v_up * 12.0;
	}

	{
		float flSpeed = sqrt(pRider->v.velocity.x * pRider->v.velocity.x
		                   + pRider->v.velocity.y * pRider->v.velocity.y);

		if (flSpeed > flMaxSpeed)
		{
			float flScale = 0.65 * (flMaxSpeed / flSpeed);

			pRider->v.velocity.x = pRider->v.velocity.x * flScale;
			pRider->v.velocity.y = pRider->v.velocity.y * flScale;
			UTIL_MakeVectors(pRider->v.velocity);
		}
	}

	if (pRider->v.flags & FL_ONGROUND)
		pOwner->v.gravity = 1.0;
	else if (pRider->v.gravity != 0.1)
		pRider->v.gravity = 0.1;

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFBouncePadThink  @ 000b2ff4  (ntf_bouncepad)
//
// The engineer's bounce pad.  EntTimes[owner].NextBouncePad is its power
// budget; pev->fuser1 gates the scan and pev->fuser2 the ring effect.
// ===========================================================================
int NeoTFBouncePadThink(edict_t *pEntity)
{
	int      iArmorCost = (int)NTF_SetCvarLimits("ntf_usebounce_armor", 5.0, 50.0);
	edict_t *pOwner = pEntity->v.euser1;
	int      iOwner;
	Vector   vecPad;
	bool     bWrongTeam;

	NeoTFEmpDetMine(pEntity);

	vecPad = pEntity->v.origin;
	vecPad.z += 2.0;
	UTIL_MakeVectors(vecPad);

	if (UTIL_PointContents(vecPad) == CONTENTS_SOLID || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 30.0;

	if (FNullEnt(pOwner))
	{
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	iOwner = ENTINDEX(pOwner);

	if (EntTimes[iOwner].NextBouncePad - gpGlobals->time <= 3.1
	 && EntTimes[iOwner].NextBouncePad - gpGlobals->time >= 3.0)
		NeoTFTalkEntity(pOwner, (char *)"> Warning: Bounce Pad Power Depleted!!\n");

	if (pEntity->v.fuser1 < gpGlobals->time)
	{
		CBaseEntity *pList = NULL;

		while ((pList = UTIL_FindEntityInSphere(pList, pEntity->v.origin, 1024.0)) != NULL)
		{
			entvars_t *pevOther = pList->pev;

			if (!FStrEq(STRING(pevOther->classname), "player"))
				continue;
			if (pevOther->team != pEntity->v.team || pevOther->deadflag)
				continue;

			// Break a long fall for anyone on the team within 256 units.
			if ((pEntity->v.origin - pevOther->origin).Length() < 256.0)
			{
				int iArmorClass;
				bool bUse = false;

				if (pevOther->velocity.z < -512.0)
				{
					int iDamp = (int)(pevOther->velocity.z * -0.875);

					pevOther->velocity.z = (float)iDamp + pevOther->velocity.z;

					MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pEntity->v.origin);
						WRITE_BYTE(TE_BEAMENTPOINT);
						WRITE_SHORT(ENTINDEX(pevOther->pContainingEntity));
						WRITE_COORD(pEntity->v.origin.x);
						WRITE_COORD(pEntity->v.origin.y);
						WRITE_COORD((float)RANDOM_LONG(12, 44) + pEntity->v.origin.z);
						WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
						WRITE_BYTE(1);
						WRITE_BYTE(10);
						WRITE_BYTE(10);
						WRITE_BYTE(40);
						WRITE_BYTE(0);
						WRITE_BYTE(128);
						WRITE_BYTE(128);
						WRITE_BYTE(128);
						WRITE_BYTE(255);
						WRITE_BYTE(2);
					MESSAGE_END();
				}

				iArmorClass = UTIL_GetArmorClass(pevOther->pContainingEntity);

				if ((pEntity->v.origin - pevOther->origin).Length() < 72.0)
				{
					if ((float)iArmorCost <= pevOther->armorvalue
					 && iArmorClass && iArmorClass <= 2)
						bUse = (NeoTFIsFlagCarrier(pevOther->pContainingEntity) == 0);
				}

				if (bUse)
				{
					if (pEntity->v.fuser2 <= gpGlobals->time)
					{
						MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
							WRITE_BYTE(TE_BEAMTORUS);
							WRITE_COORD(pEntity->v.origin.x);
							WRITE_COORD(pEntity->v.origin.y);
							WRITE_COORD(pEntity->v.origin.z);
							WRITE_COORD(pEntity->v.origin.x);
							WRITE_COORD(pEntity->v.origin.y);
							WRITE_COORD(pEntity->v.origin.z + 72.0);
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
						pEntity->v.fuser2 = gpGlobals->time + 0.5;
					}

					// Jump + duck: big vertical launch, plus a forward kick.
					if ((pevOther->button & (IN_JUMP | IN_DUCK)) == (IN_JUMP | IN_DUCK))
					{
						pevOther->armorvalue = pevOther->armorvalue - (float)iArmorCost;
						pevOther->velocity.z = pevOther->velocity.z + 1024.0;
						if (pevOther->velocity.y > 250.0)
							pevOther->velocity.y = pevOther->velocity.y + 512.0;
						if (pevOther->velocity.y < -250.0)
							pevOther->velocity.y = pevOther->velocity.y - 512.0;
						EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "doors/aliendoor3.wav", 1.0, 0.8, 0, 100);
					}

					// Use: small hop.
					if (pevOther->button & IN_USE)
					{
						pevOther->armorvalue = pevOther->armorvalue - (float)iArmorCost;
						pevOther->velocity.z = pevOther->velocity.z + 819.2;
						EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "doors/doormove2.wav", 1.0, 0.8, 0, 100);
					}
				}
			}
		}
	}

	if (EntTimes[iOwner].NextBouncePad <= gpGlobals->time)
		pEntity->v.health = -1.0;

	bWrongTeam = (pEntity->v.team != pOwner->v.team);

	if (FNullEnt(pOwner)
	 || pOwner->free
	 || bWrongTeam
	 || pEntity->v.health <= 999700.0
	 || pOwner->v.playerclass != CLASS_ENGINEER)
	{
		EntInfo2[ENTINDEX(pOwner)].UsedBouncePad--;
		NTF_SpawnThinkBlast(pEntity->v.origin, bWrongTeam ? -5.0f : 125.0f,
		                    pOwner, "ntf_bouncepad_detonation");
		pEntity->v.flags |= FL_KILLME;
		if (!FNullEnt(pOwner) && !pOwner->free)
		{
			NeoTFTalkEntity(pOwner, (char *)"> Your Bounce pad was destroyed.\n");
			NeoTFLogTriggerCommand(pOwner, (char *)"ntf_destroyed_bouncepad", pOwner);
		}
	}

	if (pEntity->v.flags & FL_ONGROUND)
	{
		if ((pEntity->v.origin - pOwner->v.origin).Length() > 64.0 && pEntity->v.owner)
			pEntity->v.owner = NULL;

		if (pEntity->v.flags & FL_ONGROUND)
		{
			CBaseEntity *pStuck = NULL;

			while ((pStuck = UTIL_FindEntityInSphere(pStuck, pEntity->v.origin, 1.0)) != NULL)
			{
				if (!FStrEq(STRING(pStuck->pev->classname), "player"))
					continue;
				if (!IsAlive(pStuck->pev->pContainingEntity))
					continue;

				// Anything but a noclipping, non-solid spectator sitting inside
				// the pad means the pad is jammed -- dismantle it.
				if (strcmp(NeoTFGetTeamName(pStuck->pev->team), "SPECTATOR")
				 || pStuck->pev->movetype != MOVETYPE_NOCLIP
				 || pStuck->pev->solid)
				{
					EMIT_SOUND_DYN2(pOwner, CHAN_ITEM, "weapons/building.wav", 0, 0, SND_STOP, 100);
					if (!FNullEnt(pOwner) && !pOwner->free)
					{
						EntInfo2[ENTINDEX(pOwner)].UsedBouncePad = 0;
						NeoTFTalkEntity(pOwner, (char *)"> Your BouncePad has malfunctioned...dismantling it.\n");
						NeoTFLogTriggerCommand(pOwner, (char *)"ntf_dismantled_bouncepad", pOwner);
					}
					pEntity->v.flags |= FL_KILLME;
				}
			}
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFDiscoBallThink  @ 00096b50  (ntf_discoball)
//
// Fires a random beam out of itself every 0.4s.
// ===========================================================================
int NeoTFDiscoBallThink(edict_t *pEntity)
{
	Vector      vecStart, vecEnd, vecAngles;
	TraceResult tr;

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || pEntity->v.health <= 999990.0
	 || pEntity->v.team != pEntity->v.euser1->v.team)
	{
		NTF_SpawnThinkBlast(pEntity->v.origin + pEntity->v.view_ofs, -5.0f,
		                    pEntity->v.euser1, "ntf_discoball_detonation");
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	vecAngles.x = (float)RANDOM_LONG(-5000, 5000);
	vecAngles.y = (float)RANDOM_LONG(-5000, 5000);
	vecAngles.z = (float)RANDOM_LONG(-5000, 5000);
	MAKE_VECTORS(vecAngles);

	vecStart = pEntity->v.origin;
	vecEnd   = vecStart + gpGlobals->v_forward * 8192.0;
	TRACE_LINE(vecStart, vecEnd, ignore_monsters, pEntity, &tr);

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pEntity->v.origin);
		WRITE_BYTE(TE_BEAMPOINTS);
		WRITE_COORD(pEntity->v.origin.x);
		WRITE_COORD(pEntity->v.origin.y);
		WRITE_COORD(pEntity->v.origin.z);
		WRITE_COORD(tr.vecEndPos.x);
		WRITE_COORD(tr.vecEndPos.y);
		WRITE_COORD(tr.vecEndPos.z);
		WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
		WRITE_BYTE(0);
		WRITE_BYTE(0);
		WRITE_BYTE(RANDOM_LONG(54, 74));
		WRITE_BYTE(RANDOM_LONG(4, 6));
		WRITE_BYTE(0);
		WRITE_BYTE(RANDOM_LONG(0, 255));
		WRITE_BYTE(RANDOM_LONG(0, 255));
		WRITE_BYTE(RANDOM_LONG(0, 255));
		WRITE_BYTE(255);
		WRITE_BYTE(20);
	MESSAGE_END();

	pEntity->v.nextthink = gpGlobals->time + 0.4;
	return 1;
}

// ===========================================================================
// NeoTFDiscoBall2Think  @ 00096f50  (ntf_discoball2)
//
// The two-entity variant: pev->euser2 is a point entity that gets dragged
// along the traced beam, and a TE_BEAMENTS ties the two together.
// pev->fuser1/2/3 random-walk the beam angles, pev->fuser4 gates the beam.
// ===========================================================================
int NeoTFDiscoBall2Think(edict_t *pEntity)
{
	Vector      vecAngles, vecStart, vecEnd;
	TraceResult tr;

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || pEntity->v.health <= 999990.0
	 || pEntity->v.team != pEntity->v.euser1->v.team)
	{
		NTF_SpawnThinkBlast(pEntity->v.origin + pEntity->v.view_ofs, -5.0f,
		                    pEntity->v.euser1, "ntf_discoball2_detonation");
		pEntity->v.flags |= FL_KILLME;
		pEntity->v.euser2->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.fuser1 = (float)RANDOM_LONG((int)(pEntity->v.fuser1 - 2.0),
	                                       (int)(pEntity->v.fuser1 + 10.0));
	pEntity->v.fuser2 = (float)RANDOM_LONG((int)(pEntity->v.fuser2 - 2.0),
	                                       (int)(pEntity->v.fuser2 + 10.0));
	pEntity->v.fuser3 = (float)RANDOM_LONG((int)(pEntity->v.fuser3 - 2.0),
	                                       (int)(pEntity->v.fuser3 + 10.0));

	vecAngles.x = pEntity->v.fuser1;
	vecAngles.y = pEntity->v.fuser2;
	vecAngles.z = pEntity->v.fuser3;
	MAKE_VECTORS(vecAngles);

	vecStart = pEntity->v.origin;
	vecEnd   = vecStart + gpGlobals->v_forward * 8192.0;
	TRACE_LINE(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);

	pEntity->v.euser2->v.origin = tr.vecEndPos;

	if (gpGlobals->time >= pEntity->v.fuser4)
	{
		pEntity->v.fuser4 = gpGlobals->time + 5.0;
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMENTS);
			WRITE_SHORT(ENTINDEX(pEntity));
			WRITE_SHORT(ENTINDEX(pEntity->v.euser2));
			WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
			WRITE_BYTE(1);
			WRITE_BYTE(10);
			WRITE_BYTE(50);
			WRITE_BYTE(5);
			WRITE_BYTE(0);
			WRITE_BYTE(RANDOM_LONG(0, 255));
			WRITE_BYTE(RANDOM_LONG(0, 255));
			WRITE_BYTE(RANDOM_LONG(0, 255));
			WRITE_BYTE(255);
			WRITE_BYTE(2);
		MESSAGE_END();
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFLLamaCageThink  @ 0008fce4  (ntf_llamacage / ...2 / ...3 / ...4)
//
// The llama cage.  pev->euser1 is the builder, pev->euser2/3/4 are the three
// prisoner slots, pev->vuser1 the anchor the prisoners are teleported back to
// and pev->vuser2 the cage's own anchor.  pev->fuser1 is the "hold position"
// deadline.
// ===========================================================================
static void NTF_CageHoldPrisoner(edict_t *pEntity, edict_t **ppSlot)
{
	edict_t *pPrisoner = *ppSlot;

	if (!pPrisoner || pPrisoner->free)
		return;
	if (FNullEnt(pEntity))
		return;
	if (pPrisoner->v.deadflag)
		return;

	NeoTFCageTorture3(pPrisoner);
	NeoTFMakeCivilian(pPrisoner);

	if (CVAR_GET_FLOAT("ntf_cage_recage"))
	{
		if (pPrisoner->v.origin != pEntity->v.vuser1)
			UTIL_SetOrigin(&pPrisoner->v, pEntity->v.origin + Vector(0, 0, 40));
	}

	if (NeoTFClientDisconnected(pPrisoner))
		*ppSlot = NULL;
}

int NeoTFLLamaCageThink(edict_t *pEntity)
{
	if (gpGlobals->time <= pEntity->v.fuser1)
		pEntity->v.vuser2 = pEntity->v.origin;

	if (pEntity->v.fuser1 > 0.0 && pEntity->v.fuser1 < gpGlobals->time)
	{
		pEntity->v.fuser1 = 0.0;
		if (pEntity->v.origin != pEntity->v.vuser2)
			pEntity->v.origin = pEntity->v.vuser2;
		if (pEntity->v.movetype != MOVETYPE_FLY)
			pEntity->v.movetype = MOVETYPE_FLY;
	}

	// Slot 1 -- torture is only inflicted on human prisoners.
	if (pEntity->v.euser2 && !pEntity->v.euser2->free
	 && !FNullEnt(pEntity) && !pEntity->v.euser2->v.deadflag)
	{
		if (!NeoTFIsPlayerBot(pEntity->v.euser2))
		{
			NeoTFCageTorture1(pEntity->v.euser2);
			NeoTFCageTorture2(pEntity->v.euser2);
		}
		NTF_CageHoldPrisoner(pEntity, &pEntity->v.euser2);
	}

	// Slot 2.
	if (pEntity->v.euser3 && !pEntity->v.euser3->free
	 && !FNullEnt(pEntity) && !pEntity->v.euser3->v.deadflag)
	{
		if (!NeoTFIsPlayerBot(pEntity->v.euser3))
		{
			NeoTFCageTorture1(pEntity->v.euser3);
			NeoTFCageTorture2(pEntity->v.euser3);
		}
		NTF_CageHoldPrisoner(pEntity, &pEntity->v.euser3);
	}

	// Slot 3.  NOTE: the bot test at 00090679 really does read euser2, not
	// euser4 -- a copy/paste slip in 1.9.0 that is reproduced here.
	if (pEntity->v.euser4 && !pEntity->v.euser4->free
	 && !FNullEnt(pEntity) && !pEntity->v.euser4->v.deadflag)
	{
		if (!NeoTFIsPlayerBot(pEntity->v.euser2))
		{
			NeoTFCageTorture1(pEntity->v.euser4);
			NeoTFCageTorture2(pEntity->v.euser4);
		}
		NTF_CageHoldPrisoner(pEntity, &pEntity->v.euser4);
	}

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || NeoTFClientDisconnected(pEntity->v.euser1)
	 || !pEntity->v.euser1->v.playerclass
	 || GETPLAYERUSERID(pEntity->v.euser1) == -1
	 || pEntity->v.health <= 900000.0)
	{
		edict_t *pOwner = pEntity->v.euser1;

		if (!FNullEnt(pOwner) && EntInfo[ENTINDEX(pOwner)].UsedCages > 0)
			EntInfo[ENTINDEX(pOwner)].UsedCages--;

		NTF_SpawnThinkBlast(pEntity->v.origin, -5.0f, pOwner, "ntf_llamacage_parole");

		if (pEntity->v.euser2)
		{
			NeoTFLlamaRestore(pEntity->v.euser2, true);
			pEntity->v.euser2 = NULL;
		}
		if (pEntity->v.euser3)
		{
			NeoTFLlamaRestore(pEntity->v.euser3, true);
			pEntity->v.euser3 = NULL;
		}
		if (pEntity->v.euser4)
		{
			NeoTFLlamaRestore(pEntity->v.euser4, true);
			pEntity->v.euser4 = NULL;
		}

		pEntity->v.flags |= FL_KILLME;

		if (!FNullEnt(pOwner) && !pOwner->free)
		{
			CBaseEntity *pCOwner = NTF_PrivOf(pOwner);

			NeoTFLogTriggerCommand(pOwner, (char *)"ntf_llamacage_destroyed", pOwner);
			if (pCOwner)
				ClientPrint(pCOwner->pev->pContainingEntity, 3,
				            "> Your llama cage was destroyed.\n");
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.5;
	return 1;
}

// ===========================================================================
// NeoTFLadderThink  @ 000c1618  (ntf_ladder)
//
// The beam-ladder generator.  pev->iuser2 is the deploy state machine
// (0 = idle, 1 = measuring, 2 = charging, 3 = projecting), pev->iuser1 a
// per-state tick counter, pev->iuser3 the owner's locked playerclass and
// pev->iuser4 the measured ladder height.  pev->fuser2 is the overheat
// deadline and pev->fuser3 the last reported health.
// ===========================================================================
int NeoTFLadderThink(edict_t *pEntity)
{
	bool  bWrongTeam = false;
	char  s[96];

	if (UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pEntity, 64))
	{
		if (pEntity->v.iuser2)
			pEntity->v.iuser2 = 0;
		pEntity->v.health = pEntity->v.health - 50.0;
	}

	NeoTFEmpDetMine(pEntity);

	if (pEntity->v.health != pEntity->v.fuser3)
	{
		float flPct;

		pEntity->v.fuser3 = pEntity->v.health;
		flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 200);
		if (flPct > 0)
		{
			s[0] = 0;
			sprintf(s, "BeamLadder Generator Health: %.f%%%%.\n", flPct);
			ClientPrint(pEntity->v.euser1, 1, s);
		}
	}

	if (pEntity->v.fuser2 - gpGlobals->time <= 3.4
	 && pEntity->v.fuser2 - gpGlobals->time >= 3.0)
		NeoTFTalkEntity(pEntity->v.euser1, (char *)"> Beam Generator Overheating...\n");

	switch (pEntity->v.iuser2)
	{
	case 1:		// Measure the head-room straight up.
		{
			Vector      vecStart, vecEnd;
			TraceResult tr;
			int         iHeight;

			UTIL_MakeVectors(pEntity->v.angles);
			vecStart = pEntity->v.origin;
			vecStart.z += pEntity->v.maxs.z + 1.0;
			vecEnd = vecStart + Vector(0, 0, 512);
			UTIL_TraceLine(vecStart, vecEnd, dont_ignore_monsters, pEntity, &tr);

			pEntity->v.vuser1 = tr.vecEndPos - pEntity->v.origin;
			iHeight = (int)(tr.vecEndPos.z - pEntity->v.origin.z);
			pEntity->v.iuser4 = iHeight;

			if (tr.flFraction == 1.0)
			{
				NeoTFTalkEntity(pEntity->v.euser1,
				                (char *)"Beam Generator: All clear, Extending to Maximum Height.\n");
				pEntity->v.iuser4 = 512;
				UTIL_SetSize(&pEntity->v, Vector(0, 0, 0), Vector(0, 0, 512));
				UTIL_SetOrigin(&pEntity->v, pEntity->v.origin);
			}
			else if (!(pEntity->v.vuser1.Length() < 84.0))
			{
				if (iHeight <= 0)
					pEntity->v.iuser4 = 30;
				UTIL_SetSize(&pEntity->v, Vector(0, 0, 0),
				             Vector(0, 0, (float)pEntity->v.iuser4));
				UTIL_SetOrigin(&pEntity->v, pEntity->v.origin);
				NeoTFTalkEntity(pEntity->v.euser1,
				                (char *)"Beam Generator: Apex not clear, Extending to modified Height.\n");
			}
			else
			{
				// Ceiling too low -- refuse and take damage.
				if (pEntity->v.iuser2 == 1)
					pEntity->v.iuser2 = 0;
				pEntity->v.iuser4 = 24;
				pEntity->v.health = pEntity->v.health - 75.0;
				NeoTFTalkEntity(pEntity->v.euser1,
				                (char *)"Beam Generator: ERROR!! Ceiling TOO LOW!!\n");
				break;
			}

			pEntity->v.iuser1 = 20;
			if (pEntity->v.iuser2 == 1)
				pEntity->v.iuser2 = 2;
			pEntity->v.renderamt = 250.0;
			pEntity->v.rendermode = kRenderTransAdd;
			pEntity->v.renderfx = kRenderFxNone;
			NeoTFTalkEntity(pEntity->v.euser1,
			                (char *)"Beam Generator: Powering Up and Cloaking!!\n");
		}
		break;

	case 2:		// Charge up and cloak.
		if (pEntity->v.iuser1 == 20)
		{
			int iBeam  = PRECACHE_MODEL("sprites/xenobeam.spr");
			int iFlare;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMPOINTS);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 20.0);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD((float)pEntity->v.iuser4 + pEntity->v.origin.z);
				WRITE_SHORT(iBeam);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(60);
				WRITE_BYTE(160);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(136);
				WRITE_BYTE(24);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			iFlare = PRECACHE_MODEL("sprites/xflare1.spr");
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_SPRITE);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD((float)(pEntity->v.iuser4 - 2) + pEntity->v.origin.z);
				WRITE_SHORT(iFlare);
				WRITE_BYTE(7);
				WRITE_BYTE(255);
			MESSAGE_END();

			UTIL_SpeakSound(pEntity->v.origin, 512, 32, "ambience/alien_humongo.wav");
			pEntity->v.iuser1 = 10;
			pEntity->v.fuser1 = gpGlobals->time;
		}

		if (pEntity->v.renderamt == 0.0)
		{
			pEntity->v.renderamt = 0;
			pEntity->v.fuser1 = gpGlobals->time;
			if (pEntity->v.iuser2 == 2)
				pEntity->v.iuser2 = 3;
			NeoTFTalkEntity(pEntity->v.euser1,
			                (char *)"Beam Generator: Projecting Beam Ladder!\n");
		}
		else
		{
			pEntity->v.renderamt = pEntity->v.renderamt - 25.0;
		}
		break;

	case 3:		// Project the twin climbing beams.
		if (pEntity->v.iuser1 == 10)
		{
			if (RANDOM_LONG(0, 1) == 1)
				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart10.wav", 1.0, 0.8, 0, 100);
			else
				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart11.wav", 1.0, 0.8, 0, 100);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMPOINTS);
				WRITE_COORD(pEntity->v.origin.x + 8.0);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 20.0);
				WRITE_COORD(pEntity->v.origin.x + 8.0);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD((float)pEntity->v.iuser4 + pEntity->v.origin.z);
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(60);
				WRITE_BYTE(12);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(136);
				WRITE_BYTE(136);
				WRITE_BYTE(196);
				WRITE_BYTE(0);
			MESSAGE_END();

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMPOINTS);
				WRITE_COORD(pEntity->v.origin.x - 8.0);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 20.0);
				WRITE_COORD(pEntity->v.origin.x - 8.0);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD((float)pEntity->v.iuser4 + pEntity->v.origin.z);
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(0);
				WRITE_BYTE(0);
				WRITE_BYTE(60);
				WRITE_BYTE(12);
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(136);
				WRITE_BYTE(136);
				WRITE_BYTE(128);
				WRITE_BYTE(0);
			MESSAGE_END();

			pEntity->v.iuser1 = 0;
			pEntity->v.fuser1 = gpGlobals->time + 2.0;
		}
		else
		{
			pEntity->v.iuser1++;
		}
		break;

	default:
		break;
	}

	if (!FNullEnt(pEntity->v.euser1)
	 && pEntity->v.team != pEntity->v.euser1->v.team)
		bWrongTeam = true;

	if (pEntity->v.fuser2 <= gpGlobals->time)
		pEntity->v.health = -1.0;

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || bWrongTeam
	 || pEntity->v.health <= 999800.0
	 || pEntity->v.euser1->v.playerclass == 0
	 || pEntity->v.iuser3 != pEntity->v.euser1->v.playerclass)
	{
		edict_t *pOwner = pEntity->v.euser1;

		pEntity->v.renderamt = 255.0;
		pEntity->v.rendermode = kRenderNormal;
		pEntity->v.renderfx = kRenderFxNone;
		EntInfo2[ENTINDEX(pOwner)].UsedLadder--;

		// The blast entity is renamed "worldspawn" so nothing else can find it.
		NTF_SpawnThinkBlast(pEntity->v.origin, -5.0f, pOwner, "worldspawn");

		pEntity->v.origin = Vector(0, 0, 0);
		pEntity->v.iuser1 = -10;
		if (!FNullEnt(pOwner))
			NeoTFTalkEntity(pOwner, (char *)"> Your Beam Ladder was destroyed.\n");
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (pEntity->v.flags & FL_ONGROUND)
	{
		if (pEntity->v.owner)
		{
			if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() >= 64.0)
			{
				pEntity->v.owner = NULL;
				if (pEntity->v.movetype == MOVETYPE_TOSS)
					pEntity->v.movetype = MOVETYPE_NONE;
			}

			if ((int)CVAR_GET_FLOAT("ntf_feature_devmode") <= 1)
			{
				if (!FNullEnt(pEntity->v.owner))
				{
					if (pEntity->v.iuser1 == 10)
					{
						NeoTFTalkEntity(pEntity->v.euser1,
						                (char *)"Beam Generator: You are too close!!\n");
						pEntity->v.iuser1 = 0;
					}
					else
					{
						pEntity->v.iuser1++;
					}
				}
			}
			else
			{
				if (!FNullEnt(pEntity->v.owner))
					NeoTFTalkEntity(pEntity->v.euser1,
					                (char *)"> DEBUG: IN ONGROUND, Owner too close.\n");
			}
		}
		else if (!pEntity->v.iuser2)
		{
			UTIL_MakeVectors(pEntity->v.angles);
			pEntity->v.renderamt = 250.0;
			pEntity->v.iuser2 = 1;
			pEntity->v.rendermode = kRenderTransAdd;
			pEntity->v.renderfx = kRenderFxDistort;
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.5;
	return 1;
}

// ===========================================================================
// NeoTFMortarMarkerThink  @ 000b85bc  (ntf_mortarmarker)
//
// The target marker the mortar shoots at.  pev->iuser1 is the owner's locked
// playerclass, pev->fuser2 its lifetime.
// ===========================================================================
int NeoTFMortarMarkerThink(edict_t *pEntity)
{
	if (UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 1.0;

	NeoTFEmpDetMine(pEntity);

	if (pEntity->v.fuser2 <= gpGlobals->time)
		pEntity->v.health = -1.0;

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || pEntity->v.health <= 999000.0
	 || pEntity->v.team != pEntity->v.euser1->v.team
	 || pEntity->v.iuser1 != pEntity->v.euser1->v.playerclass)
	{
		int iSprite = PRECACHE_MODEL("sprites/explode01.spr");

		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + 48.0);
			WRITE_SHORT(iSprite);
			WRITE_BYTE(50);
			WRITE_BYTE(15);
			WRITE_BYTE(3);
		MESSAGE_END();

		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
		{
			EntInfo[ENTINDEX(pEntity->v.euser1)].MortarMarker = 0;
			NeoTFLogTriggerCommand(pEntity->v.euser1, (char *)"ntf_destroyed_marker", pEntity->v.euser1);
			NeoTFTalkEntity(pEntity->v.euser1, (char *)"> Your Mortar Marker was destroyed.\n");
		}
		pEntity->v.flags |= FL_KILLME;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFMortarThink  @ 000b7514  (ntf_mortar)
//
// The HWGuy's mortar.  A nearby friendly holding +use with a clear line of
// sight fires it: the aim point is traced from the user's eyes, dropped to
// the floor and required to be at least 256 units away.
// pev->fuser1 is the last reported health, pev->fuser2 the lifetime and
// pev->fuser3 the reload gate.  pev->vuser1 caches the last computed impact.
// ===========================================================================
int NeoTFMortarThink(edict_t *pEntity)
{
	char s[80];

	if (UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 10.0;

	NeoTFEmpDetMine(pEntity);

	if (pEntity->v.fuser2 <= gpGlobals->time)
		pEntity->v.health = -1.0;

	if (pEntity->v.health != pEntity->v.fuser1)
	{
		float flPct;

		pEntity->v.fuser1 = pEntity->v.health;
		pEntity->v.renderamt = 172.0;
		pEntity->v.rendermode = kRenderNormal;
		pEntity->v.renderfx = kRenderFxGlowShell;
		switch (pEntity->v.team)
		{
		case 1:  pEntity->v.rendercolor = Vector(0, 0, 255);     break;
		case 2:  pEntity->v.rendercolor = Vector(255, 0, 0);     break;
		case 3:  pEntity->v.rendercolor = Vector(255, 255, 0);   break;
		case 4:  pEntity->v.rendercolor = Vector(0, 255, 0);     break;
		default: pEntity->v.rendercolor = Vector(255, 255, 255); break;
		}

		flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 400);
		if (flPct > 0)
		{
			s[0] = 0;
			sprintf(s, "Mortar Health: %.f%%%%.\n", flPct);
			ClientPrint(pEntity->v.euser1, 1, s);
		}
	}
	else if (pEntity->v.health == pEntity->v.fuser1)
	{
		pEntity->v.renderamt = 255.0;
		pEntity->v.rendermode = kRenderNormal;
		pEntity->v.renderfx = kRenderFxNone;
		pEntity->v.rendercolor = Vector(0, 0, 0);
	}

	if (FNullEnt(pEntity->v.euser1)
	 || pEntity->v.euser1->free
	 || pEntity->v.health <= 999600.0
	 || pEntity->v.team != pEntity->v.euser1->v.team
	 || pEntity->v.euser1->v.playerclass != CLASS_HWGUY)
	{
		int iSprite;

		if (!FNullEnt(pEntity->v.euser1))
			EntInfo[ENTINDEX(pEntity->v.euser1)].UsedMortar = 0;
		iSprite = PRECACHE_MODEL("sprites/explode01.spr");
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_EXPLOSION);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + 48.0);
			WRITE_SHORT(iSprite);
			WRITE_BYTE(50);
			WRITE_BYTE(15);
			WRITE_BYTE(3);
		MESSAGE_END();

		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
		{
			NeoTFLogTriggerCommand(pEntity->v.euser1, (char *)"ntf_destroyed_mortar", pEntity->v.euser1);
			NeoTFTalkEntity(pEntity->v.euser1, (char *)"> Your mortar was destroyed.\n");
		}
		pEntity->v.flags |= FL_KILLME;
	}

	if (pEntity->v.fuser3 < gpGlobals->time)
	{
		CBaseEntity *pList = NULL;
		bool         bTooClose = true;
		bool         bFired = false;

		while ((pList = UTIL_FindEntityInSphere(pList, pEntity->v.origin, 128.0)) != NULL)
		{
			entvars_t *pevUser = pList->pev;
			int        iIFF;

			if (!FStrEq(STRING(pevUser->classname), "player"))
				continue;
			if (pevUser->deadflag)
				continue;
			if (!pevUser->playerclass)
				continue;
			if (pevUser->playerclass == CLASS_HWGUY)
				continue;
			if (!(pevUser->button & IN_USE))
				continue;

			iIFF = NeoTFGetIFF(pEntity, pevUser->pContainingEntity);

			if ((pEntity->v.origin - pevUser->origin).Length() <= 64.0
			 && (unsigned int)(iIFF - 1) <= 1)
			{
				Vector      vecAim;
				Vector      vecEyes;
				Vector      vecFar;
				Vector      vecImpact;
				TraceResult trAim;
				TraceResult trDrop;
				bool        bDropped = false;

				bFired = true;

				vecAim = pevUser->v_angle + pevUser->punchangle;
				UTIL_MakeVectors(vecAim);

				vecEyes = pevUser->origin + pevUser->view_ofs;
				vecFar  = vecEyes + gpGlobals->v_forward * 8192.0;
				UTIL_TraceLine(vecEyes, vecFar, dont_ignore_monsters,
				               pevUser->pContainingEntity, &trAim);

				if ((trAim.vecEndPos - pEntity->v.origin).Length() > 256.0)
				{
					// Back the impact off the surface, then drop it to the floor.
					vecImpact = trAim.vecEndPos + trAim.vecPlaneNormal * 16.0;
					pEntity->v.vuser1 = vecImpact;

					UTIL_TraceLine(vecImpact, vecImpact - Vector(0, 0, 8192.0),
					               dont_ignore_monsters,
					               pevUser->pContainingEntity, &trDrop);

					if ((trDrop.vecEndPos - vecImpact).Length() > 20.0)
					{
						bDropped = true;
						vecImpact = trDrop.vecEndPos + trDrop.vecPlaneNormal * 16.0;
					}

					if ((vecImpact - pEntity->v.origin).Length() > 256.0)
					{
						edict_t *pShell;
						Vector   vecDelta;
						Vector   vecAngles;
						float    flYaw;
						float    flCtl;

						NeoTFLogCommand(pevUser->pContainingEntity, (char *)"used_mortar");

						pShell = CREATE_NAMED_ENTITY(MAKE_STRING("monster_mortar"));
						pShell->v.spawnflags |= 0x40000000;
						UTIL_MakeVectors(pEntity->v.angles);
						pShell->v.euser1 = pevUser->pContainingEntity;
						pShell->v.owner  = pevUser->pContainingEntity;
						// 000b8163..000b817f: the pitch and roll copies are both
						// immediately overwritten with zero -- only yaw survives.
						pShell->v.angles.x = 0;
						pShell->v.angles.y = pEntity->v.v_angle.y;
						pShell->v.angles.z = 0;
						UTIL_MakeVectors(pShell->v.angles);
						pShell->v.origin = vecImpact;
						UTIL_SetSize(&pShell->v, Vector(0, 0, 0), Vector(0, 0, 0));
						SET_MODEL(pShell, "models/grenade.mdl");
						NEOFLAG(pShell, 3);

						vecDelta  = pShell->v.origin - pEntity->v.origin;
						vecAngles = UTIL_VecToAngles(vecDelta);
						flYaw = vecAngles.y;
						if (flYaw > 360.0)
							flYaw -= 360.0;
						if (flYaw < 0.0)
							flYaw += 360.0;
						flCtl = NTF_SetController(pEntity, 0, flYaw - pEntity->v.angles.y);

						if ((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
						{
							s[0] = 0;
							sprintf(s, "Firing, Yaw controller angle: %f, modified: %f\n",
							        flYaw, flCtl);
							ClientPrint(pevUser->pContainingEntity, 3, s);
						}

						if (pShell->v.effects & EF_NODRAW)
							pShell->v.effects &= ~EF_NODRAW;
						m_DispatchSpawn(pShell);
						pShell->v.nextthink = gpGlobals->time + 2.0;

						UTIL_SpeakSound(pEntity->v.origin, 512, 32, "ambience/biggun3.wav");
						UTIL_ScreenShake(pEntity->v.origin, 25.0, 150.0, 1.0, 750.0);

						{
							Vector vecMuzzle, vecMuzzleAng;

							(*g_engfuncs.pfnGetAttachment)(pEntity, 0, vecMuzzle, vecMuzzleAng);
							MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecMuzzle);
								WRITE_BYTE(TE_SPRITE);
								WRITE_COORD(vecMuzzle.x);
								WRITE_COORD(vecMuzzle.y);
								WRITE_COORD(vecMuzzle.z);
								WRITE_SHORT(precached_models[PMDL_XSPARK4]);
								WRITE_BYTE(6);
								WRITE_BYTE(128);
							MESSAGE_END();
						}

						MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
							WRITE_BYTE(TE_BEAMTORUS);
							WRITE_COORD(vecImpact.x);
							WRITE_COORD(vecImpact.y);
							WRITE_COORD(vecImpact.z);
							WRITE_COORD(vecImpact.x);
							WRITE_COORD(vecImpact.y);
							WRITE_COORD(vecImpact.z + 256.0);
							WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
							WRITE_BYTE(1);
							WRITE_BYTE(10);
							WRITE_BYTE(10);
							WRITE_BYTE(20);
							WRITE_BYTE(1);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(0);
						MESSAGE_END();

						if (bDropped)
						{
							MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
								WRITE_BYTE(TE_BEAMPOINTS);
								WRITE_COORD(vecImpact.x);
								WRITE_COORD(vecImpact.y);
								WRITE_COORD(pEntity->v.vuser1.z);
								WRITE_COORD(vecImpact.x);
								WRITE_COORD(vecImpact.y);
								WRITE_COORD(vecImpact.z);
								WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
								WRITE_BYTE(1);
								WRITE_BYTE(0);
								WRITE_BYTE(10);
								WRITE_BYTE(20);
								WRITE_BYTE(0);
								WRITE_BYTE(255);
								WRITE_BYTE(255);
								WRITE_BYTE(255);
								WRITE_BYTE(255);
								WRITE_BYTE(0);
							MESSAGE_END();
						}

						pevUser->button &= ~IN_USE;
						pEntity->v.fuser3 = gpGlobals->time + 3.0;
						bTooClose = false;
					}
				}

				if (bTooClose)
					NeoTFNoSpamTalkEntity(pevUser->pContainingEntity,
					                      (char *)"ERROR: Calculated Target position is within minimum safe distance.\n");
			}

			if (bFired)
				break;
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFRemoteThinkElvis  @ 0008e074  (ntf_elvis)
//
// The joke remote.  Screams every ten seconds and flies wherever the owner
// is looking; pev->iuser1 is the "destroy me" flag.
// ===========================================================================
int NeoTFRemoteThinkElvis(edict_t *pEntity)
{
	edict_t *pOwner = pEntity->v.owner;

	if (pEntity->v.fuser1 <= gpGlobals->time)
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "garg/gar_attack1.wav", 1.0, 0.8, 0, 100);
		pEntity->v.fuser1 = gpGlobals->time + 10.0;
	}

	if (!pEntity->v.iuser1
	 && !FNullEnt(pOwner)
	 && !pOwner->free
	 && !pOwner->v.deadflag
	 && pOwner->v.playerclass
	 && GETPLAYERUSERID(pOwner) != -1)
	{
		pEntity->v.v_angle = pOwner->v.v_angle;
		pEntity->v.angles  = pOwner->v.v_angle;
		UTIL_MakeVectors(pEntity->v.angles);
		pEntity->v.velocity = gpGlobals->v_forward * 250.0;
		pEntity->v.nextthink = gpGlobals->time + 0.05;
		return 1;
	}

	if (!FNullEnt(pOwner) && !pOwner->free)
		SET_VIEW(pOwner, pOwner);

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFRemoteThinkNew  @ 0008ccf8  (ntf_reconremote)
//
// The 1.9 recon remote (apache-style).  pev->iuser1 is the destroy reason
// (2 == shot down), pev->iuser3 the "grounded" flag, pev->iuser4 the boost
// state, pev->fuser1 the last-reported health, pev->fuser2 the boost timer,
// pev->fuser3 the solidify timer and pev->fuser4 the measured drop.
// pev->impulse doubles as the "low ammo icon shown" flag.
// ===========================================================================
int NeoTFRemoteThinkNew(edict_t *pEntity)
{
	edict_t     *pOwner = pEntity->v.owner;
	CBaseEntity *pCSelf;
	int          iAmmoLeft;
	int          iOldRemotes;
	int          iSpeed = 0;
	TraceResult  trFwd, trDown;
	Vector       vecOrigin, vecFwd, vecDown;
	char         s[80];

	iAmmoLeft = (int)NTF_SetCvarLimits("ntf_apache_ammo", 1.0, 255.0)
	          - EntInfo[ENTINDEX(pOwner)].RemoteAmmo;
	iOldRemotes = (int)CVAR_GET_FLOAT("ntf_old_remotes");
	pCSelf = NTF_PrivOf(pEntity);

	// NOTE: 0008cea4 tests euser1->free BEFORE testing euser1 for NULL.  The
	// two tests are swapped here so a null euser1 destroys the remote instead
	// of faulting; behaviour is identical for every non-null case.
	if (pEntity->v.iuser1
	 || iOldRemotes
	 || FNullEnt(pOwner)
	 || !pEntity->v.euser1
	 || pEntity->v.euser1->free
	 || pOwner->free
	 || GETPLAYERUSERID(pOwner) == -1
	 || pOwner->v.deadflag
	 || !pOwner->v.playerclass
	 || pEntity->v.health <= 999600.0)
	{
		if (!FNullEnt(pOwner) && !pOwner->free)
		{
			NeoTFDisplayRemoteAmmo(pOwner, 0);
			SET_VIEW(pOwner, pOwner);
			if (pEntity->v.impulse && IsAlive(pOwner))
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pOwner);
					WRITE_BYTE(0);
					WRITE_STRING("suit_empty");
					WRITE_BYTE(0);
					WRITE_BYTE(255);
					WRITE_BYTE(0);
				MESSAGE_END();
			}
			if (pEntity->v.iuser1 == 2)
				NeoTFLogCommand(pOwner, (char *)"ntf_destroyed_reconremote");
			else
				NeoTFLogTriggerCommand(pOwner, (char *)"ntf_destroyed_reconremote", pOwner);
		}

		EMIT_SOUND_DYN2(pEntity, CHAN_STATIC, "apache/ap_rotor4.wav", 0, 0, SND_STOP, 100);

		{
			int iGibs = PRECACHE_MODEL("models/computergibs.mdl");

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_EXPLODEMODEL);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(350.0);
				WRITE_SHORT(iGibs);
				WRITE_SHORT(6);
				WRITE_BYTE(25);
			MESSAGE_END();
		}

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	// Auto-target while it still has ammo.
	if (iAmmoLeft <= 1 || pEntity->v.iuser1 || !pCSelf)
	{
		pEntity->v.enemy = NULL;
	}
	else
	{
		CBaseEntity *pClosest = GetClosestEnemy(pCSelf, pCSelf->pev->origin,
		                                        1024.0, 0.98480773, TRUE);

		if (pClosest)
			pEntity->v.enemy = pClosest->pev->pContainingEntity;
		else
			pEntity->v.enemy = NULL;
	}

	if (IsAlive(pOwner))
	{
		if (pEntity->v.enemy)
		{
			if (!pEntity->v.impulse)
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pOwner);
					WRITE_BYTE(1);
					WRITE_STRING("suit_empty");
					WRITE_BYTE(0);
					WRITE_BYTE(255);
					WRITE_BYTE(0);
				MESSAGE_END();
				pEntity->v.impulse = 1;
			}
		}
		else if (pEntity->v.impulse == 1)
		{
			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pOwner);
				WRITE_BYTE(0);
				WRITE_STRING("suit_empty");
				WRITE_BYTE(0);
				WRITE_BYTE(255);
				WRITE_BYTE(0);
			MESSAGE_END();
			pEntity->v.impulse = 0;
		}
	}

	if (pEntity->v.health != pEntity->v.fuser1)
	{
		float flPct;

		pEntity->v.fuser1 = pEntity->v.health;
		pEntity->v.renderfx = kRenderFxGlowShell;
		switch (pEntity->v.team)
		{
		case 1:  pEntity->v.rendercolor = Vector(0, 0, 255);     break;
		case 2:  pEntity->v.rendercolor = Vector(255, 0, 0);     break;
		case 3:  pEntity->v.rendercolor = Vector(255, 255, 0);   break;
		case 4:  pEntity->v.rendercolor = Vector(0, 255, 0);     break;
		default: pEntity->v.rendercolor = Vector(255, 255, 255); break;
		}

		flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 400);
		if (flPct > 0)
		{
			s[0] = 0;
			sprintf(s, "Aircraft Health: %.f%%%%.\n", flPct);
			ClientPrint(pOwner, 1, s);
		}
	}
	else if (pEntity->v.health == pEntity->v.fuser1)
	{
		pEntity->v.renderfx = kRenderFxNone;
		pEntity->v.rendercolor = Vector(0, 0, 0);
	}

	if (EntTimes[ENTINDEX(pOwner)].NextBuild <= gpGlobals->time)
	{
		EntTimes[ENTINDEX(pOwner)].NextBuild = 0.0;
		pEntity->v.fuser2 = 0;
	}

	if (!pEntity->v.iuser3)
	{
		// Looking well up while on team 1 or 4 gets the low-visibility skin.
		if (pOwner->v.v_angle.x > 15.0
		 && (pOwner->v.team == 1 || pOwner->v.team == 4))
			pEntity->v.renderamt = 60.0;
		else if (!(pOwner->v.v_angle.x > 0.0))
			pEntity->v.renderamt = 172.0;
	}

	pEntity->v.v_angle = pOwner->v.v_angle;
	pEntity->v.angles  = pOwner->v.v_angle;
	UTIL_MakeVectors(pEntity->v.angles);

	vecOrigin = pEntity->v.origin;
	vecFwd    = vecOrigin + gpGlobals->v_forward * 72.0;
	vecDown   = vecOrigin - gpGlobals->v_up * 80.0;

	UTIL_TraceLine(vecOrigin, vecFwd,  dont_ignore_monsters, pEntity, &trFwd);
	UTIL_TraceLine(vecOrigin, vecDown, dont_ignore_monsters, pEntity, &trDown);

	if (trDown.flFraction == 1.0)
		pEntity->v.fuser4 = 0;
	else
		pEntity->v.fuser4 = (trDown.vecEndPos - vecOrigin).Length();

	// 0008d500..0008d55e: grounded -> crawl, boosting -> 600, otherwise 200,
	// and an iuser4 that is neither 0 nor 1 leaves the speed at zero.
	if (!pEntity->v.iuser3)
	{
		bool bSet = false;

		if (pEntity->v.iuser4)
		{
			if (pEntity->v.iuser4 != 1)
			{
				bSet = true;			// iSpeed stays 0
			}
			else if (pEntity->v.fuser2 > gpGlobals->time)
			{
				iSpeed = 600;
				bSet = true;
			}
			else
			{
				pEntity->v.iuser4 = 0;
			}
		}
		if (!bSet)
			iSpeed = 200;
	}
	else
	{
		iSpeed = 1;
	}

	// Reverse if the forward trace is blocked.
	if (trFwd.flFraction == 1.0)
		pEntity->v.velocity = gpGlobals->v_forward * (float)iSpeed;
	else
		pEntity->v.velocity = gpGlobals->v_forward * -(float)iSpeed;

	if (pEntity->v.fuser3 <= gpGlobals->time)
	{
		if (pEntity->v.solid != SOLID_BBOX)
			pEntity->v.solid = SOLID_BBOX;
		pEntity->v.fuser3 = 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.05;
	return 1;
}

// ===========================================================================
// NeoTFRemoteThinkOld  @ 0008d7a4  (ntf_remote)
//
// The pre-1.9 remote.  Flies at a fixed speed along the owner's view;
// pev->skin (edict+320) is the "this is a missile, not a camera" flag.
// pev->fuser1 drives the EF_LIGHT blink.
// ===========================================================================
int NeoTFRemoteThinkOld(edict_t *pEntity)
{
	int      iOldRemotes = (int)CVAR_GET_FLOAT("ntf_old_remotes");
	int      iSpeed = 600;
	edict_t *pOwner = pEntity->v.owner;

	if (!pEntity->v.iuser1
	 && (iOldRemotes || pEntity->v.skin)
	 && !FNullEnt(pOwner)
	 && !pOwner->free
	 && GETPLAYERUSERID(pOwner) != -1
	 && !pOwner->v.deadflag
	 && pOwner->v.playerclass
	 && pEntity->v.health > 999990.0)
	{
		if (iOldRemotes)
			iSpeed = 400;

		pEntity->v.v_angle = pOwner->v.v_angle;
		pEntity->v.angles  = pOwner->v.v_angle;
		UTIL_MakeVectors(pEntity->v.angles);
		UTIL_MakeVectors(pEntity->v.v_angle);
		pEntity->v.velocity = gpGlobals->v_forward * (float)iSpeed;
		pEntity->v.nextthink = gpGlobals->time + 0.05;

		if (pEntity->v.fuser1 <= gpGlobals->time)
		{
			if (pEntity->v.effects & EF_LIGHT)
				pEntity->v.effects &= ~EF_LIGHT;
			else
				pEntity->v.effects |= EF_LIGHT;
			pEntity->v.fuser1 = RANDOM_FLOAT(0.1, 0.3) + gpGlobals->time;
		}
		return 1;
	}

	if (!FNullEnt(pOwner) && !pOwner->free)
	{
		if (pEntity->v.skin)
		{
			if (pEntity->v.skin == 2)
				NeoTFLogTriggerCommand(pOwner, (char *)"ntf_destroyed_reconremote_missile", pOwner);
		}
		else
		{
			NeoTFDisplayRemoteAmmo(pOwner, 0);
			SET_VIEW(pOwner, pOwner);
			if (pEntity->v.iuser1 == 2)
				NeoTFLogCommand(pOwner, (char *)"ntf_destroyed_oldremote");
			else
				NeoTFLogTriggerCommand(pOwner, (char *)"ntf_destroyed_oldremote", pOwner);
		}
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFSAMGunThink  @ 000b55bc  (ntf_samlauncher_gun)
//
// The visible gun barrel that rides on top of the SAM launcher.  It spins and
// lights up while the launcher's pev->iuser3 says "just fired".
// pev->vuser1 holds the resting angles.
// ===========================================================================
int NeoTFSAMGunThink(edict_t *pEntity)
{
	edict_t *pLauncher = pEntity->v.euser1;

	if (FNullEnt(pLauncher) || pLauncher->free)
	{
		// 000b55e6 stamps FL_KILLME and then falls through into an unguarded
		// dereference of euser1.  Returning here instead: reproducing that
		// deref would be undefined behaviour.
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if ((pLauncher->v.origin - pEntity->v.origin).Length() > 16.0)
	{
		pEntity->v.origin = pLauncher->v.origin;
		pEntity->v.origin.z = pLauncher->v.origin.z - 16.0;
	}

	if (pLauncher->v.iuser3)
	{
		pEntity->v.sequence = 2;
		pEntity->v.avelocity = Vector(0, 540.0, 0);
		pEntity->v.effects |= EF_BRIGHTLIGHT;
	}
	else
	{
		pEntity->v.angles = pEntity->v.vuser1;
		pEntity->v.sequence = 3;
		pEntity->v.avelocity = Vector(0, 0, 0);
		pEntity->v.effects &= ~EF_BRIGHTLIGHT;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFSAMLauncherThink  @ 000b4834  (ntf_samlauncher)
//
// The soldier's SAM launcher.  pev->iuser1 is the owner's locked team,
// pev->iuser2 the "armed" flag, pev->iuser3 the "fired this tick" flag that
// NeoTFSAMGunThink animates from, pev->fuser1 the last reported health and
// pev->fuser3 the lock-on beep gate.
// ===========================================================================
int NeoTFSAMLauncherThink(edict_t *pEntity)
{
	edict_t *pOwner = pEntity->v.euser1;
	bool     bWrongTeam = false;
	char     s[80];

	if (UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
	 || NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health = pEntity->v.health - 50.0;

	{
		int iOldRemotes = (int)CVAR_GET_FLOAT("ntf_old_remotes");

		pEntity->v.iuser3 = 0;

		if (pEntity->v.health != pEntity->v.fuser1)
		{
			float flPct;

			pEntity->v.fuser1 = pEntity->v.health;
			flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, 400);
			if (flPct > 0)
			{
				s[0] = 0;
				sprintf(s, "SAM Launcher Health: %.f%%%%.\n", flPct);
				ClientPrint(pOwner, 1, s);
			}
		}

		if (pEntity->v.iuser2 == 1 && !iOldRemotes)
		{
			CBaseEntity *pList = NULL;

			while ((pList = UTIL_FindEntityInSphere(pList, pEntity->v.origin, 1024.0)) != NULL)
			{
				entvars_t *pevTarget = pList->pev;
				Vector     vecMuzzle;
				TraceResult tr;

				if (FNullEnt(pevTarget->owner))
					continue;
				if (pevTarget->pContainingEntity->free)
					continue;
				if (FNullEnt(pOwner))
					continue;

				vecMuzzle = pEntity->v.origin + Vector(0, 0, 36);
				UTIL_TraceLine(vecMuzzle, pevTarget->origin, dont_ignore_monsters,
				               pEntity, &tr);

				if ((FStrEq(STRING(pevTarget->classname), "ntf_reconremote")
				  || FStrEq(STRING(pevTarget->classname), "tf_rpg_rocket")
				  || FStrEq(STRING(pevTarget->classname), "ntf_remote")
				  || FStrEq(STRING(pevTarget->classname), "ntf_apachebomb")
				  || FStrEq(STRING(pevTarget->classname), "ntf_hellfire_missile"))
				 && NeoTFGetIFF(pevTarget->owner, pEntity) == 3)
				{
					if ((tr.vecEndPos - pevTarget->origin).Length() < 64.0
					 && !pevTarget->iuser1)
					{
						edict_t *pMissile;

						if (pEntity->v.fuser3 <= gpGlobals->time)
						{
							EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/turrspot.wav", 1.0, 0.8, 0, 100);
							pEntity->v.fuser3 = gpGlobals->time + 2.0;
						}

						// Only the "dumb" projectiles get flagged as engaged.
						if (!FStrEq(STRING(pevTarget->classname), "ntf_reconremote")
						 && !FStrEq(STRING(pevTarget->classname), "ntf_hellfire_missile")
						 && !FStrEq(STRING(pevTarget->classname), "ntf_remote"))
							pevTarget->iuser1 = 1;

						pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
						m_DispatchSpawn(pMissile);
						pMissile->v.origin = pEntity->v.origin + Vector(0, 0, 18);
						pMissile->v.owner = pOwner;
						pMissile->v.angles = Vector(90.0, 0, 0);
						pMissile->v.velocity = Vector(0, 0, 512.0);
						pMissile->v.gravity = 0.1;
						pMissile->v.solid = SOLID_BBOX;
						pMissile->v.euser1 = pevTarget->pContainingEntity;
						pMissile->v.movetype = MOVETYPE_BOUNCEMISSILE;
						pMissile->v.classname = MAKE_STRING("ntf_sam_missile");
						pMissile->v.fuser1 = gpGlobals->time + 1.0;
						pMissile->v.nextthink = gpGlobals->time;
						pMissile->v.dmg = 125.0;
						// 000b4d64: an AND, not an OR -- everything but
						// EF_LIGHT is cleared off the new missile.
						pMissile->v.effects &= EF_LIGHT;
						SET_MODEL(pMissile, "models/nail.mdl");
						pEntity->v.iuser3 = 1;

						MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
							WRITE_BYTE(TE_BEAMFOLLOW);
							WRITE_SHORT(ENTINDEX(pMissile));
							WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
							WRITE_BYTE(5);
							WRITE_BYTE(4);
							WRITE_BYTE(255);
							WRITE_BYTE(255);
							WRITE_BYTE(255);
							WRITE_BYTE(120);
						MESSAGE_END();

						EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/rocketfire1.wav", 1.0, 0.8, 0, 100);
					}
				}
			}
		}
	}

	if (FNullEnt(pOwner) || pEntity->v.iuser1 != pOwner->v.team)
		bWrongTeam = true;

	if (FNullEnt(pOwner)
	 || pOwner->free
	 || pEntity->v.health <= 999600.0
	 || pOwner->v.playerclass != CLASS_SOLDIER
	 || bWrongTeam)
	{
		if (!FNullEnt(pOwner))
			EntInfo2[ENTINDEX(pOwner)].UsedSAM = 0;
		NTF_SpawnThinkBlast(pEntity->v.origin, bWrongTeam ? -5.0f : 75.0f,
		                    pOwner, "ntf_samlauncher_detonation");

		if (!FNullEnt(pOwner) && !pOwner->free)
		{
			NeoTFLogTriggerCommand(pOwner, (char *)"ntf_destroyed_S.A.M.Launcher", pOwner);
			NeoTFTalkEntity(pOwner, (char *)"> Your S.A.M. Launcher was destroyed.\n");
		}

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (pEntity->v.flags & FL_ONGROUND)
	{
		if ((pEntity->v.origin - pOwner->v.origin).Length() > 72.0)
			pEntity->v.owner = NULL;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.5;
	return 1;
}

// ===========================================================================
// NeoTFSAMThink  @ 000b51dc  (ntf_sam_missile)
//
// The SAM itself.  pev->euser1 is the tracked target, pev->fuser1 its flight
// deadline.  Within 32 units it either spawns a detonation entity (recon
// remotes), tells the target to self-destruct (remotes / hellfires) or just
// removes it.
// ===========================================================================
int NeoTFSAMThink(edict_t *pEntity)
{
	edict_t *pTarget = pEntity->v.euser1;

	if (pTarget && !pTarget->free)
	{
		if ((pEntity->v.origin - pTarget->v.origin).Length() < 32.0)
		{
			if (FStrEq(STRING(pTarget->v.classname), "ntf_reconremote"))
			{
				NTF_SpawnThinkBlast(pTarget->v.origin, 125.0f, pEntity->v.owner,
				                    "ntf_sam_detonation");
			}
			else if (FStrEq(STRING(pTarget->v.classname), "ntf_remote")
			      || FStrEq(STRING(pTarget->v.classname), "ntf_hellfire_missile"))
			{
				pTarget->v.iuser1 = 1;
			}
			else
			{
				pTarget->v.flags |= FL_KILLME;
			}
		}
		else
		{
			Vector vecDir = pTarget->v.origin - pEntity->v.origin;
			float  flLen  = vecDir.Length();
			float  flSpeed;

			if (flLen != 0.0)
				vecDir = vecDir * (1.0 / flLen);
			else
				vecDir = Vector(0, 0, 1);

			pEntity->v.velocity = pEntity->v.velocity * 0.2 + vecDir * 1500.0;

			flSpeed = pEntity->v.velocity.Length();
			if (flSpeed > 1500.0)
			{
				Vector vecUnit;

				if (flSpeed != 0.0)
					vecUnit = pEntity->v.velocity * (1.0 / flSpeed);
				else
					vecUnit = Vector(0, 0, 1);
				pEntity->v.velocity = vecUnit * 1500.0;
			}

			pEntity->v.nextthink = gpGlobals->time + 0.05;
			if (gpGlobals->time <= pEntity->v.fuser1)
				return 1;
		}
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFDispatchThink  @ 000f137c
//
// The classname -> handler table.  Order below is the binary's strcmp order,
// which matters: "ntf_llamacage" is tested before "ntf_llamacage2" and the
// four cage classnames all land on NeoTFLLamaCageThink.
// ===========================================================================
int NeoTFDispatchThink(edict_t *pEntity)
{
	if (Features & FEAT_DISABLED)
		return 0;

	if (FStrEq(STRING(pEntity->v.classname), "ntf_flashgren"))
	{
		NeoTFFlashThink(pEntity);
		return 1;
	}
	if (FStrEq(STRING(pEntity->v.classname), "ntf_amlauncher"))
		return NeoTFAntiMissileLauncherThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_amm"))
		return NeoTFAMMThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_multigun"))
		return NeoTFMultigunThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_shield"))
		return NeoTFAntiGrenShieldThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_shield_missile"))
		return NeoTFAGMThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_agheal"))
		return NeoTFAntiGrenHealThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_flamegun"))
		return NeoTFFlamegunThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_crowbar"))
		return NeoTFCrowbarMGThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_teslacoil"))
		return NeoTFTeslaCoilThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_meddisp"))
		return NeoTFMedDispThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_airstrike"))
		return NeoTFAirStrikeThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_airstrike_missile"))
		return NeoTFAirStrikeMissileThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_grenlauncher"))
		return NeoTFGrenLaunchThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_rocklauncher"))
		return NeoTFRockLaunchThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_lrlauncher"))
		return NeoTFLRLaunchThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_sensormine"))
		return NeoTFSensorMineThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_reconremote"))
		return NeoTFRemoteThinkNew(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_remote"))
		return NeoTFRemoteThinkOld(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_mine"))
		return NeoTFLandMineThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_jetpack"))
		return NeoTFJetpackThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_teleporter"))
		return NeoTFTeleporterThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_freezethrower"))
		return NeoTFFreezeThrowerThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_trail"))
		return NeoTFTrailThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_trail2"))
		return NeoTFTrailThink2(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_trail3"))
		return NeoTFTrailThink3(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_trail4"))
		return NeoTFTrailThink4(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_trail5"))
		return NeoTFTrailThink5(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_skulltrail"))
		return NeoTFTrailThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_supertrail"))
		return NeoTFSuperTrailThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_discoball"))
		return NeoTFDiscoBallThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_discoball2"))
		return NeoTFDiscoBall2Think(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_llamacage"))
		return NeoTFLLamaCageThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_llamacage2"))
		return NeoTFLLamaCageThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_llamacage3"))
		return NeoTFLLamaCageThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_llamacage4"))
		return NeoTFLLamaCageThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_test_turret"))
		return NTF_AnimTestThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_tripmine"))
		return NeoTFTripmineThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_elvis"))
		return NeoTFRemoteThinkElvis(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_invis_powerup"))
		return NeoTFShadowRingThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_bouncepad"))
		return NeoTFBouncePadThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_displacer"))
		return NeoTFDisplacerThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_displacer_zap"))
		return NeoTFDisplacerTeleportThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_biocannon"))
		return NeoTFBioCannonThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_biocannon_infection"))
		return NeoTFBioCannonInfectThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_invulnerable"))
		return NeoTFInvulnerableMarkerThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_samlauncher"))
		return NeoTFSAMLauncherThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_sam_missile"))
		return NeoTFSAMThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_samlauncher_gun"))
		return NeoTFSAMGunThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_admincam"))
		return NeoTFAdminCamThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_hoverboard"))
		return NeoTFHoverBoardThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_mortar"))
		return NeoTFMortarThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_mortarmarker"))
		return NeoTFMortarMarkerThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_squeak"))
		return NeoTFSnarkHuntThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_shuriken"))
		return NeoTFSaberDiscThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_multigun_addon"))
		return NeoTFMGModelAddonThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_barnacle"))
		return NTF_BarnacleThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_hw_powerup"))
		return NTF_HWPowerUpThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_gascan"))
		return NTF_PyroGascanThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_tentacle"))
		return NTF_CTentacleThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_item_weapon"))
		return NTF_MapWeaponThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_clip_brush"))
		return NTF_ClipBrushThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_restock"))
		return NTF_RestockThink(pEntity);

	// -----------------------------------------------------------------------
	// The classnames below are handled inline in NeoTFDispatchThink itself.
	// -----------------------------------------------------------------------
	if (FStrEq(STRING(pEntity->v.classname), "ntf_camera"))
	{
		if (!FNullEnt(pEntity->v.owner)
		 && !pEntity->v.owner->free
		 && GETPLAYERUSERID(pEntity->v.owner) != -1
		 && !FNullEnt(pEntity->v.euser1)
		 && !pEntity->v.euser1->free)
		{
			edict_t *pSentry = pEntity->v.euser1;

			if (FStrEq(STRING(pSentry->v.classname), "building_sentrygun"))
			{
				int iPitch = (int)pSentry->v.controller[1] + 230;
				int iYaw   = (360 * (int)pSentry->v.controller[0]) / 256;

				pEntity->v.angles.x = (float)iPitch;
				pEntity->v.angles.z = 0;
				pEntity->v.angles.y = (float)iYaw + pSentry->v.angles.y;
				if (pEntity->v.angles.y >= 360.0)
					pEntity->v.angles.y = pEntity->v.angles.y - 360.0;
				if (pEntity->v.angles.y < 0.0)
					pEntity->v.angles.y = pEntity->v.angles.y + 360.0;

				pEntity->v.origin = pSentry->v.origin + Vector(0, 0, 16);
				pEntity->v.velocity = pSentry->v.velocity;
			}

			pEntity->v.nextthink = gpGlobals->time + 0.1;
			return 1;
		}

		if (!FNullEnt(pEntity->v.owner) && !pEntity->v.owner->free)
			NeoTFDeactivateRemoteCamera(pEntity->v.owner);

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_ladder"))
		return NeoTFLadderThink(pEntity);
	if (FStrEq(STRING(pEntity->v.classname), "ntf_airpod"))
		return NeoTFAirPodThink(pEntity);

	if (FStrEq(STRING(pEntity->v.classname), "ntf_light"))
	{
		// A scripted dynamic light: iuser1 = life (tenths), iuser2 = radius,
		// vuser1 = colour, fuser1 = next re-send.
		if (!FNullEnt(pEntity->v.euser1)
		 && !pEntity->v.euser1->free
		 && pEntity->v.health > 999990.0
		 && pEntity->v.euser1->v.playerclass)
		{
			if (pEntity->v.fuser1 <= gpGlobals->time)
			{
				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(TE_DLIGHT);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z);
					WRITE_BYTE(pEntity->v.iuser2);
					WRITE_BYTE((int)pEntity->v.vuser1.x);
					WRITE_BYTE((int)pEntity->v.vuser1.y);
					WRITE_BYTE((int)pEntity->v.vuser1.z);
					WRITE_BYTE(10 * pEntity->v.iuser1);
					WRITE_BYTE(1);
				MESSAGE_END();
				pEntity->v.fuser1 = (float)pEntity->v.iuser1 + gpGlobals->time;
			}
			pEntity->v.nextthink = gpGlobals->time + 2.5;
			return 0;
		}

		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_laserrocket"))
	{
		bool bDead = false;

		if (FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
		{
			bDead = true;
		}
		else if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() < 64.0
		      || gpGlobals->time > pEntity->v.fuser1)
		{
			bDead = true;
		}

		if (bDead)
		{
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		{
			Vector vecDir = pEntity->v.euser1->v.origin - pEntity->v.origin;
			float  flLen  = vecDir.Length();
			float  flSpeed;

			if (flLen != 0.0)
				vecDir = vecDir * (1.0 / flLen);
			else
				vecDir = Vector(0, 0, 1);

			pEntity->v.velocity = pEntity->v.velocity * 0.85 + vecDir * 128.0;

			flSpeed = pEntity->v.velocity.Length();
			if (flSpeed > 1600.0)
			{
				Vector vecUnit;

				if (flSpeed != 0.0)
					vecUnit = pEntity->v.velocity * (1.0 / flSpeed);
				else
					vecUnit = Vector(0, 0, 1);
				pEntity->v.velocity = vecUnit * 1600.0;
			}
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return 1;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_mg_laserrocket"))
	{
		bool bDead = false;

		if (FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
		{
			bDead = true;
		}
		else if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() < 64.0
		      || gpGlobals->time > pEntity->v.fuser1)
		{
			bDead = true;
		}

		if (bDead)
		{
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		{
			Vector vecDir = pEntity->v.euser1->v.origin - pEntity->v.origin;
			float  flLen  = vecDir.Length();
			float  flSpeed;

			if (flLen != 0.0)
				vecDir = vecDir * (1.0 / flLen);
			else
				vecDir = Vector(0, 0, 1);

			pEntity->v.velocity = pEntity->v.velocity * 0.85 + vecDir * 128.0;

			flSpeed = pEntity->v.velocity.Length();
			if (flSpeed > 1600.0)
			{
				Vector vecUnit;

				if (flSpeed != 0.0)
					vecUnit = pEntity->v.velocity * (1.0 / flSpeed);
				else
					vecUnit = Vector(0, 0, 1);
				pEntity->v.velocity = vecUnit * 1600.0;
			}
			pEntity->v.angles = UTIL_VecToAngles(pEntity->v.velocity);
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return 1;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_hellfire_missile"))
	{
		bool bDead = false;

		if (FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
		{
			bDead = true;
		}
		else if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() < 64.0
		      || pEntity->v.iuser1
		      || gpGlobals->time > pEntity->v.fuser1)
		{
			bDead = true;
		}

		if (bDead)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "turret/tu_ping.wav", 0, 0, SND_STOP, 100);
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		if (pEntity->v.iuser2 == 4)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "turret/tu_ping.wav", 1.0, 0.8, 0, 100);
			pEntity->v.iuser2 = 0;
		}
		else
		{
			pEntity->v.iuser2++;
		}

		{
			Vector vecDir = pEntity->v.euser1->v.origin - pEntity->v.origin;
			float  flLen  = vecDir.Length();
			float  flSpeed;

			if (flLen != 0.0)
				vecDir = vecDir * (1.0 / flLen);
			else
				vecDir = Vector(0, 0, 1);

			pEntity->v.velocity = pEntity->v.velocity * 0.85 + vecDir * 128.0;

			flSpeed = pEntity->v.velocity.Length();
			if (flSpeed > 1600.0)
			{
				Vector vecUnit;

				if (flSpeed == 0.0)
					vecUnit = Vector(0, 0, 1);
				else
					vecUnit = pEntity->v.velocity * (1.0 / flSpeed);
				pEntity->v.velocity = vecUnit * 1600.0;
			}
			pEntity->v.angles = UTIL_VecToAngles(pEntity->v.velocity);
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return 1;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_mortar_missile"))
	{
		bool bDead = false;

		if (FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
		{
			bDead = true;
		}
		else if ((pEntity->v.origin - pEntity->v.euser1->v.origin).Length() <= 56.0
		      || gpGlobals->time > pEntity->v.fuser1)
		{
			bDead = true;
		}

		if (bDead)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/mortar.wav", 0, 0, SND_STOP, 100);
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		if (pEntity->v.iuser1 == 15)
		{
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/mortar.wav", 0, 0, SND_STOP, 100);
			EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/mortar.wav", 1.0, 0.8, 0, 100);
			pEntity->v.iuser1 = 0;
		}
		else
		{
			pEntity->v.iuser1++;
		}

		// Owner switched team while the shell was in the air -> make it a dud.
		if (!FNullEnt(pEntity->v.owner)
		 && !pEntity->v.owner->free
		 && pEntity->v.iuser2 != pEntity->v.owner->v.team)
			pEntity->v.dmg = -5.0;

		{
			Vector vecDir = pEntity->v.euser1->v.origin - pEntity->v.origin;
			float  flLen  = vecDir.Length();

			if (flLen != 0.0)
				vecDir = vecDir * (1.0 / flLen);
			else
				vecDir = Vector(0, 0, 1);

			pEntity->v.velocity = pEntity->v.velocity * 0.85 + vecDir * 128.0;
			pEntity->v.angles = UTIL_VecToAngles(pEntity->v.velocity);
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return 1;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_flare_gren"))
	{
		edict_t *pFlareOwner = pEntity->v.owner;
		edict_t *pSprite     = pEntity->v.euser1;
		Vector   vecFlare;

		if (FNullEnt(pFlareOwner)
		 || pFlareOwner->free
		 || GETPLAYERUSERID(pFlareOwner) == -1
		 || !pFlareOwner->v.playerclass
		 || pEntity->v.health <= 999990.0
		 || pEntity->v.fuser2 <= gpGlobals->time)
		{
			if (!FNullEnt(pFlareOwner) && !pFlareOwner->free)
			{
				if (pEntity->v.health == -1.0)
				{
					NeoTFLogTriggerCommand(pFlareOwner, (char *)"ntf_removed_flare", pFlareOwner);
				}
				else
				{
					NeoTFLogTriggerCommand(pFlareOwner, (char *)"ntf_flare_fizzled", pFlareOwner);
					NeoTFTalkEntity(pFlareOwner, (char *)"> Your flare has fizzled out.\n");
				}
				if (EntInfo2[ENTINDEX(pFlareOwner)].UsedFlare > 0)
					EntInfo2[ENTINDEX(pFlareOwner)].UsedFlare--;
			}

			if (!FNullEnt(pSprite) && !pSprite->free
			 && FStrEq(STRING(pSprite->v.classname), "env_sprite"))
			{
				pSprite->v.effects |= EF_NODRAW;
				pSprite->v.flags |= FL_KILLME;
			}

			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		vecFlare = pEntity->v.origin + Vector(0, 0, 2);

		if (!FNullEnt(pSprite) && !pSprite->free
		 && FStrEq(STRING(pSprite->v.classname), "env_sprite"))
		{
			if (pEntity->v.fuser1 < gpGlobals->time)
			{
				pEntity->v.effects |= EF_NODRAW;
				m_DispatchUse(pSprite, pSprite);
				pEntity->v.fuser1 = 1000000000.0;
				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart15.wav", 1.0, 0.8, 0, 100);

				MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecFlare);
					WRITE_BYTE(TE_DLIGHT);
					WRITE_COORD(vecFlare.x);
					WRITE_COORD(vecFlare.y);
					WRITE_COORD(vecFlare.z);
					WRITE_BYTE(36);
					WRITE_BYTE(96);
					WRITE_BYTE(96);
					WRITE_BYTE(0);
					WRITE_BYTE(100);
					WRITE_BYTE(2);
				MESSAGE_END();
			}

			if (pEntity->v.fuser1 == 1000000000.0)
			{
				if (RANDOM_FLOAT(0, 1) > 0.875)
				{
					Vector vecSpark;

					vecSpark.x = RANDOM_FLOAT(pEntity->v.absmin.x, pEntity->v.absmax.x);
					vecSpark.y = RANDOM_FLOAT(pEntity->v.absmin.y, pEntity->v.absmax.y);
					vecSpark.z = RANDOM_FLOAT(pEntity->v.origin.z, pEntity->v.absmax.z);
					UTIL_Sparks(vecSpark);
				}

				if (pSprite->v.scale > 0.25)
					pSprite->v.scale = pSprite->v.scale - 0.035;
				if (pSprite->v.scale < 0.25)
					pSprite->v.scale = 0.25;

				if (pEntity->v.waterlevel == 3 && RANDOM_FLOAT(0, 1) > 0.9)
				{
					Vector vecMid = VecBModelOrigin(pEntity);

					UTIL_Bubbles(vecMid - Vector(8, 8, 8),
					             vecFlare + Vector(8, 8, 8), 6);
				}
			}

			if (!FVectorEq(vecFlare, pSprite->v.origin))
				UTIL_SetOrigin(&pSprite->v, vecFlare);
		}

		if (pEntity->v.flags & FL_ONGROUND)
		{
			pEntity->v.velocity = g_vecZero;
			pEntity->v.nextthink = gpGlobals->time + 0.1;
			return 1;
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return 1;
	}

	return 0;
}
