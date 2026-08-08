//=============================================================================
// ntf_monsters.cpp -- NeoTF 1.9.0 ported Half-Life monsters and map entities.
//
// Bodies come from the Half-Life SDK (dlls/tentacle.cpp, dlls/barnacle.cpp,
// dlls/h_cycler.cpp) converted from this-based C++ to flat edict_t* C, then
// diffed function-by-function against the 1.9.0 Hex-Rays output. Every place
// NeoTF diverges from the SDK is called out in a comment. The float maths is
// SDK-sourced throughout -- GCC 2.95's x87 output was only used to confirm
// branch structure and constants. See ntf_monsters.h for the entvars_t
// remapping tables and binary addresses.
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
#include "ntf_anim.h"
#include "ntf_monsters.h"

#ifndef TE_BREAKMODEL
#define TE_BREAKMODEL   108
#endif

// func_tank spawnflags (SDK dlls/func_tank.cpp); not in this tree's headers.
#ifndef SF_TANK_CANCONTROL
#define SF_TANK_CANCONTROL  0x0020
#endif

// ---------------------------------------------------------------------------
// The one real definition of the per-entity child-entity list.
// ---------------------------------------------------------------------------
linklist_t LinkList[NTF_MAX_ENTS];

// ---------------------------------------------------------------------------
// Shorthand for the game DLL's CBaseAnimating private data, matching the
// "if (!pent) pent = ENT(0); return GET_PRIVATE(pent);" prologue Hex-Rays
// emits at the top of every think function here.
// ---------------------------------------------------------------------------
static CBaseAnimating *NTF_MonsterPtr(edict_t *pEntity)
{
	return (CBaseAnimating *)CBaseEntity::Instance(pEntity);
}

//=============================================================================
// NTF_HandleAnimEvent @ 000c5458
//
// Replaces the SDK's virtual CBaseMonster::HandleAnimEvent dispatch.
//=============================================================================
void NTF_HandleAnimEvent(edict_t *pEntity, MonsterEvent_t *pEvent)
{
	switch(NTF_GetMonsterType(pEntity))
	{
	case NTF_MONSTER_HGRUNT:
		NTF_Hgrunt_HandleAnimEvent(pEntity, pEvent);
		break;
	case NTF_MONSTER_TENTACLE:
		CTentacle_HandleAnimEvent(pEntity, pEvent);
		break;
	default:
		// NTF_MONSTER_BARNACLE (the SDK's BARNACLE_AE_PUKEGIB handler) and
		// everything else fall through with no handler in 1.9.0.
		break;
	}
}

//=============================================================================
// NTF_Hgrunt_HandleAnimEvent @ 000e8340
//
// A stub in 1.9.0: it only confirms the classname and then falls out. The SDK
// CHGrunt::HandleAnimEvent (shell ejection, MP5/shotgun fire, grenade toss,
// kick, sentence playback) was never ported.
//=============================================================================
void NTF_Hgrunt_HandleAnimEvent(edict_t *pEntity, MonsterEvent_t *pEvent)
{
	if(!FStrEq(STRING(pEntity->v.classname), "ntf_monster_hgrunt"))
		return;

	// Everything the shipped binary does past this point is dead. 000E8376
	// onward inlines Center() -- origin + size * 0.5 (flt_14226C), reading
	// pev->size at +0F4/0F8/0FC and pev->origin at +008 -- and stores the
	// three components into stack slots var_C/var_8/var_4 that nothing ever
	// reads before the epilogue at 000E83C8. Same class as the flashgren
	// velocity in NeoTFPlayerPreThink: computed, never used. Not reproduced,
	// because a discarded local has no observable behaviour to be faithful to.
}

//=============================================================================
// NTF_HgruntSetYawSpeed @ 000e82d8   -- CHGrunt::SetYawSpeed
//
// SDK body, with m_Activity read out of Anim[i].Activity. The SDK's default is
// 90 and the special cases match one-for-one.
//=============================================================================
float NTF_HgruntSetYawSpeed(edict_t *pEntity)
{
	int ys;

	switch(Anim[ENTINDEX(pEntity)].Activity)
	{
	case ACT_IDLE:
	case ACT_RUN:
		ys = 150;
		break;
	case ACT_WALK:
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		ys = 180;
		break;
	case ACT_FLY:
	case ACT_GLIDE:
		ys = 30;
		break;
	case ACT_RANGE_ATTACK1:
	case ACT_RANGE_ATTACK2:
	case ACT_MELEE_ATTACK1:
	case ACT_MELEE_ATTACK2:
		ys = 120;
		break;
	default:
		ys = 90;
		break;
	}

	pEntity->v.yaw_speed = (float)ys;
	return (float)ys;
}

//=============================================================================
// NTF_Classify @ 000c7ee4
//
// Pure classname -> id table; no SDK counterpart (the SDK's Classify() returns
// a CLASS_* relationship group). Used by the tentacle/barnacle damage paths to
// decide whether the thing they hit is a NeoTF buildable.
//=============================================================================
int NTF_Classify(edict_t *pEntity)
{
	const char *pszClass = STRING(pEntity->v.classname);

	if(NeoTFIsMultigun(pEntity))                        return NTFCLASS_MULTIGUN;
	if(FStrEq(pszClass, "ntf_teleporter"))              return NTFCLASS_TELEPORTER;
	if(FStrEq(pszClass, "ntf_amlauncher"))              return NTFCLASS_AMLAUNCHER;
	if(FStrEq(pszClass, "ntf_ladder"))                  return NTFCLASS_LADDER;
	if(FStrEq(pszClass, "ntf_reconremote"))             return NTFCLASS_RECONREMOTE;
	if(FStrEq(pszClass, "ntf_remote"))                  return NTFCLASS_REMOTE;
	if(FStrEq(pszClass, "ntf_samlauncher"))             return NTFCLASS_SAMLAUNCHER;
	if(FStrEq(pszClass, "ntf_monster_tripmine"))        return NTFCLASS_TRIPMINE;
	if(FStrEq(pszClass, "ntf_mine"))                    return NTFCLASS_MINE;
	if(FStrEq(pszClass, "ntf_sensormine"))              return NTFCLASS_SENSORMINE;
	if(FStrEq(pszClass, "ntf_shuriken"))                return NTFCLASS_SHURIKEN;
	if(FStrEq(pszClass, "ntf_shield"))                  return NTFCLASS_SHIELD;
	if(FStrEq(pszClass, "ntf_squeak"))                  return NTFCLASS_SQUEAK;
	if(FStrEq(pszClass, "ntf_airpod"))                  return NTFCLASS_AIRPOD;
	if(FStrEq(pszClass, "ntf_mortar"))                  return NTFCLASS_MORTAR;
	if(FStrEq(pszClass, "ntf_hw_powerup"))              return NTFCLASS_HWPOWERUP;
	if(FStrEq(pszClass, "ntf_hoverboard"))              return NTFCLASS_HOVERBOARD;
	if(FStrEq(pszClass, "ntf_bouncepad"))               return NTFCLASS_BOUNCEPAD;
	if(FStrEq(pszClass, "ntf_test_turret"))             return NTFCLASS_TESTTURRET;
	if(FStrEq(pszClass, "ntf_mortarmarker"))            return NTFCLASS_MORTARMARKER;
	if(FStrEq(pszClass, "ntf_monster_hgrunt"))          return NTFCLASS_HGRUNT;
	if(FStrEq(pszClass, "ntf_monster_tank"))            return NTFCLASS_TANK;

	if((FStrEq(pszClass, "func_tank")
	    || FStrEq(pszClass, "func_tanklaser")
	    || FStrEq(pszClass, "func_tankmortar"))
	   && FNeoFlagged(pEntity, 2))
	{
		return NTFCLASS_FUNCTANK;
	}

	if(FStrEq(pszClass, "ntf_monster_tentacle"))        return NTFCLASS_TENTACLE;
	if(FStrEq(pszClass, "ntf_monster_barnacle"))        return NTFCLASS_BARNACLE;
	if(FStrEq(pszClass, "llamacage"))                   return NTFCLASS_LLAMACAGE;
	if(FStrEq(pszClass, "llamacage2"))                  return NTFCLASS_LLAMACAGE;
	if(FStrEq(pszClass, "llamacage3"))                  return NTFCLASS_LLAMACAGE;
	if(FStrEq(pszClass, "llamacage4"))                  return NTFCLASS_LLAMACAGE;
	if(FStrEq(pszClass, "func_breakable") && FNeoFlagged(pEntity, 2))
		return NTFCLASS_BREAKABLE;
	if(FStrEq(pszClass, "ntf_discoball"))               return NTFCLASS_DISCOBALL;
	if(FStrEq(pszClass, "ntf_elvis"))                   return NTFCLASS_ELVIS;
	if(FStrEq(pszClass, "ntf_flare_gren"))              return NTFCLASS_FLAREGREN;
	if(FStrEq(pszClass, "xen_tree"))                    return NTFCLASS_XENTREE;

	if(FStrEq(pszClass, "info_tfgoal"))
	{
		const char *pszNet = STRING(pEntity->v.netname);

		if(FStrEq(pszNet, "ntf_item_quad") || FStrEq(pszNet, "ntf_item_invul")
		   || FStrEq(pszNet, "ntf_item_invis") || FStrEq(pszNet, "ntf_item_airtank"))
		{
			return NTFCLASS_POWERUP;
		}
		if(FStrEq(pszNet, "ntf_ammopack"))              return NTFCLASS_AMMOPACK;
		if(FStrEq(pszNet, "ntf_item_weaponbox"))        return NTFCLASS_WEAPONBOX;

		return NTFCLASS_NONE;
	}

	if(FStrEq(pszClass, "ntf_item_weapon"))             return NTFCLASS_MAPWEAPON;
	if(FStrEq(pszClass, "func_button"))                 return NTFCLASS_BUTTON;
	if(FStrEq(pszClass, "cycler"))                      return NTFCLASS_CYCLER;
	if(FStrEq(pszClass, "item_tfgoal") && FStrEq(STRING(pEntity->v.netname), "ntf_speedball"))
		return NTFCLASS_SPEEDBALL;
	if(FStrEq(pszClass, "ntf_trans_beacon"))            return NTFCLASS_TRANSBEACON;

	return NTFCLASS_NONE;
}

//=============================================================================
// NTF_HGruntThink @ 000e5184   -- 12625 bytes, the largest function in the .so
//
// DEAD CODE in shipped 1.9.0: NTF_CreateHGrunt is a bare "return 0;", so no
// ntf_monster_hgrunt can ever exist. Ported anyway -- the function is in the
// binary, and the tentacle, barnacle and NTF_TransBeaconThink all carry
// (unreachable) hgrunt branches that would drive it.
//
// This is NOT the SDK's CHGrunt. The SDK grunt is schedule-driven through
// CBaseMonster's task/schedule machinery, which lives entirely in the game DLL
// and is unreachable from a Metamod plugin. NeoTF replaced it with a flat
// per-frame state machine: pick an enemy, shoot or kick it, otherwise escort
// the player who built you, otherwise idle. Movement is hand-rolled from three
// forward probe traces (head / step / feet) plus WALK_MOVE.
//
// Recovered from a relocation-folded disassembly (ndis.py) cross-checked
// against Hex-Rays. See ntf_monsters.h for the entvars_t map.
//=============================================================================
bool NTF_HGruntThink(edict_t *pEntity)
{
	CBaseAnimating *pMonster = NTF_MonsterPtr(pEntity);
	int idx = ENTINDEX(pEntity);
	int iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
	char szMsg[192];
	char szName[32];

	// three reference points the whole function works from
	Vector vecSearch = pEntity->v.origin + Vector(0, 0, 64);            // enemy search
	Vector vecEye    = pEntity->v.origin + Vector(0, 0, 60);            // aiming
	Vector vecCentre = pEntity->v.origin + pEntity->v.size * 0.5;       // body

	int iSeqIdle1    = LookupSequence(pEntity, "idle1");
	int iSeqIdle2    = LookupSequence(pEntity, "idle2");
	int iSeqConverse = LookupSequence(pEntity, "converse1");
	int iSeqStanding = LookupSequence(pEntity, "standing_mp5");
	int iSeqReload   = LookupSequence(pEntity, "reload_mp5");
	int iSeqRun      = LookupSequence(pEntity, "run");
	int iSeqKick     = LookupSequence(pEntity, "frontkick");

	NTF_DispatchAnimEvents(pEntity, 0.1);

	// ---- lifetime, drowning-in-solid, and orphan checks ----
	if(pEntity->v.fuser1 < gpGlobals->time)
		pEntity->v.health = -1.0;

	if(UTIL_PointContents(vecCentre) == CONTENTS_SOLID)
		pEntity->v.health -= 15.0;

	if(!pEntity->v.playerclass)     // player-built grunts die with their owner
	{
		edict_t *pOwner = pEntity->v.euser1;

		if(FNullEnt(pOwner) || pOwner->free
		   || NeoTFClientDisconnected(pOwner)
		   || pOwner->v.team != pEntity->v.team
		   || !pOwner->v.playerclass)
		{
			pEntity->v.health = -2.0;
		}
	}

	// ------------------------------------------------------------- death
	if(pEntity->v.health <= HGRUNT_DEATH_THRESHOLD)
	{
		pEntity->v.deadflag = DEAD_DEAD;

		if(pEntity->v.iuser1 == HGRUNT_STATE_BARNACLED)
		{
			// chewed up: spray gibs downwards out of the barnacle
			pEntity->v.pain_finished = 0;

			UTIL_MakeVectors(pEntity->v.angles);
			Vector vecDir = (-gpGlobals->v_up).Normalize();

			int iGibModel = PRECACHE_MODEL("models/hgibs.mdl");
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pEntity->v.origin);
				WRITE_BYTE(TE_BREAKMODEL);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 36);
				WRITE_COORD(8);
				WRITE_COORD(8);
				WRITE_COORD(8);
				WRITE_COORD(vecDir.x);
				WRITE_COORD(vecDir.y);
				WRITE_COORD(vecDir.z);
				WRITE_BYTE(16);                 // random velocity spread
				WRITE_SHORT(iGibModel);
				WRITE_BYTE(6);                  // count
				WRITE_BYTE(RANDOM_LONG(15, 20));
				WRITE_BYTE(0);
			MESSAGE_END();
		}
		else
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_TELEPORT);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 36);
			MESSAGE_END();
		}

		// tear down the repel beam if one is still attached
		if(UTIL_IsValidEntity(pEntity->v.euser3)
		   && FStrEq(STRING(pEntity->v.euser3->v.classname), "beam"))
		{
			pEntity->v.euser3->v.flags |= FL_KILLME;
			pEntity->v.euser3 = NULL;
		}

		if(FNullEnt(pEntity->v.euser1) || pEntity->v.euser1->free)
		{
			NTF_ServerLogCommand(NULL, "ntf_destroyed_hgrunt");
		}
		else
		{
			NeoTFLogTriggerCommand(pEntity->v.euser1, "ntf_destroyed_hgrunt", pEntity->v.euser1);
			NeoTFNoSpamTalkEntity(pEntity->v.euser1, "> Your Grunt has died.\n");
		}

		pEntity->v.flags |= FL_KILLME;
		return FALSE;
	}

	// ---- repelling / barnacled: no AI, just play out the animation ----
	if(pEntity->v.iuser1 > HGRUNT_STATE_NORMAL)
	{
		pEntity->v.enemy = NULL;
		pEntity->v.euser2 = NULL;

		if(pEntity->v.iuser1 == HGRUNT_STATE_BARNACLED)
		{
			pEntity->v.vuser1 = vecCentre;
			pEntity->v.vuser2.x = 0;
			pEntity->v.vuser2.y = 0;
			pEntity->v.iuser3 = 0;
			pEntity->v.impulse = 0;

			int iAct = Anim[idx].Activity;

			if(iAct == ACT_BARNACLE_HIT)
			{
				NTF_StudioFrameAdvance(pEntity, 0.1);
				if(pMonster->m_fSequenceFinished)
				{
					NTF_SetActivity(pEntity, ACT_BARNACLE_PULL);
					UTIL_SpeakSound(pEntity->v.origin, 600, 32, "hgrunt/gr_pain4");
				}
			}
			else if(iAct == ACT_BARNACLE_CHOMP)
			{
				NTF_StudioFrameAdvance(pEntity, 0.1);
				if(pMonster->m_fSequenceFinished)
				{
					NTF_SetActivity(pEntity, ACT_BARNACLE_CHEW);
					UTIL_SpeakSound(pEntity->v.origin, 600, 32, "hgrunt/gr_pain5");
				}
			}
		}
	}

	if(pEntity->v.euser2)
		pEntity->v.vuser1 = pEntity->v.euser2->v.origin;
	else
		pEntity->v.vuser1 = vecCentre;

	CBaseEntity *pTarget = NULL;

	// =======================================================================
	//  combat
	// =======================================================================
	if(pEntity->v.enemy)
	{
		edict_t *pEnemy = pEntity->v.enemy;

		pEntity->v.euser2 = NULL;
		pEntity->v.iuser3 = 0;
		pEntity->v.impulse = 0;
		pEntity->v.vuser1 = vecCentre;
		pEntity->v.vuser2.x = 0;
		pEntity->v.vuser2.y = 0;

		if(pEntity->v.movetype != MOVETYPE_STEP)
			pEntity->v.movetype = MOVETYPE_STEP;

		Vector vecMuzzle, vecMuzzleAng;
		GET_ATTACHMENT(pEntity, 0, vecMuzzle, vecMuzzleAng);

		pEntity->v.effects &= ~EF_MUZZLEFLASH;

		Vector vecEnemyOrigin = pEnemy->v.origin;

		if(IsAlive(pEnemy) && !NeoTFIsInvulnerable(pEnemy)
		   && FBoxVisible(pEntity, pEnemy, vecEnemyOrigin, 0.0))
		{
			Vector vecShootDir = Vector(0, 0, 0);

			if(pEntity->v.button > 0)
			{
				float flDist2D = (float)sqrt((pEnemy->v.origin.y - vecCentre.y) * (pEnemy->v.origin.y - vecCentre.y)
				                           + (pEnemy->v.origin.x - vecCentre.x) * (pEnemy->v.origin.x - vecCentre.x));

				if(flDist2D < 70.0)
				{
					// ---- front kick ----
					if(pEntity->v.sequence != iSeqKick)
					{
						NTF_SetSequenceByName(pEntity, "frontkick");
						NTF_ResetSequenceInfo(pEntity);
					}
					NTF_StudioFrameAdvance(pEntity, 0.0);
					pEntity->v.effects &= ~EF_MUZZLEFLASH;
					pEntity->v.fuser2 = gpGlobals->time + RANDOM_FLOAT(0.9, 1.2);

					UTIL_MakeVectors(pEntity->v.angles);

					TraceResult tr;
					UTIL_TraceHull(vecCentre, vecCentre + gpGlobals->v_forward * 70.0,
					               dont_ignore_monsters, 3, pEntity, &tr);

					if(tr.pHit && tr.pHit == pEnemy)
					{
						if(pEntity->v.teleport_time < gpGlobals->time)
						{
							switch(RANDOM_LONG(0, 2))
							{
							case 0:
								UTIL_SpeakSound(pEntity->v.origin, 256, 32,
								    "hgrunt/clik (t30) take!(e75) this!(e100 t0) clik");
								break;
							case 1:
								UTIL_SpeakSound(pEntity->v.origin, 256, 32,
								    "hgrunt/clik (t40) we!(e80) will!(e75) kick!(e80) your!(e75) ass! clik");
								break;
							case 2:
								UTIL_SpeakSound(pEntity->v.origin, 256, 32,
								    "hgrunt/clik (t40) mister, you(e75) are going down clik");
								break;
							}
							pEntity->v.teleport_time = gpGlobals->time + 3.0;
						}

						if(NeoTFGetPlayerDamage(tr.pHit, 7.0, TRUE, TRUE, FALSE) != -1)
						{
							EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/cbar_miss1.wav",
							                1.0, ATTN_NORM, 0, PITCH_NORM);

							tr.pHit->v.dmg_inflictor = pEntity;
							tr.pHit->v.dmg_save = 7.0;
							tr.pHit->v.dmg_take = 7.0;

							Vector vecFrom = vecCentre - tr.vecEndPos;

							MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, ntfMsgIdDamage, NULL, tr.pHit);
								WRITE_BYTE((int)tr.pHit->v.dmg_save);
								WRITE_BYTE((int)tr.pHit->v.dmg_take);
								WRITE_LONG(DMG_CLUB);
								WRITE_COORD(vecFrom.x);
								WRITE_COORD(vecFrom.y);
								WRITE_COORD(vecFrom.z);
							MESSAGE_END();

							tr.pHit->v.dmg_save = 0;
							tr.pHit->v.dmg_take = 0;

							// punch the victim's view and boot them backwards
							tr.pHit->v.punchangle.x = 15.0;
							tr.pHit->v.velocity = tr.pHit->v.velocity
							                    + gpGlobals->v_forward * 150.0
							                    + gpGlobals->v_up * 50.0;
						}
						else
						{
							NTF_KillPlayer(tr.pHit, pEntity->v.euser1, "ntf_hgrunt");
						}
					}
				}
				else
				{
					// ---- stand and shoot ----
					if(pEntity->v.sequence != iSeqStanding)
						NTF_SetSequenceByName(pEntity, "standing_mp5");

					NTF_StudioFrameAdvance(pEntity, 0.0);
					UTIL_MakeVectors(pEntity->v.angles);

					Vector vecAim = UTIL_VecToAngles(pEnemy->v.origin - vecEye);
					if(vecAim.y > 360) vecAim.y -= 360;
					if(vecAim.y < 0)   vecAim.y += 360;

					vecShootDir = (pEnemy->v.origin - vecEye).Normalize();

					// the SDK's torso yaw blend
					NTF_SetBlending(pEntity, 0, UTIL_VecToAngles(vecShootDir).x);
				}
			}
			else
			{
				// ---- out of ammo: reload ----
				if(pEntity->v.sequence != iSeqReload)
				{
					pEntity->v.fuser2 = gpGlobals->time + RANDOM_FLOAT(1.9, 2.2);
					NTF_SetSequenceByName(pEntity, "reload_mp5");
					UTIL_SpeakSound(pEntity->v.origin, 1024, 32, "hgrunt/gr_reload1");
				}
				NTF_StudioFrameAdvance(pEntity, 0.0);
				if(pMonster->m_fSequenceFinished)
					pEntity->v.button = 10;
			}

			pEntity->v.ideal_yaw = UTIL_VecToYaw(pEnemy->v.origin - vecEye);

			if(pEntity->v.fuser2 < gpGlobals->time)
			{
				Vector vecSpread = Vector(0.026179999f, 0.026179999f, 0.026179999f);

				NTF_FireBullets(pEntity, 1, vecMuzzle, vecShootDir, vecSpread,
				                2000.0, 7, 1, 7, pEntity->v.euser1, "ntf_hgrunt");

				pEntity->v.effects |= EF_MUZZLEFLASH;
				pEntity->v.button--;

				if(RANDOM_LONG(0, 1) == 1)
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "hgrunt/gr_mgun1.wav",
					                1.0, ATTN_NORM, 0, PITCH_NORM);
				else
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "hgrunt/gr_mgun2.wav",
					                1.0, ATTN_NORM, 0, PITCH_NORM);

				pEntity->v.fuser2 = gpGlobals->time + RANDOM_FLOAT(0.3, 0.6);
			}
			else
			{
				pEntity->v.effects &= ~EF_MUZZLEFLASH;
			}
		}
		else
		{
			// enemy died, went invulnerable or broke line of sight
			pEntity->v.enemy = NULL;
			pEntity->v.effects &= ~EF_MUZZLEFLASH;
			pEntity->v.ideal_yaw = pEntity->v.angles.y;
			pEntity->v.fov = pEntity->v.angles.y;
		}
	}

	// =======================================================================
	//  target acquisition, then escort behaviour
	// =======================================================================
	if(!pEntity->v.enemy)
	{
		pTarget = NULL;

		if(!pEntity->v.iuser1)
		{
			if(!pEntity->v.playerclass)
				pTarget = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSearch, 2000.0, -0.7f, TRUE);
			else if(pEntity->v.playerclass == 1)
				pTarget = GetClosestPlayer(CBaseEntity::Instance(pEntity), vecSearch, 2000.0, -0.7f, TRUE);
		}

		if(pTarget && !NeoTFIsInvulnerable(pTarget->pev->pContainingEntity))
		{
			if(iDev > 1)
			{
				szName[0] = 0;
				strncpy(szName, STRING(pTarget->pev->netname), 31);
				szName[31] = 0;
				sprintf(szMsg, "HGRUNT%d, New Enemy: \"%s\".\n", idx, szName);
				SERVER_PRINT(szMsg);
				UTIL_LogPrintf(szMsg);
			}

			switch(RANDOM_LONG(0, 9))
			{
			case 0:
			case 3:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik(p110) target! clik");
				break;
			case 1:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik movement! clik");
				break;
			case 2:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32,
				    "hgrunt/(t40) shit!(t20), (t50) we! got! hostiles!(p120 t0) clik");
				break;
			case 4:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik (t40) go! recon! clik(p120)");
				break;
			case 5:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik(p110) (t40) move!(e75) in! clik");
				break;
			case 6:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik go! clik(p120)");
				break;
			case 7:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/clik lets! go! clik(p120)");
				break;
			case 8:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32,
				    "hgrunt/clik(p110) (t50) bogies!(t0), my! sector!(t0) clik");
				break;
			case 9:
				UTIL_SpeakSound(pEntity->v.origin, 1500, 32,
				    "hgrunt/clik(p110) (t40) clik(p120) we!(e75) got! bogies! clik");
				break;
			}

			pEntity->v.teleport_time = gpGlobals->time + 2.0;
			pEntity->v.ideal_yaw = UTIL_VecToYaw(pTarget->pev->origin - vecEye);
			pEntity->v.enemy = pTarget->pev->pContainingEntity;
			pEntity->v.fuser2 = gpGlobals->time + RANDOM_FLOAT(0.3, 0.6);
		}

		if(!pEntity->v.enemy)
		{
			// ---- escort the player we are attached to ----
			if(pEntity->v.euser2 && IsAlive(pEntity->v.euser2) && !pEntity->v.playerclass)
			{
				edict_t *pLeader = pEntity->v.euser2;
				bool bStop = FALSE;

				float flDist2D = (float)sqrt((pLeader->v.origin.y - vecCentre.y) * (pLeader->v.origin.y - vecCentre.y)
				                           + (pLeader->v.origin.x - vecCentre.x) * (pLeader->v.origin.x - vecCentre.x));

				if(FVisible(pLeader->v.origin, pEntity))
				{
					float flYaw = UTIL_VecToYaw(pLeader->v.origin - vecEye);
					pEntity->v.ideal_yaw = flYaw;
					pEntity->v.fov = flYaw;

					// +USE from the leader at 96..512 units starts the escort
					if((pLeader->v.button & IN_USE) && flDist2D < 512.0
					   && flDist2D > 96.0 && !pEntity->v.impulse)
					{
						pEntity->v.impulse = 1;
						pLeader->v.button &= ~IN_USE;

						if(pEntity->v.teleport_time < gpGlobals->time)
						{
							switch(RANDOM_LONG(0, 6))
							{
							case 0: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p110) (t20) uhh roger(e75) that, clik(p120) clik"); break;
							case 1: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p120) (t10) yessir clik"); break;
							case 2: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p120) (t30) affirmative, sir clik"); break;
							case 3: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p120) (t30) echo(e75) mission is go clik(p120) clik(p120)"); break;
							case 4: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p105) (t30) roger clik"); break;
							case 5: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p105) (t30) ok control clik"); break;
							case 6: UTIL_ClientSpeak(pLeader,
								"hgrunt/clik(p105) (t30) that(e75) is, uhh, affirmative clik"); break;
							}
							pEntity->v.teleport_time = gpGlobals->time + 1.0;
						}
					}

					if(pEntity->v.impulse == 1)
					{
						// run at the leader
						pEntity->v.iuser3 = 1;

						Vector vecTo = pLeader->v.origin - vecCentre;
						vecTo.z = 0;
						vecTo = vecTo.Normalize();

						pEntity->v.vuser2 = pEntity->v.vuser2 * 0.5 + vecTo * 125.0;

						if(pEntity->v.sequence != iSeqRun)
							pEntity->v.sequence = iSeqRun;
						if(pEntity->v.movetype != MOVETYPE_BOUNCE)
							pEntity->v.movetype = MOVETYPE_BOUNCE;
					}

					if(flDist2D < 96.0)
					{
						// close enough -- stop and report in
						if(pEntity->v.sequence == iSeqRun)
						{
							if(pEntity->v.teleport_time < gpGlobals->time)
							{
								switch(RANDOM_LONG(0, 2))
								{
								case 0: UTIL_ClientSpeak(pLeader,
									"hgrunt/clik(p130) (t30) movement check, over clik"); break;
								case 1: UTIL_ClientSpeak(pLeader,
									"hgrunt/clik (t30) check your zone, over, clik"); break;
								case 2: UTIL_ClientSpeak(pLeader,
									"hgrunt/clik (t30) everything(e85) ok(e75) there, clik(p130)"); break;
								}
								pEntity->v.teleport_time = gpGlobals->time + 1.0;
							}

							pEntity->v.sequence = RANDOM_LONG(iSeqIdle1, iSeqIdle2);

							if(iDev > 1)
							{
								sprintf(szMsg, "HGRUNT%d: Stopping, Movement_complete()\n", idx);
								SERVER_PRINT(szMsg);
								UTIL_LogPrintf(szMsg);
							}
						}

						NTF_StudioFrameAdvance(pEntity, 0.0);
						bStop = TRUE;

						if(pEntity->v.impulse == 1)
							pEntity->v.impulse = 0;

						pEntity->v.vuser2.x = 0;
						pEntity->v.vuser2.y = 0;
						pEntity->v.iuser3 = 0;

						if(pEntity->v.movetype != MOVETYPE_STEP)
							pEntity->v.movetype = MOVETYPE_STEP;

						float flYaw2 = UTIL_VecToYaw(pLeader->v.origin - vecEye);
						pEntity->v.ideal_yaw = flYaw2;
						pEntity->v.fov = flYaw2;
					}
				}
				else
				{
					// lost sight of the leader -- give up on them
					bStop = TRUE;
					pEntity->v.vuser2.x = 0;
					pEntity->v.vuser2.y = 0;
					pEntity->v.iuser3 = 0;
					pEntity->v.euser2 = NULL;
					pEntity->v.impulse = 0;
					pEntity->v.ideal_yaw = pEntity->v.angles.y;
					pEntity->v.fov = pEntity->v.angles.y;

					if(pEntity->v.movetype != MOVETYPE_STEP)
						pEntity->v.movetype = MOVETYPE_STEP;

					if(iDev > 1)
					{
						sprintf(szMsg, "HGRUNT%d: Stopping, LOS to USER blocked.\n", idx);
						SERVER_PRINT(szMsg);
						UTIL_LogPrintf(szMsg);
					}
				}

				if(bStop)
				{
					NTF_StudioFrameAdvance(pEntity, 0.0);
					if(pMonster->m_fSequenceFinished)
					{
						if(RANDOM_LONG(0, 1) == 1)
						{
							if(pEntity->v.sequence != iSeqIdle1)
								NTF_SetSequenceByName(pEntity, "idle1");
						}
						else if(pEntity->v.sequence != iSeqIdle2)
						{
							NTF_SetSequenceByName(pEntity, "idle2");
						}
					}
				}
			}

			// ---- nothing to do: look for a friendly to chat to ----
			if(!pEntity->v.enemy && !pEntity->v.euser2)
			{
				pTarget = NULL;
				pEntity->v.fuser2 = gpGlobals->time + 1.0;

				if(!pEntity->v.iuser1 && !pEntity->v.playerclass)
					pTarget = GetClosestFriendly(CBaseEntity::Instance(pEntity), vecSearch,
					                             512.0, -1.0, TRUE, TRUE);

				if(pTarget)
				{
					pEntity->v.euser2 = pTarget->pev->pContainingEntity;

					if(pEntity->v.teleport_time < gpGlobals->time)
					{
						switch(RANDOM_LONG(0, 2))
						{
						case 0: UTIL_ClientSpeak(pEntity->v.euser2,
							"hgrunt/clik(p130) (t30) all(e75) clear sir, clik"); break;
						case 1: UTIL_ClientSpeak(pEntity->v.euser2,
							"hgrunt/clik (t30) bravo(e75) post, clear clik(p120)"); break;
						case 2: UTIL_ClientSpeak(pEntity->v.euser2,
							"hgrunt/clik(p110) (t30) delta(e75) team, clear clik(p120)"); break;
						}
					}

					if(iDev > 1)
					{
						szName[0] = 0;
						strncpy(szName, STRING(pTarget->pev->netname), 31);
						szName[31] = 0;
						sprintf(szMsg, "DEBUG: HGRUNT%d, New Friendly: \"%s\".\n", idx, szName);
						SERVER_PRINT(szMsg);
						UTIL_LogPrintf(szMsg);
					}

					if(pEntity->v.sequence != iSeqConverse)
					{
						NTF_SetSequenceByName(pEntity, "converse1");
						NTF_StudioFrameAdvance(pEntity, 0.0);
					}

					float flYaw3 = UTIL_VecToYaw(pTarget->pev->origin - vecEye);
					pEntity->v.ideal_yaw = flYaw3;
					pEntity->v.fov = flYaw3;
				}
				else
				{
					pEntity->v.fov = pEntity->v.angles.y;
				}
			}
		}
	}

	// ---- fully idle: face the resting yaw and fidget ----
	int iAct = Anim[idx].Activity;

	if(!pEntity->v.euser2 && !pEntity->v.enemy
	   && iAct != ACT_GLIDE && iAct != ACT_LAND
	   && iAct != ACT_BARNACLE_HIT && iAct != ACT_BARNACLE_PULL
	   && iAct != ACT_BARNACLE_CHOMP && iAct != ACT_BARNACLE_CHEW)
	{
		pEntity->v.ideal_yaw = pEntity->v.fov;
		NTF_StudioFrameAdvance(pEntity, 0.0);
		pEntity->v.vuser2.x = 0;
		pEntity->v.vuser2.y = 0;
		UTIL_MakeVectors(pEntity->v.velocity);

		if(pEntity->v.movetype != MOVETYPE_STEP)
			pEntity->v.movetype = MOVETYPE_STEP;

		if(pMonster->m_fSequenceFinished)
		{
			if(RANDOM_LONG(0, 1) == 1)
			{
				if(pEntity->v.sequence != iSeqIdle1)
					NTF_SetSequenceByName(pEntity, "idle1");
			}
			else if(pEntity->v.sequence != iSeqIdle2)
			{
				NTF_SetSequenceByName(pEntity, "idle2");
			}
		}
	}

	// =======================================================================
	//  movement: three forward probes, then a step-up or a walk
	// =======================================================================
	int iBlocked = 0;
	bool bStepped = FALSE;

	if(pEntity->v.fuser4 < gpGlobals->time)
	{
		UTIL_MakeVectors(pEntity->v.angles);

		// midpoint of the bounding box, pulled back 40 units along v_right
		Vector vecMid = (pEntity->v.absmin + pEntity->v.absmax) * 0.5;
		Vector vecProbe = vecMid - gpGlobals->v_right * 40.0;

		TraceResult tr;
		UTIL_TraceHull(vecMid, vecProbe, dont_ignore_monsters, 3, pEntity, &tr);

		if(tr.flFraction == 0.0)
		{
			// stuck inside something: sink until we can drop to the floor
			pEntity->v.flags &= ~FL_ONGROUND;

			if(!pEntity->v.iuser1)
			{
				if(pEntity->v.velocity.z > -512.0)
					pEntity->v.velocity.z -= 48.0;

				if(!DROP_TO_FLOOR(pEntity) && iDev > 1)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, DROP_TO_FLOOR() Failed.\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}
			}
		}
		else if(tr.flFraction == 1.0)
		{
			// --- head probe ---
			UTIL_MakeVectors(pEntity->v.angles);
			Vector vecFrom = pEntity->v.origin + pEntity->v.view_ofs;
			UTIL_TraceLine(vecFrom, vecFrom + gpGlobals->v_forward * 20.0,
			               dont_ignore_monsters, pEntity, &tr);
			if(tr.flFraction < 1.0)
			{
				UTIL_ParticleEffect(vecFrom, tr.vecEndPos - vecFrom, 84, 10);
				iBlocked = 3;
				if(iDev == 3)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, BLOCKED_HEAD\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}
			}

			// --- step probe, 17 units up ---
			UTIL_MakeVectors(pEntity->v.angles);
			vecFrom = pEntity->v.origin + Vector(0, 0, 17);
			UTIL_TraceLine(vecFrom, vecFrom + gpGlobals->v_forward * 20.0,
			               dont_ignore_monsters, pEntity, &tr);
			if(tr.flFraction < 1.0)
			{
				UTIL_ParticleEffect(vecFrom, tr.vecEndPos - vecFrom, 210, 10);
				iBlocked |= HGRUNT_BLOCKED_STEP;
				if(iDev == 3)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, BLOCKED_STEP\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}
			}

			// --- feet probe, 1 unit up ---
			UTIL_MakeVectors(pEntity->v.angles);
			vecFrom = pEntity->v.origin + Vector(0, 0, 1);
			UTIL_TraceLine(vecFrom, vecFrom + gpGlobals->v_forward * 20.0,
			               dont_ignore_monsters, pEntity, &tr);
			if(tr.flFraction < 1.0)
			{
				UTIL_ParticleEffect(vecFrom, tr.vecEndPos - vecFrom, 100, 10);
				iBlocked |= HGRUNT_BLOCKED_FEET;
				if(iDev == 3)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, BLOCKED_FEET\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}
			}

			// feet blocked but the step height is clear: climb it
			if(!(iBlocked & HGRUNT_BLOCKED_STEP) && (iBlocked & HGRUNT_BLOCKED_FEET))
			{
				bStepped = TRUE;

				UTIL_MakeVectors(pEntity->v.angles);
				Vector vecUp = gpGlobals->v_up.Normalize();
				Vector vecGoal = pEntity->v.origin + vecUp * 125.0 * 1.125;

				// NOTE (bug, reproduced literally, same shape as the one in
				// NTF_RunTankPhysics): this is the length of the goal POSITION,
				// not of the delta, so the 16-unit clamp always wins.
				float flDist = vecGoal.Length();
				if(flDist > 16.0)
					flDist = 16.0;

				UTIL_MoveToOrigin(pEntity, vecGoal, flDist, WALKMOVE_NORMAL);

				if(iDev == 3)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, STEP_MOVE1\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}
			}
		}
		else
		{
			bStepped = (tr.flFraction < 1.0);
		}

		if(iDev == 10)
		{
			sprintf(szMsg, "DEBUG: HGRUNT%d, z-plane component: %f\n", idx, tr.flFraction);
			SERVER_PRINT(szMsg);
			UTIL_LogPrintf(szMsg);
		}

		pEntity->v.fuser4 = gpGlobals->time + 0.15f;
	}

	if(bStepped && pEntity->v.impulse && pEntity->v.euser2
	   && (vecCentre.z < pEntity->v.vuser1.z || (iBlocked & HGRUNT_BLOCKED_FEET)))
	{
		UTIL_MakeVectors(pEntity->v.angles);

		Vector vecUp = gpGlobals->v_up.Normalize();
		Vector vecLift = vecUp * 125.0 * 1.125;
		Vector vecToLeader = pEntity->v.euser2->v.origin - vecCentre;

		if(iBlocked & HGRUNT_BLOCKED_FEET)
		{
			Vector vecGoal = pEntity->v.origin + vecLift;

			float flDist = vecGoal.Length();
			if(flDist > 16.0)
				flDist = 16.0;

			UTIL_MoveToOrigin(pEntity, vecGoal, flDist, WALKMOVE_NORMAL);

			if(iDev > 1)
			{
				sprintf(szMsg, "DEBUG: HGRUNT%d, STEP_MOVE2\n", idx);
				SERVER_PRINT(szMsg);
				UTIL_LogPrintf(szMsg);
			}
		}

		pEntity->v.movetype = MOVETYPE_STEP;

		float flWalkYaw = VEC_TO_YAW(vecToLeader + vecLift);

		if(WALK_MOVE(pEntity, flWalkYaw, 16.0, WALKMOVE_NORMAL))
		{
			if(iDev == 3)
			{
				sprintf(szMsg, "DEBUG: HGRUNT%d, WALK_MOVE.\n", idx);
				SERVER_PRINT(szMsg);
				UTIL_LogPrintf(szMsg);
			}
		}
		else if(iDev > 1)
		{
			sprintf(szMsg, "DEBUG: HGRUNT%d, Couldn't take step.\n", idx);
			SERVER_PRINT(szMsg);
			UTIL_LogPrintf(szMsg);
		}
	}

	// ---- repel: glide down a rope, then play the landing animation ----
	if(pEntity->v.flags & FL_ONGROUND)
	{
		if(Anim[idx].Activity == ACT_GLIDE)
		{
			if(iDev > 1)
			{
				sprintf(szMsg, "DEBUG: HGRUNT%d, REPEL_FINISHED.\n", idx);
				SERVER_PRINT(szMsg);
				UTIL_LogPrintf(szMsg);
			}
			NTF_SetActivity(pEntity, ACT_LAND);
			pEntity->v.iuser1 = HGRUNT_STATE_NORMAL;
		}
		else if(Anim[idx].Activity == ACT_LAND)
		{
			NTF_StudioFrameAdvance(pEntity, 0.0);

			if(pMonster->m_fSequenceFinished)
			{
				if(iDev > 1)
				{
					sprintf(szMsg, "DEBUG: HGRUNT%d, REPEL_LAND_FINISHED.\n", idx);
					SERVER_PRINT(szMsg);
					UTIL_LogPrintf(szMsg);
				}

				NTF_SetActivity(pEntity, ACT_IDLE);

				if(UTIL_IsValidEntity(pEntity->v.euser3))
				{
					pEntity->v.euser3->v.flags |= FL_KILLME;
					pEntity->v.euser3 = NULL;
				}

				if(pEntity->v.movetype != MOVETYPE_STEP)
					pEntity->v.movetype = MOVETYPE_STEP;

				pEntity->v.iuser1 = HGRUNT_STATE_NORMAL;
			}
		}
	}

	NTF_SetYawSpeed(pEntity);

	if(pEntity->v.ideal_yaw != pEntity->v.angles.y)
	{
		float flMove = NTF_ChangeYaw(pEntity, (int)pEntity->v.yaw_speed);
		pEntity->v.iStepLeft = (int)flMove;

		if(iDev == 4)
		{
			sprintf(szMsg, "HGRUNT%d, Yaw Move: %.3f\n", idx, flMove);
			SERVER_PRINT(szMsg);
			UTIL_LogPrintf(szMsg);
		}
	}

	// ---- pain sounds while hurt ----
	if(pEntity->v.pain_finished < gpGlobals->time)
	{
		switch(RANDOM_LONG(0, 4))
		{
		case 0: UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/gr_pain3"); break;
		case 1: UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/gr_pain4"); break;
		case 2: UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/gr_pain5"); break;
		case 3: UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/gr_pain1"); break;
		case 4: UTIL_SpeakSound(pEntity->v.origin, 1500, 32, "hgrunt/gr_pain2"); break;
		}
		pEntity->v.pain_finished = gpGlobals->time + 1.0;
	}

	pEntity->v.velocity = pEntity->v.vuser2;
	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return TRUE;
}

//=============================================================================
//  T E N T A C L E   --  SDK dlls/tentacle.cpp, class CTentacle
//=============================================================================

//=============================================================================
// CTentacle_SetObjectCollisionBox @ 000da6d0
//=============================================================================
void CTentacle_SetObjectCollisionBox(edict_t *pEntity)
{
	pEntity->v.absmin = pEntity->v.origin + Vector(-400, -400, 0);
	pEntity->v.absmax = pEntity->v.origin + Vector(400, 400, 850);
}

//=============================================================================
// CTentacle_Level @ 000dac10
//=============================================================================
int CTentacle_Level(edict_t *pEntity, float dz)
{
	if(dz < 216) return 0;
	if(dz < 408) return 1;
	if(dz < 600) return 2;
	return 3;
}

//=============================================================================
// CTentacle_MyLevel @ 000dacb8
//
// Hex-Rays renders this as a dense jump table over pev->sequence; the ranges
// 1..12 / 13..22 / 23..32 / 33..41 line up exactly with the SDK's per-level
// TENTACLE_ANIM_* case lists, and everything else (0 == Pit_Idle, 42 ==
// Lev1_Door_reach, 43+ == the engine-room set) returns -1.
//=============================================================================
int CTentacle_MyLevel(edict_t *pEntity)
{
	int iSequence = pEntity->v.sequence;

	if(iSequence >= 1 && iSequence <= 12)  return 0;
	if(iSequence >= 13 && iSequence <= 22) return 1;
	if(iSequence >= 23 && iSequence <= 32) return 2;
	if(iSequence >= 33 && iSequence <= 41) return 3;

	return -1;
}

//=============================================================================
// CTentacle_MyHeight @ 000dac70
//=============================================================================
float CTentacle_MyHeight(edict_t *pEntity)
{
	switch(CTentacle_MyLevel(pEntity))
	{
	case 1: return 256;
	case 2: return 448;
	case 3: return 640;
	}
	return 0;
}

//=============================================================================
// CTentacle_PlayHitSiloSndArray @ 000dc300
//
// The SDK plays pHitSilo[] through UTIL_EmitAmbientSound. NeoTF routes it
// through UTIL_SpeakSound (a client "speak" console command) instead, so the
// ".wav" suffix is dropped -- these are sentence names, not sample names.
//=============================================================================
void CTentacle_PlayHitSiloSndArray(edict_t *pEntity, const Vector &vecOrigin, int iRadius)
{
	const char *pszSound = NULL;

	switch(RANDOM_LONG(0, 1))
	{
	case 0: pszSound = "tentacle/te_strike1"; break;
	case 1: pszSound = "tentacle/te_strike2"; break;
	}

	UTIL_SpeakSound(vecOrigin, iRadius, 32, pszSound);
}

//=============================================================================
// CTentacle_PlayHitDirtSndArray @ 000dc34c
//
// NeoTF change vs the SDK: the volume is hard-wired to 1.0 -- the flVol the
// caller works out with RANDOM_FLOAT(0.3, 0.5) for the light-tap events is
// computed and then thrown away, so light and heavy taps are equally loud.
//=============================================================================
void CTentacle_PlayHitDirtSndArray(edict_t *pEntity, const Vector &vecOrigin, int iUnused)
{
	const char *pszSound = NULL;

	switch(RANDOM_LONG(0, 3))
	{
	case 0: pszSound = "player/pl_dirt1.wav"; break;
	case 1: pszSound = "player/pl_dirt2.wav"; break;
	case 2: pszSound = "player/pl_dirt3.wav"; break;
	case 3: pszSound = "player/pl_dirt4.wav"; break;
	}

	UTIL_EmitAmbientSound(pEntity, vecOrigin, pszSound, 1.0, ATTN_NORM, 0, 100);
}

//=============================================================================
// CTentacle_PlayHitWaterSndArray @ 000dc3cc
//=============================================================================
void CTentacle_PlayHitWaterSndArray(edict_t *pEntity, const Vector &vecOrigin, int iUnused)
{
	const char *pszSound = NULL;

	switch(RANDOM_LONG(0, 3))
	{
	case 0: pszSound = "player/pl_slosh1.wav"; break;
	case 1: pszSound = "player/pl_slosh2.wav"; break;
	case 2: pszSound = "player/pl_slosh3.wav"; break;
	case 3: pszSound = "player/pl_slosh4.wav"; break;
	}

	UTIL_EmitAmbientSound(pEntity, vecOrigin, pszSound, 1.0, ATTN_NORM, 0, 100);
}

//=============================================================================
// CTentacleSoundEnt @ 000dcca8
//
// Replaces the SDK's Listen()/PBestSound() CSoundEnt machinery, which NeoTF
// cannot use (it lives in the game DLL). Instead it boxes a 1500x1500x922
// volume around the tentacle and returns the first live, non-invulnerable
// player-on-a-team or NeoTF hgrunt inside it.
//=============================================================================
CBaseEntity *CTentacleSoundEnt(edict_t *pEntity)
{
	CBaseEntity *pTentacle = CBaseEntity::Instance(pEntity);
	CBaseEntity *pList[32];

	Vector vecMins = pEntity->v.origin + Vector(-750, -750, -72);
	Vector vecMaxs = pEntity->v.origin + Vector(750, 750, 850);

	int count = UTIL_EntitiesInBox(pList, 32, vecMins, vecMaxs, (FL_CLIENT | FL_MONSTER));
	if(!count)
		return NULL;

	for(int i = 0; i < count; i++)
	{
		if(pList[i] == pTentacle)
			continue;
		if(NeoTFIsInvulnerable(pList[i]->pev->pContainingEntity))
			continue;
		if(pList[i]->pev->modelindex == pEntity->v.modelindex)
			continue;   // never react to another tentacle

		bool bCandidate = FALSE;

		if(FStrEq(STRING(pList[i]->pev->classname), "player") && pList[i]->pev->team)
			bCandidate = TRUE;
		else if(FStrEq(STRING(pList[i]->pev->classname), "ntf_monster_hgrunt"))
			bCandidate = TRUE;

		if(!bCandidate)
			continue;

		// The binary tests bit 14 of pev->flags here (byte 1, mask 0x40),
		// i.e. FL_DUCKING -- note this is NOT the FL_GODMODE (bit 6) test the
		// barnacle's equivalent uses. Reproduced literally.
		if((pList[i]->pev->flags & FL_DUCKING) == 0 && !pList[i]->pev->deadflag)
			return pList[i];
	}

	return NULL;
}

//=============================================================================
// CTentacle_HandleAnimEvent @ 000dc44c
//
// SDK CTentacle::HandleAnimEvent. m_iTapSound lives in pev->iuser3 and
// m_iHitDmg in pev->dmg. The three roar/search/swing cases were switched from
// UTIL_EmitAmbientSound to UTIL_SpeakSound (so the ".wav" suffixes are gone),
// and the SDK's TE_NONE (-1) tap-sound case no longer exists.
//=============================================================================
void CTentacle_HandleAnimEvent(edict_t *pEntity, MonsterEvent_t *pEvent)
{
	const char *pszSound = NULL;
	Vector vecSrc, vecAngles;
	Vector vecHead = pEntity->v.origin + Vector(0, 0, CTentacle_MyHeight(pEntity));

	switch(pEvent->event)
	{
	case 1:     // bang
		GET_ATTACHMENT(pEntity, 0, vecSrc, vecAngles);

		switch(pEntity->v.iuser3)
		{
		case TE_SILO:  CTentacle_PlayHitSiloSndArray(pEntity, vecSrc, 2048); break;
		case TE_DIRT:  CTentacle_PlayHitDirtSndArray(pEntity, vecSrc, 0);    break;
		case TE_WATER: CTentacle_PlayHitWaterSndArray(pEntity, vecSrc, 0);   break;
		}

		gpGlobals->force_retouch++;
		break;

	case 2:     // tap scrape
	case 6:     // light tap
		{
			vecSrc = pEntity->v.origin + pEntity->v.fuser3
			         * Vector((float)cos(pEntity->v.angles.y * (M_PI / 180.0)),
			                  (float)sin(pEntity->v.angles.y * (M_PI / 180.0)), 0.0);
			vecSrc.z += CTentacle_MyHeight(pEntity);

			// The SDK passes this as the volume; 1.9.0 computes and discards it.
			RANDOM_FLOAT(0.3, 0.5);

			switch(pEntity->v.iuser3)
			{
			case TE_SILO:  CTentacle_PlayHitSiloSndArray(pEntity, vecSrc, 2048); break;
			case TE_DIRT:  CTentacle_PlayHitDirtSndArray(pEntity, vecSrc, 0);    break;
			case TE_WATER: CTentacle_PlayHitWaterSndArray(pEntity, vecSrc, 0);   break;
			}
		}
		break;

	case 3:     // start killing swing
		pEntity->v.dmg = 200;
		break;

	case 4:     // end killing swing
		pEntity->v.dmg = 25;
		break;

	case 5:     // just "whoosh" -- silent in the SDK too
		break;

	case 7:     // roar
		switch(RANDOM_LONG(0, 1))
		{
		case 0: pszSound = "tentacle/te_roar1"; break;
		case 1: pszSound = "tentacle/te_roar2"; break;
		}
		UTIL_SpeakSound(vecHead, 2048, 32, pszSound);
		break;

	case 8:     // search
		switch(RANDOM_LONG(0, 1))
		{
		case 0: pszSound = "tentacle/te_search1"; break;
		case 1: pszSound = "tentacle/te_search2"; break;
		}
		UTIL_SpeakSound(vecHead, 2048, 32, pszSound);
		break;

	case 9:     // swing
		switch(RANDOM_LONG(0, 1))
		{
		case 0: pszSound = "tentacle/te_move1"; break;
		case 1: pszSound = "tentacle/te_move2"; break;
		}
		UTIL_SpeakSound(vecHead, 2048, 32, pszSound);
		break;
	}
}

//=============================================================================
// CTentacle_HitTouch @ 000dc710   -- SDK CTentacle::HitTouch
//
// NeoTF changes vs the SDK:
//   * the SDK's pOther->TakeDamage() calls are replaced by the four NeoTF
//     damage routes (player / hgrunt / TFC building / NeoTF buildable);
//   * a whole layer of ntf_feature_devmode-gated logging was added -- these
//     are the survivors of the 1.9.0 "tentacle debug logging removed" pass,
//     which only stripped the unconditional prints.
//
// INFERRED: NeoTFGetPlayerDamage() returning -1 is read as "the victim should
// now die". Hex-Rays shows the comparison against the *argument* register,
// which for a float-returning GCC 2.95 call is the same x87 slot as the
// return value; the argument is a constant 75.0 in the tap branch, so the
// comparison can only be against the result.
//=============================================================================
void CTentacle_HitTouch(edict_t *pEntity, edict_t *pOther)
{
	TraceResult tr = UTIL_GetGlobalTrace();
	int iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
	bool bPlayer = NeoTFIsPlayer(pOther);
	char szMsg[96];

	if(pOther->v.modelindex == pEntity->v.modelindex)
	{
		if(iDev > 2)
		{
			sprintf(szMsg, "TENTACLE%d, Hit same modelindex: TENTACLE%d.\n",
			        ENTINDEX(pEntity), ENTINDEX(pOther));
			ALERT(at_aiconsole, szMsg);
		}
		return;
	}

	// m_flHitTime
	if(pEntity->v.fuser1 >= gpGlobals->time)
		return;

	// only look at the ones where the player hit me
	if(FNullEnt(tr.pHit) || tr.pHit->v.modelindex != pEntity->v.modelindex)
	{
		if(iDev > 2)
		{
			if(FNullEnt(tr.pHit))
				sprintf(szMsg, "TENTACLE%d, NULL tr.pHit in trace.\n", ENTINDEX(pEntity));
			else
				sprintf(szMsg, "TENTACLE%d, Hit model other than target.\n", ENTINDEX(pEntity));
			ALERT(at_aiconsole, szMsg);
		}
		return;
	}

	if(tr.iHitgroup >= 3)
	{
		// wack -- m_iHitDmg, which the anim events swing between 25 and 200
		float flDamage = pEntity->v.dmg;

		if(bPlayer)
		{
			if(NeoTFGetPlayerDamage(pOther, flDamage, TRUE, TRUE, TRUE) == -1)
			{
				if(iDev)
				{
					sprintf(szMsg, "TENTACLE%d: Killing Prey index %d.\n",
					        ENTINDEX(pEntity), ENTINDEX(pOther));
					UTIL_LogPrintf(szMsg);
					ALERT(at_console, szMsg);
				}
				NeoTFKillThisPlayer(pOther, 10);
			}
		}
		else if(FStrEq(STRING(pOther->v.classname), "ntf_monster_hgrunt"))
		{
			pOther->v.health -= flDamage;
		}
		else if(GetTFCBuildingType(pOther) > 0)
		{
			NTF_DmgTFCBuilding(pOther, flDamage, 1);
		}
		else
		{
			int iClass = NTF_Classify(pOther);
			if(iClass && iClass <= NTFCLASS_BARNACLE)
				NTF_DmgNeoTFBuilding(pOther, flDamage);
		}

		if(iDev > 1)
		{
			sprintf(szMsg, "TENTACLE%d: wack %d.\n", ENTINDEX(pEntity), (int)flDamage);
			ALERT(at_console, szMsg);
		}
	}
	else if(tr.iHitgroup != 0)
	{
		// tap -- always 75 in 1.9.0 (the SDK used a flat 20)
		if(bPlayer)
		{
			if(NeoTFGetPlayerDamage(pOther, 75.0, TRUE, TRUE, TRUE) == -1)
			{
				if(iDev)
				{
					sprintf(szMsg, "TENTACLE%d: Killing Prey index %d.\n",
					        ENTINDEX(pEntity), ENTINDEX(pOther));
					ALERT(at_console, szMsg);
				}
				NeoTFKillThisPlayer(pOther, 10);
			}
		}
		else if(FStrEq(STRING(pOther->v.classname), "ntf_monster_hgrunt"))
		{
			pOther->v.health -= 75.0;
		}
		else if(GetTFCBuildingType(pOther) > 0)
		{
			NTF_DmgTFCBuilding(pOther, 75.0, 0);
		}
		else
		{
			int iClass = NTF_Classify(pOther);
			if(iClass && iClass <= NTFCLASS_BARNACLE)
				NTF_DmgNeoTFBuilding(pOther, 75.0);
		}

		if(iDev > 1)
		{
			sprintf(szMsg, "TENTACLE%d: Tap %d.\n", ENTINDEX(pEntity), 75);
			ALERT(at_aiconsole, szMsg);
		}
	}
	else
	{
		if(iDev > 2)
		{
			sprintf(szMsg, "TENTACLE%d: tr.iHitgroup == 0", ENTINDEX(pEntity));
			ALERT(at_aiconsole, szMsg);
		}
		return;     // Huh?
	}

	pEntity->v.fuser1 = gpGlobals->time + 0.5;

	if(iDev)
	{
		sprintf(szMsg, "TENTACLE%d, Angles: %.0f | Hit %s | Hitgroup %d\n",
		        ENTINDEX(pEntity), pEntity->v.angles.y,
		        STRING(pOther->v.classname), tr.iHitgroup);
		ALERT(at_console, szMsg);
	}
}

//=============================================================================
// NTF_CreateTentacle @ 000da784   -- SDK CTentacle::Spawn
//
// NeoTF changes vs the SDK:
//   * health is 1000000 (and max_health matches) so TFC's damage code can
//     never kill it; the think function watches for the health dropping past
//     TENTACLE_DEATH_THRESHOLD instead;
//   * m_iHitDmg starts at 75, not the SDK's 20;
//   * m_flMaxYaw comes from the caller's sweeparc/2 clamped to 30..360 by
//     NTF_SetInputLimits, replacing the SDK's "sweeparc" KeyValue;
//   * pev->vuser2.x is a three-second arm delay -- the think function refuses
//     to run until then. This is the 1.9.0 changelog's "fixed bug where the
//     tentacle maw sometimes spawns moving": the SDK's Start() think ran on
//     the very next frame, before the mapper's angles had settled.
//   * spawnflags bit 30 is stamped before DispatchSpawn as NeoTF's own marker.
//=============================================================================
edict_t *NTF_CreateTentacle(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                            int iTapSound, float flSweepArc, bool bInvulnerable)
{
	char szMsg[128];

	edict_t *pTentacle = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if(FNullEnt(pTentacle))
		return NULL;

	pTentacle->v.origin = vecOrigin;
	SET_MODEL(pTentacle, "models/tentacle2.mdl");

	pTentacle->v.frame = 0;
	pTentacle->v.framerate = 1.0;
	pTentacle->v.sequence = 0;
	pTentacle->v.iuser3 = 0;

	pTentacle->v.angles = vecAngles;
	pTentacle->v.fov = vecAngles.y;             // m_flInitialYaw
	pTentacle->v.ideal_yaw = vecAngles.y;
	pTentacle->v.max_health = NTF_MONSTER_HEALTH;
	pTentacle->v.health = NTF_MONSTER_HEALTH;

	pTentacle->v.spawnflags |= (1 << 30);
	m_DispatchSpawn(pTentacle);

	NTF_InitBoneControllers(pTentacle);
	NTF_ResetSequenceInfo(pTentacle);

	pTentacle->v.owner = NULL;
	if(pOwner)
	{
		pTentacle->v.euser1 = pOwner;
		pTentacle->v.playerclass = 0;
		pTentacle->v.team = pOwner->v.team;
	}
	else
	{
		pTentacle->v.euser1 = INDEXENT(0);
		pTentacle->v.playerclass = 1;           // map-spawned
		pTentacle->v.team = 0;
	}

	pTentacle->v.takedamage = DAMAGE_AIM;
	pTentacle->v.dmg = 75;                      // m_iHitDmg
	pTentacle->v.deadflag = DEAD_NO;
	pTentacle->v.solid = SOLID_BBOX;
	pTentacle->v.movetype = MOVETYPE_FLY;
	pTentacle->v.enemy = NULL;
	pTentacle->v.velocity = g_vecZero;

	Anim[ENTINDEX(pTentacle)].iDir = 1;

	pTentacle->v.yaw_speed = 18;
	pTentacle->v.iuser1 = 0;                    // m_iSoundLevel
	pTentacle->v.iuser2 = TENTACLE_THINK_START;
	pTentacle->v.armortype = 0;                 // m_flFramerateAdj
	pTentacle->v.fuser1 = 0;                    // m_flHitTime
	pTentacle->v.fuser2 = 0;                    // m_flSoundYaw
	pTentacle->v.fuser3 = 336;                  // m_flTapRadius (400 - 64)
	pTentacle->v.iuser3 = iTapSound;            // m_iTapSound

	float flMaxYaw = NTF_SetInputLimits(0.5 * flSweepArc, 30.0, 360.0);
	pTentacle->v.fuser4 = flMaxYaw;             // m_flMaxYaw
	pTentacle->v.teleport_time = gpGlobals->time;               // m_flSoundTime
	pTentacle->v.pain_finished = gpGlobals->time + RANDOM_FLOAT(4.0, 8.0);  // m_flNextSong
	pTentacle->v.radsuit_finished = gpGlobals->time;            // m_flPrevSoundTime
	pTentacle->v.vuser1 = vecOrigin;                            // m_vecPrevSound

	pTentacle->v.vuser2.x = gpGlobals->time + 3.0;              // arm delay
	pTentacle->v.vuser2.y = 0;                                  // pit respawn timer
	pTentacle->v.vuser2.z = pTentacle->v.health;                // last-seen health

	pTentacle->v.button = bInvulnerable;
	pTentacle->v.view_ofs = Vector(0, 0, 64);
	pTentacle->v.flags |= FL_MONSTER;
	pTentacle->v.effects = 0;
	pTentacle->v.renderamt = 255;

	UTIL_SetSize(VARS(pTentacle), Vector(-32, -32, 0), Vector(32, 32, 64));
	UTIL_SetOrigin(VARS(pTentacle), vecOrigin);

	pTentacle->v.classname = MAKE_STRING("ntf_monster_tentacle");
	NEOFLAG(pTentacle, 7);

	NTF_SetActivity(pTentacle, ACT_T_IDLE);
	pTentacle->v.nextthink = gpGlobals->time + 2.2;

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		szMsg[0] = 0;
		sprintf(szMsg, "DEBUG: TENTACLE%d, CREATE_TENTACLE()\n", ENTINDEX(pTentacle));
		SERVER_PRINT(szMsg);
		UTIL_LogPrintf(szMsg);
	}

	return pTentacle;
}

//=============================================================================
// NTF_CTentacleThink @ 000dacfc
//
// One function that fuses the SDK's CTentacle::Start, ::Cycle, ::DieThink and
// ::Killed -- NeoTF has no SetThink(), so pev->iuser2 selects the state.
// Returns FALSE when the entity has been marked for removal.
//
// NeoTF changes vs the SDK:
//   * the SDK's MONSTERSTATE_SCRIPT early-out is gone (no scripted sequences);
//   * the SDK's "pev->health <= 1 -> retreat to the pit and heal back to 75"
//     rule becomes "health has dropped 100 from 1000000 -> retreat, and once
//     the Pit_Idle sequence has been held for 2 seconds restore full health
//     and re-enable takedamage";
//   * damage feedback (red kRenderFxGlowShell) is new;
//   * the collision box is re-asserted and DROP_TO_FLOORed every frame it
//     drifts, since the SDK's virtual SetObjectCollisionBox() override cannot
//     be installed from a plugin.
//=============================================================================
bool NTF_CTentacleThink(edict_t *pEntity)
{
	CBaseAnimating *pMonster = NTF_MonsterPtr(pEntity);
	int idx = ENTINDEX(pEntity);
	anim_t *pAnim = &Anim[idx];
	int iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
	char szMsg[128];

	NTF_DispatchAnimEvents(pEntity, 0.1);
	NTF_StudioFrameAdvance(pEntity, 0.0);
	NTF_ChangeYaw(pEntity, (int)pEntity->v.yaw_speed);

	// Keep the oversized 400/400/850 hull the SDK installs via its
	// SetObjectCollisionBox() override.
	if(!FVectorEq(pEntity->v.absmin, pEntity->v.origin + Vector(-400, -400, 0))
	   || !FVectorEq(pEntity->v.absmax, pEntity->v.origin + Vector(400, 400, 850)))
	{
		UTIL_SetOrigin(VARS(pEntity), pEntity->v.origin);
		UTIL_SetSize(VARS(pEntity), Vector(-32, -32, 0), Vector(32, 32, 64));
		pEntity->v.origin.z += 1;
		DROP_TO_FLOOR(pEntity);
		CTentacle_SetObjectCollisionBox(pEntity);

		if(iDev > 1)
		{
			sprintf(szMsg, "TENTACLE%d: Reset BBOX.\n", idx);
			ALERT(at_aiconsole, szMsg);
		}
	}

	// ---- death bookkeeping (the SDK's Killed() / CommandUse(USE_OFF)) ----
	if(pEntity->v.health <= TENTACLE_DEATH_THRESHOLD)
	{
		if(pEntity->v.health == -1.0)
			pEntity->v.deadflag = DEAD_DEAD;
		else if(pEntity->v.button)
			pEntity->v.takedamage = DAMAGE_NO;      // "invulnerable" tentacle

		int iDeadFlag = pEntity->v.deadflag;

		if(iDeadFlag == DEAD_NO)
		{
			if(pEntity->v.takedamage != 0)
			{
				pEntity->v.solid = SOLID_NOT;
				NTF_StudioFrameAdvance(pEntity, 0.1);
				pEntity->v.deadflag = DEAD_DYING;
				pEntity->v.iuser2 = TENTACLE_THINK_DIE;
				pAnim->iGoalAnim = TENTACLE_ANIM_Engine_Death1 + RANDOM_LONG(0, 2);
				UTIL_SpeakSound(pEntity->v.origin, 2048, 32, "tentacle/te_death2");
				pEntity->v.pain_finished = 1000000000.0;
				pEntity->v.teleport_time = 1000000000.0;
			}
		}
		else if(iDeadFlag == DEAD_DEAD)
		{
			if(iDev)
			{
				sprintf(szMsg, "TENTACLE%d: In death, Killing entity.\n", idx);
				UTIL_LogPrintf(szMsg);
				ALERT(at_console, szMsg);
			}
			pEntity->v.flags |= FL_KILLME;
			return FALSE;
		}
	}

	// ---- damage feedback ----
	if(pEntity->v.health == pEntity->v.vuser2.z)
	{
		if(pEntity->v.renderfx)
		{
			pEntity->v.renderfx = kRenderFxNone;
			pEntity->v.rendercolor = Vector(0, 0, 0);
		}
	}
	else
	{
		if(iDev > 1)
		{
			sprintf(szMsg, "TENTACLE%d, Took dmg: %.0f\n", idx,
			        pEntity->v.vuser2.z - pEntity->v.health);
			ALERT(at_aiconsole, szMsg);
		}
		pEntity->v.renderfx = kRenderFxGlowShell;
		pEntity->v.vuser2.z = pEntity->v.health;
		pEntity->v.rendercolor = Vector(255, 0, 0);
		pEntity->v.renderamt = 96;
	}

	// ---- arm delay: nothing moves for the first three seconds ----
	if(gpGlobals->time < pEntity->v.vuser2.x)
	{
		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return TRUE;
	}

	// ---- CTentacle::Start ----
	if(pEntity->v.iuser2 == TENTACLE_THINK_START)
	{
		UTIL_SetOrigin(VARS(pEntity), pEntity->v.origin);
		UTIL_SetSize(VARS(pEntity), Vector(-32, -32, 0), Vector(32, 32, 64));
		pEntity->v.iuser2 = TENTACLE_THINK_CYCLE;
	}

	if(pEntity->v.iuser2 == TENTACLE_THINK_CYCLE)
	{
		// =============== CTentacle::Cycle ===============
		CBaseEntity *pSound = CTentacleSoundEnt(pEntity);

		if(pSound)
		{
			Vector vecSoundOrigin;

			if(FStrEq(STRING(pSound->pev->classname), "player"))
				vecSoundOrigin = pSound->pev->origin;
			else
				vecSoundOrigin = VecBModelOrigin(pSound->pev);

			Vector vecDir;
			if(gpGlobals->time - pEntity->v.radsuit_finished < 0.5)
			{
				float dt = gpGlobals->time - pEntity->v.radsuit_finished;
				vecDir = vecSoundOrigin + (vecSoundOrigin - pEntity->v.vuser1) / dt - pEntity->v.origin;
			}
			else
			{
				vecDir = vecSoundOrigin - pEntity->v.origin;
			}

			pEntity->v.radsuit_finished = gpGlobals->time;   // m_flPrevSoundTime
			pEntity->v.vuser1 = vecSoundOrigin;              // m_vecPrevSound

			pEntity->v.fuser2 = UTIL_VecToYaw(vecDir) - pEntity->v.fov;
			pEntity->v.iuser1 = CTentacle_Level(pEntity, vecDir.z);

			if(pEntity->v.fuser2 < -180)
				pEntity->v.fuser2 += 360;
			if(pEntity->v.fuser2 > 180)
				pEntity->v.fuser2 -= 360;

			if(iDev > 2)
			{
				sprintf(szMsg, "TENTACLE%d: SoundLev %d %.0f\n", idx,
				        pEntity->v.iuser1, pEntity->v.fuser2);
				ALERT(at_aiconsole, szMsg);
			}

			// The SDK's "I hear something new" te_alert1/2 sound is commented
			// out there and absent here too.
			pEntity->v.teleport_time = gpGlobals->time + RANDOM_FLOAT(5.0, 10.0);
		}

		// clip ideal_yaw
		float dy = pEntity->v.fuser2;
		float flMaxYaw = pEntity->v.fuser4;

		switch(pEntity->v.sequence)
		{
		case TENTACLE_ANIM_Floor_Rear:
		case TENTACLE_ANIM_Floor_Rear_Idle:
		case TENTACLE_ANIM_Lev1_Rear:
		case TENTACLE_ANIM_Lev1_Rear_Idle:
		case TENTACLE_ANIM_Lev2_Rear:
		case TENTACLE_ANIM_Lev2_Rear_Idle:
		case TENTACLE_ANIM_Lev3_Rear:
		case TENTACLE_ANIM_Lev3_Rear_Idle:
			if(dy < 0 && dy > -flMaxYaw)
				dy = -flMaxYaw;
			if(dy > 0 && dy < flMaxYaw)
				dy = flMaxYaw;
			break;
		default:
			if(dy < -flMaxYaw)
				dy = -flMaxYaw;
			if(dy > flMaxYaw)
				dy = flMaxYaw;
			break;
		}
		pEntity->v.ideal_yaw = pEntity->v.fov + dy;

		if(pMonster->m_fSequenceFinished)
		{
			if(pEntity->v.health != -1.0 && pEntity->v.health <= TENTACLE_PIT_THRESHOLD)
			{
				// hurt -- go back down the hole and heal there
				pAnim->iGoalAnim = TENTACLE_ANIM_Pit_Idle;

				if(pEntity->v.vuser2.y == 0)
					pEntity->v.vuser2.y = gpGlobals->time + 2.0;

				if(pEntity->v.sequence == TENTACLE_ANIM_Pit_Idle
				   && pEntity->v.vuser2.y < gpGlobals->time)
				{
					pEntity->v.vuser2.y = 0;
					pEntity->v.health = NTF_MONSTER_HEALTH;
					pEntity->v.vuser2.z = NTF_MONSTER_HEALTH;

					if(pEntity->v.takedamage == 0)
						pEntity->v.takedamage = DAMAGE_YES;

					if(iDev > 2)
					{
						sprintf(szMsg, "TENTACLE%d: Reset Health in Pit.\n", idx);
						UTIL_LogPrintf(szMsg);
						ALERT(at_aiconsole, szMsg);
					}
				}
			}
			else if(gpGlobals->time < pEntity->v.teleport_time)
			{
				float sy = pEntity->v.fuser2;

				if(sy >= -(flMaxYaw + 30) && sy <= (flMaxYaw + 30))
					pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_STRIKE + pEntity->v.iuser1);
				else if(sy >= -flMaxYaw * 2 && sy <= flMaxYaw * 2)
					pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_TAP + pEntity->v.iuser1);
				else
					pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_REARIDLE + pEntity->v.iuser1);
			}
			else if(pEntity->v.sequence == TENTACLE_ANIM_Pit_Idle)
			{
				// stay in the pit until we hear a noise
				pAnim->iGoalAnim = TENTACLE_ANIM_Pit_Idle;
			}
			else if(pEntity->v.sequence == pAnim->iGoalAnim)
			{
				if(CTentacle_MyLevel(pEntity) >= 0 && gpGlobals->time < pEntity->v.teleport_time)
				{
					if(RANDOM_LONG(0, 9) < pEntity->v.teleport_time - gpGlobals->time)
						pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_STRIKE + pEntity->v.iuser1);
					else
						pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_TAP + pEntity->v.iuser1);
				}
				else if(CTentacle_MyLevel(pEntity) < 0)
				{
					pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_IDLE + 0);
				}
				else
				{
					if(pEntity->v.pain_finished < gpGlobals->time)
					{
						const char *pszSound = NULL;
						switch(RANDOM_LONG(0, 1))
						{
						case 0: pszSound = "tentacle/te_sing1.wav"; break;
						case 1: pszSound = "tentacle/te_sing2.wav"; break;
						}
						EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, pszSound, 1.0, ATTN_NORM, 0, PITCH_NORM);
						pEntity->v.pain_finished = gpGlobals->time + RANDOM_FLOAT(10, 20);
					}

					if(RANDOM_LONG(0, 15) == 0)
						pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_IDLE + RANDOM_LONG(0, 3));
					else if(RANDOM_LONG(0, 3) == 0)
						pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_TAP + CTentacle_MyLevel(pEntity));
					else
						pAnim->iGoalAnim = NTF_LookupActivity(pEntity, ACT_T_IDLE + CTentacle_MyLevel(pEntity));
				}

				if(pEntity->v.fuser2 < 0)
					pEntity->v.fuser2 += RANDOM_FLOAT(2, 8);
				else
					pEntity->v.fuser2 -= RANDOM_FLOAT(2, 8);
			}

			// ---- walk the model's transition graph towards the goal ----
			pEntity->v.sequence = NTF_FindTransition(pEntity, pEntity->v.sequence,
			                                         pAnim->iGoalAnim, &pAnim->iDir);

			if(pAnim->iDir > 0)
			{
				pEntity->v.frame = 0;
			}
			else
			{
				pAnim->iDir = -1;       // just to be safe
				pEntity->v.frame = 255;
			}

			NTF_ResetSequenceInfo(pEntity);

			pEntity->v.armortype = RANDOM_FLOAT(-0.2, 0.2);         // m_flFramerateAdj
			pEntity->v.framerate = pAnim->iDir * 1.0 + pEntity->v.armortype;

			switch(pEntity->v.sequence)
			{
			case TENTACLE_ANIM_Floor_Tap:
			case TENTACLE_ANIM_Lev1_Tap:
			case TENTACLE_ANIM_Lev2_Tap:
			case TENTACLE_ANIM_Lev3_Tap:
				{
					Vector vecSrc;
					TraceResult tr1, tr2;

					UTIL_MakeVectors(pEntity->v.angles);

					vecSrc = pEntity->v.origin + Vector(0, 0, CTentacle_MyHeight(pEntity) - 4);
					UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 512,
					               ignore_monsters, pEntity, &tr1);

					vecSrc = pEntity->v.origin + Vector(0, 0, CTentacle_MyHeight(pEntity) + 8);
					UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 512,
					               ignore_monsters, pEntity, &tr2);

					pEntity->v.fuser3 = NTF_SetBlending(pEntity, 0,
					                        RANDOM_FLOAT(tr1.flFraction * 512, tr2.flFraction * 512));
				}
				break;
			default:
				pEntity->v.fuser3 = 336;    // 400 - 64
				break;
			}

			pEntity->v.view_ofs.z = CTentacle_MyHeight(pEntity);

			if(iDev > 3)
			{
				sprintf(szMsg, "TENTACLE%d seq %d, %.0f\n", idx,
				        pEntity->v.sequence, pEntity->v.view_ofs.z);
				ALERT(at_aiconsole, szMsg);
			}
		}

		// speed up while it can still hear something, then ramp back down
		if(pEntity->v.radsuit_finished + 2.0 > gpGlobals->time)
		{
			pEntity->v.framerate = pAnim->iDir * 1.5 + pEntity->v.armortype;
		}
		else if(pEntity->v.radsuit_finished + 5.0 > gpGlobals->time)
		{
			pEntity->v.framerate = pAnim->iDir
			    + pAnim->iDir * (5 - (gpGlobals->time - pEntity->v.radsuit_finished)) / 2
			    + pEntity->v.armortype;
		}
	}
	else if(pEntity->v.iuser2 == TENTACLE_THINK_DIE)
	{
		// =============== CTentacle::DieThink ===============
		bool bRemoved = FALSE;

		NTF_ChangeYaw(pEntity, 24);

		if(pMonster->m_fSequenceFinished)
		{
			if(pEntity->v.sequence == pAnim->iGoalAnim)
			{
				int iGoal = pAnim->iGoalAnim;

				if(iGoal >= TENTACLE_ANIM_Engine_Idle && iGoal <= TENTACLE_ANIM_Engine_Bob)
				{
					pAnim->iGoalAnim = TENTACLE_ANIM_Engine_Sway + RANDOM_LONG(0, 2);
				}
				else if(iGoal >= TENTACLE_ANIM_Engine_Death1 && iGoal <= TENTACLE_ANIM_Engine_Death3)
				{
					// SDK does UTIL_Remove(this) here; NeoTF flags itself and
					// lets the next think stamp FL_KILLME.
					pEntity->v.deadflag = DEAD_DEAD;
					pEntity->v.health = -1.0;
					pEntity->v.takedamage = DAMAGE_NO;
					bRemoved = TRUE;
				}
			}

			if(!bRemoved)
			{
				pEntity->v.sequence = NTF_FindTransition(pEntity, pEntity->v.sequence,
				                                         pAnim->iGoalAnim, &pAnim->iDir);

				if(pAnim->iDir > 0)
					pEntity->v.frame = 0;
				else
					pEntity->v.frame = 255;

				NTF_ResetSequenceInfo(pEntity);

				float dy;
				switch(pEntity->v.sequence)
				{
				case TENTACLE_ANIM_Floor_Rear:
				case TENTACLE_ANIM_Floor_Rear_Idle:
				case TENTACLE_ANIM_Lev1_Rear:
				case TENTACLE_ANIM_Lev1_Rear_Idle:
				case TENTACLE_ANIM_Lev2_Rear:
				case TENTACLE_ANIM_Lev2_Rear_Idle:
				case TENTACLE_ANIM_Lev3_Rear:
				case TENTACLE_ANIM_Lev3_Rear_Idle:
				case TENTACLE_ANIM_Engine_Idle:
				case TENTACLE_ANIM_Engine_Sway:
				case TENTACLE_ANIM_Engine_Swat:
				case TENTACLE_ANIM_Engine_Bob:
				case TENTACLE_ANIM_Engine_Death1:
				case TENTACLE_ANIM_Engine_Death2:
				case TENTACLE_ANIM_Engine_Death3:
					pEntity->v.framerate = RANDOM_FLOAT(pAnim->iDir - 0.2, pAnim->iDir + 0.2);
					dy = 180;
					break;
				default:
					pEntity->v.framerate = 1.5;
					dy = 0;
					break;
				}
				pEntity->v.ideal_yaw = pEntity->v.fov + dy;
			}
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return TRUE;
}

//=============================================================================
//  B A R N A C L E   --  SDK dlls/barnacle.cpp, class CBarnacle
//=============================================================================

//=============================================================================
// CBarnacleTongueTouchEnt @ 000ce0e0   -- SDK CBarnacle::TongueTouchEnt
//
// NeoTF changes vs the SDK: the SDK's IRelationship() > R_NO test is replaced
// by an explicit "player or NeoTF hgrunt" classname check plus three extra
// rejections --
//   NeoTFIsInvulnerable()          (powerup / respawn protection)
//   EntBool[i].DrivingVehicle      (the victim is driving a tank / banshee)
//   EntBool[i].Barnacled           (another barnacle already owns them; this
//                                   is the 1.9.0 "fixed two barnacles catching
//                                   the same prey" fix)
//=============================================================================
CBaseEntity *CBarnacleTongueTouchEnt(CBaseEntity *pBarnacle, float *pflLength)
{
	TraceResult tr;
	edict_t *pEntity = pBarnacle->pev->pContainingEntity;
	Vector vecOrigin = pBarnacle->pev->origin;

	// trace once to hit architecture and see if the tongue needs to move
	UTIL_TraceLine(vecOrigin, vecOrigin - Vector(0, 0, 2048), ignore_monsters, pEntity, &tr);

	float length = (float)fabs(vecOrigin.z - tr.vecEndPos.z);
	if(pflLength)
		*pflLength = length;

	Vector delta = Vector(8, 8, 0);     // BARNACLE_CHECK_SPACING
	Vector mins = vecOrigin - delta;
	Vector maxs = vecOrigin + delta;
	maxs.z = vecOrigin.z;
	mins.z -= length;

	CBaseEntity *pList[10];
	int count = UTIL_EntitiesInBox(pList, 10, mins, maxs, (FL_CLIENT | FL_MONSTER));
	if(!count)
		return NULL;

	for(int i = 0; i < count; i++)
	{
		if(pList[i] == pBarnacle)
			continue;

		edict_t *pOther = pList[i]->pev->pContainingEntity;

		if(NeoTFIsInvulnerable(pOther))
			continue;
		if(NTF_EntInVehicle(ENTINDEX(pOther)))
			continue;
		if(EntBool[ENTINDEX(pOther)].Barnacled)
			continue;

		if(!FStrEq(STRING(pList[i]->pev->classname), "player")
		   && !FStrEq(STRING(pList[i]->pev->classname), "ntf_monster_hgrunt"))
		{
			continue;
		}

		if(pList[i]->pev->takedamage != 0
		   && (pList[i]->pev->flags & FL_GODMODE) == 0
		   && !pList[i]->pev->deadflag)
		{
			return pList[i];
		}
	}

	return NULL;
}

//=============================================================================
// NTF_CreateBarnacle @ 000cc784   -- SDK CBarnacle::Spawn
//
// NeoTF changes vs the SDK: 1000000 health instead of 25 (see the tentacle),
// EF_LIGHT instead of the SDK's EF_INVLIGHT, a two-second arm delay in
// pev->fuser4, and a per-bite damage figure of 13 in pev->dmg (the SDK's
// BarnacleVictimBitten() lived in the game DLL and is not reachable here).
//=============================================================================
edict_t *NTF_CreateBarnacle(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles)
{
	char szMsg[128];

	edict_t *pBarnacle = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if(FNullEnt(pBarnacle))
		return NULL;

	pBarnacle->v.origin = vecOrigin;
	SET_MODEL(pBarnacle, "models/barnacle.mdl");

	pBarnacle->v.frame = 0;
	pBarnacle->v.framerate = 1.0;
	pBarnacle->v.sequence = 0;

	pBarnacle->v.spawnflags |= (1 << 30);
	m_DispatchSpawn(pBarnacle);

	NTF_InitBoneControllers(pBarnacle);

	pBarnacle->v.solid = SOLID_SLIDEBOX;
	pBarnacle->v.movetype = MOVETYPE_NONE;

	if(pOwner)
	{
		pBarnacle->v.euser1 = pOwner;
		pBarnacle->v.playerclass = 0;
		pBarnacle->v.team = pOwner->v.team;
	}
	else
	{
		pBarnacle->v.euser1 = INDEXENT(0);
		pBarnacle->v.playerclass = 1;           // map-spawned
		pBarnacle->v.team = 0;
	}

	pBarnacle->v.health = NTF_MONSTER_HEALTH;
	pBarnacle->v.takedamage = DAMAGE_AIM;
	pBarnacle->v.dmg = 13;                      // per-chew damage
	pBarnacle->v.euser2 = NULL;
	pBarnacle->v.euser3 = NULL;
	pBarnacle->v.velocity = g_vecZero;
	pBarnacle->v.angles = vecAngles;
	pBarnacle->v.fov = 0.5;                     // m_flFieldOfView

	pBarnacle->v.enemy = NULL;                  // m_hEnemy
	pBarnacle->v.iuser1 = 1;                    // m_cGibs
	pBarnacle->v.iuser2 = BARNACLE_THINK_WAIT;
	pBarnacle->v.iuser3 = 0;                    // m_fLiftingPrey
	pBarnacle->v.impulse = 0;                   // m_fTongueExtended
	pBarnacle->v.vuser1 = vecOrigin;
	pBarnacle->v.vuser2 = vecOrigin;
	pBarnacle->v.fuser1 = -100;                 // m_flTongueAdj
	pBarnacle->v.fuser2 = 0;                    // m_flKillVictimTime
	pBarnacle->v.fuser3 = 0;                    // m_flAltitude
	pBarnacle->v.fuser4 = gpGlobals->time + 2.0;// arm delay
	pBarnacle->v.button = 0;
	pBarnacle->v.flags |= FL_MONSTER;
	pBarnacle->v.effects = EF_LIGHT;
	pBarnacle->v.renderamt = 255;
	pBarnacle->v.pain_finished = 1000000000.0;  // next gib cough

	UTIL_SetSize(VARS(pBarnacle), Vector(-16, -16, -32), Vector(16, 16, 0));
	UTIL_SetOrigin(VARS(pBarnacle), vecOrigin);

	pBarnacle->v.classname = MAKE_STRING("ntf_monster_barnacle");
	NEOFLAG(pBarnacle, 7);

	NTF_SetActivity(pBarnacle, ACT_IDLE);
	pBarnacle->v.nextthink = gpGlobals->time + RANDOM_FLOAT(0.5, 0.9);

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		szMsg[0] = 0;
		sprintf(szMsg, "DEBUG: BARNACLE%d, CREATE_BARNACLE()\n", ENTINDEX(pBarnacle));
		SERVER_PRINT(szMsg);
		UTIL_LogPrintf(szMsg);
	}

	return pBarnacle;
}

//=============================================================================
// Shared helper: spray a burst of hgibs out of the barnacle's mouth.
// The SDK used CGib::SpawnRandomGibs(), which lives in the game DLL, so 1.9.0
// sends a TE_BREAKMODEL temp entity instead. Inlined twice in the binary
// (inside NTF_BarnacleThink); factored out here.
//=============================================================================
static void NTF_BarnacleGibs(edict_t *pEntity, int iLifeLo, int iLifeHi)
{
	UTIL_MakeVectors(pEntity->v.angles);

	Vector vecDir = -gpGlobals->v_up;
	vecDir = vecDir.Normalize();

	int iGibModel = PRECACHE_MODEL("models/hgibs.mdl");

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pEntity->v.origin);
		WRITE_BYTE(TE_BREAKMODEL);
		WRITE_COORD(pEntity->v.origin.x);
		WRITE_COORD(pEntity->v.origin.y);
		WRITE_COORD(pEntity->v.origin.z - 24);
		WRITE_COORD(8);
		WRITE_COORD(8);
		WRITE_COORD(8);
		WRITE_COORD(vecDir.x);
		WRITE_COORD(vecDir.y);
		WRITE_COORD(vecDir.z);
		WRITE_BYTE(2);                          // random velocity spread
		WRITE_SHORT(iGibModel);
		WRITE_BYTE(1);                          // count
		WRITE_BYTE(RANDOM_LONG(iLifeLo, iLifeHi));
		WRITE_BYTE(0);                          // flags
	MESSAGE_END();
}

//=============================================================================
// Shared helper: one of the three chew sentences.
//=============================================================================
static void NTF_BarnacleChew(edict_t *pEntity)
{
	switch(RANDOM_LONG(0, 2))
	{
	case 0: UTIL_SpeakSound(pEntity->v.origin, 512, 32, "barnacle/bcl_chew1"); break;
	case 1: UTIL_SpeakSound(pEntity->v.origin, 512, 32, "barnacle/bcl_chew2"); break;
	case 2: UTIL_SpeakSound(pEntity->v.origin, 512, 32, "barnacle/bcl_chew3"); break;
	}
}

//=============================================================================
// Shared helper: hand a victim back to the world.
//=============================================================================
static void NTF_BarnacleReleasePrey(edict_t *pPrey)
{
	if(FNullEnt(pPrey))
		return;

	pPrey->v.gravity = 1.0;

	if(FStrEq(STRING(pPrey->v.classname), "ntf_monster_hgrunt"))
	{
		pPrey->v.iuser1 = 0;
		NTF_SetActivity(pPrey, ACT_IDLE);
		if(pPrey->v.movetype != MOVETYPE_STEP)
			pPrey->v.movetype = MOVETYPE_STEP;
	}
	else if(NeoTFIsPlayer(pPrey))
	{
		if(pPrey->v.movetype != MOVETYPE_WALK)
			pPrey->v.movetype = MOVETYPE_WALK;
	}

	if(EntBool[ENTINDEX(pPrey)].Frozen)
		EntBool[ENTINDEX(pPrey)].Frozen = 0;
	if(EntBool[ENTINDEX(pPrey)].Barnacled)
		EntBool[ENTINDEX(pPrey)].Barnacled = 0;
}

//=============================================================================
// NTF_BarnacleThink @ 000ccb3c
//
// Fuses the SDK's CBarnacle::BarnacleThink, ::Killed and ::WaitTillDead;
// pev->iuser2 selects the state. Returns FALSE when the entity has been marked
// for removal.
//
// NeoTF changes vs the SDK:
//   * the SDK's pVictim->BarnacleVictimBitten()/Released() calls live in the
//     game DLL and are unreachable, so the victim is driven directly: gravity
//     -0.1 and MOVETYPE_FLY while held, gravity 1.0 and MOVETYPE_WALK/STEP on
//     release;
//   * EntBool[i].Frozen is raised for the whole time a player is held (the
//     1.9.0 "fixed being able to fire the sniper rifle while barnacled" fix)
//     and EntBool[i].Barnacled the instant a victim is claimed (the "fixed two
//     barnacles catching the same prey" fix);
//   * death is a two-stage fade (BARNACLE_THINK_DIE spits gibs while the death
//     animation runs, then BARNACLE_THINK_FADE drops renderamt to zero) rather
//     than the SDK's StopAnimation()/SetThink(NULL);
//   * the SDK's FIND_CLIENT_IN_PVS think-rate stagger is replaced by an
//     unconditional RANDOM_FLOAT(0.1, 0.15) interval.
//=============================================================================
bool NTF_BarnacleThink(edict_t *pEntity)
{
	CBaseAnimating *pMonster = NTF_MonsterPtr(pEntity);
	int idx = ENTINDEX(pEntity);
	int iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
	float flInterval = RANDOM_FLOAT(0.1, 0.15);
	bool bAdvance = TRUE;
	char szMsg[128];

	// arm delay -- fuser4 is bumped out of range once it has fired
	if(pEntity->v.fuser4 < gpGlobals->time && pEntity->v.iuser2 != BARNACLE_THINK_ALIVE)
	{
		pEntity->v.iuser2 = BARNACLE_THINK_ALIVE;
		pEntity->v.fuser4 = 1000000000.0;
	}

	// ---- CBarnacle::Killed ----
	if(pEntity->v.health <= BARNACLE_DEATH_THRESHOLD)
	{
		if(pEntity->v.deadflag == DEAD_NO)
		{
			if(UTIL_IsValidEntity(pEntity->v.enemy))
				NTF_BarnacleReleasePrey(pEntity->v.enemy);

			if(pEntity->v.health == -1.0)
			{
				pEntity->v.solid = SOLID_NOT;
				pEntity->v.flags |= FL_KILLME;
				return FALSE;
			}

			// park the health just above the threshold so this runs once
			pEntity->v.health = 999800.12f;
			pEntity->v.takedamage = DAMAGE_NO;
			pEntity->v.solid = SOLID_NOT;

			NTF_SetActivity(pEntity, ACT_DIESIMPLE);
			NTF_SetController(pEntity, 0, 0.0);
			NTF_StudioFrameAdvance(pEntity, 0.1);

			pEntity->v.deadflag = DEAD_DYING;
			pEntity->v.iuser2 = BARNACLE_THINK_DIE;
			pEntity->v.pain_finished = gpGlobals->time + RANDOM_FLOAT(0.4, 0.8);

			switch(RANDOM_LONG(0, 1))
			{
			case 0: UTIL_SpeakSound(pEntity->v.origin, 1024, 32, "barnacle/bcl_die1"); break;
			case 1: UTIL_SpeakSound(pEntity->v.origin, 1024, 32, "barnacle/bcl_die3"); break;
			}
		}
		else if(pEntity->v.deadflag == DEAD_DEAD)
		{
			if(iDev > 1)
			{
				sprintf(szMsg, "[NEOTF] BARNACLE#%d: In death, Killing entity.\n", idx);
				UTIL_LogPrintf(szMsg);
			}
			pEntity->v.flags |= FL_KILLME;
			return FALSE;
		}
	}

	if(pEntity->v.iuser2 == BARNACLE_THINK_ALIVE)
	{
		if(!UTIL_IsValidEntity(pEntity->v.enemy))
		{
			// ---- no prey: idle, fidget, cough up gibs, fish ----
			if(pMonster->m_fSequenceFinished)
			{
				NTF_SetActivity(pEntity, ACT_IDLE);
				pEntity->v.fuser1 = -100;       // m_flTongueAdj
			}

			if(pEntity->v.iuser1 && RANDOM_LONG(0, 99) == 1)
			{
				NTF_BarnacleGibs(pEntity, 24, 96);
				pEntity->v.iuser1--;            // m_cGibs
				NTF_BarnacleChew(pEntity);
			}

			float flLength = 0;
			CBaseEntity *pTouchEnt = CBarnacleTongueTouchEnt(CBaseEntity::Instance(pEntity), &flLength);

			if(pTouchEnt != NULL && pEntity->v.impulse)
			{
				// The SDK gates on pTouchEnt->FBecomeProne(); NeoTF just
				// refuses anyone already flying (i.e. held by someone else).
				if(pTouchEnt->pev->movetype != MOVETYPE_FLY)
				{
					edict_t *pPrey = pTouchEnt->pev->pContainingEntity;

					pEntity->v.enemy = pPrey;
					EntBool[ENTINDEX(pPrey)].Barnacled = 1;

					pPrey->v.origin.z += 2;
					pPrey->v.flags &= ~FL_ONGROUND;
					pPrey->v.movetype = MOVETYPE_FLY;

					if(FStrEq(STRING(pPrey->v.classname), "ntf_monster_hgrunt"))
					{
						if(pPrey->v.iuser1 <= 1)
							pPrey->v.iuser1 = 2;
						if(Anim[ENTINDEX(pPrey)].Activity <= ACT_BARNACLE_HIT - 1)
							NTF_SetActivity(pPrey, ACT_BARNACLE_HIT);
					}

					UTIL_SpeakSound(pEntity->v.origin, 800, 32, "barnacle/bcl_alert2");
					NTF_SetSequenceByName(pEntity, "attack1");
					pEntity->v.fuser1 = -20;    // m_flTongueAdj

					EntBool[ENTINDEX(pPrey)].Frozen = 1;

					pPrey->v.basevelocity = g_vecZero;
					pPrey->v.gravity = -0.1;
					pPrey->v.origin.x = pEntity->v.origin.x;
					pPrey->v.origin.y = pEntity->v.origin.y;

					pEntity->v.fuser2 = -1;     // m_flKillVictimTime, bogus while lifting
					pEntity->v.iuser3 = 1;      // m_fLiftingPrey
					pEntity->v.fuser3 = pEntity->v.origin.z
					                  - (pPrey->v.origin + pPrey->v.view_ofs).z;   // m_flAltitude

					if(iDev > 1)
					{
						sprintf(szMsg, "[NEOTF] BARNACLE#%d: Caught Prey index %d.\n",
						        idx, ENTINDEX(pPrey));
						UTIL_LogPrintf(szMsg);
					}
				}
			}
			else
			{
				// keep the tongue clear of anything moving under it
				if(flLength <= pEntity->v.fuser3)
				{
					pEntity->v.fuser3 = flLength;
					pEntity->v.impulse = 1;     // m_fTongueExtended
				}
				else
				{
					pEntity->v.impulse = 0;
					pEntity->v.fuser3 += BARNACLE_PULL_SPEED;
				}
			}
		}
		else if(IsAlive(pEntity->v.enemy)
		        && pEntity->v.enemy->v.takedamage != 0
		        && (pEntity->v.enemy->v.flags & FL_GODMODE) == 0
		        && !NeoTFIsInvulnerable(pEntity->v.enemy))
		{
			edict_t *pPrey = pEntity->v.enemy;

			if(pEntity->v.iuser3)
			{
				// ---- still pulling prey up ----
				if(pPrey->v.deadflag != DEAD_NO)
				{
					// crap, someone killed the prey on the way up
					if(NeoTFIsPlayer(pPrey))
						pPrey->v.movetype = MOVETYPE_WALK;
					if(EntBool[ENTINDEX(pPrey)].Frozen)
						EntBool[ENTINDEX(pPrey)].Frozen = 0;
					if(EntBool[ENTINDEX(pPrey)].Barnacled)
						EntBool[ENTINDEX(pPrey)].Barnacled = 0;
					pPrey->v.gravity = 1.0;

					pEntity->v.enemy = NULL;
					pEntity->v.iuser3 = 0;
					bAdvance = FALSE;

					if(iDev > 2)
					{
						sprintf(szMsg, "[NEOTF] BARNACLE#%d: Lifting Prey died.\n", idx);
						UTIL_LogPrintf(szMsg);
					}
				}
				else
				{
					Vector vecNewEnemyOrigin = pPrey->v.origin;
					vecNewEnemyOrigin.x = pEntity->v.origin.x;
					vecNewEnemyOrigin.y = pEntity->v.origin.y;

					// guess as to where their neck is
					vecNewEnemyOrigin.x -= (float)(6 * cos(pPrey->v.angles.y * M_PI / 180.0));
					vecNewEnemyOrigin.y -= (float)(6 * sin(pPrey->v.angles.y * M_PI / 180.0));

					pEntity->v.fuser3 -= BARNACLE_PULL_SPEED;
					vecNewEnemyOrigin.z += BARNACLE_PULL_SPEED;

					if(fabs(pEntity->v.origin.z
					        - (vecNewEnemyOrigin.z + pPrey->v.view_ofs.z - 8)) < BARNACLE_BODY_HEIGHT)
					{
						// head is inside the barnacle's body now
						pEntity->v.iuser3 = 0;
						UTIL_SpeakSound(pEntity->v.origin, 512, 32, "barnacle/bcl_bite3");
						pEntity->v.fuser2 = gpGlobals->time + 10;   // killing bite in 10s

						if(iDev > 2)
						{
							sprintf(szMsg, "BARNACLE%d: Prey lifted into position.\n", idx);
							UTIL_LogPrintf(szMsg);
						}

						if(UTIL_IsValidEntity(pEntity->v.enemy))
						{
							NTF_SetActivity(pEntity, ACT_EAT);

							if(FStrEq(STRING(pEntity->v.enemy->v.classname), "ntf_monster_hgrunt")
							   && Anim[ENTINDEX(pEntity->v.enemy)].Activity != ACT_BARNACLE_CHOMP)
							{
								NTF_SetActivity(pEntity->v.enemy, ACT_BARNACLE_CHOMP);
							}
						}
					}

					pPrey->v.flags &= ~FL_ONGROUND;
					UTIL_SetOrigin(VARS(pPrey), vecNewEnemyOrigin);
					pEntity->v.vuser2 = vecNewEnemyOrigin;
				}
			}
			else
			{
				// ---- prey is dangling in feeding position ----
				if(!FVectorEq(pPrey->v.origin, pEntity->v.vuser2))
					UTIL_SetOrigin(VARS(pPrey), pEntity->v.vuser2);

				pPrey->v.flags &= ~FL_ONGROUND;

				if(pEntity->v.fuser2 != -1 && pEntity->v.fuser2 < gpGlobals->time)
				{
					// kill!
					if(pEntity->v.enemy)
					{
						if(iDev > 1)
						{
							sprintf(szMsg, "[NEOTF] BARNACLE%d: Killing Prey index %d.\n",
							        idx, ENTINDEX(pEntity->v.enemy));
							UTIL_LogPrintf(szMsg);
						}

						pEntity->v.enemy->v.gravity = 1.0;
						if(EntBool[ENTINDEX(pEntity->v.enemy)].Frozen)
							EntBool[ENTINDEX(pEntity->v.enemy)].Frozen = 0;
						if(EntBool[ENTINDEX(pEntity->v.enemy)].Barnacled)
							EntBool[ENTINDEX(pEntity->v.enemy)].Barnacled = 0;

						if(NeoTFIsPlayer(pEntity->v.enemy))
						{
							pEntity->v.enemy->v.movetype = MOVETYPE_WALK;
							NeoTFKillThisPlayer(pEntity->v.enemy, 9);
						}
						else if(FStrEq(STRING(pEntity->v.enemy->v.classname), "ntf_monster_hgrunt"))
						{
							pEntity->v.enemy->v.health = -1.0;
							UTIL_SpeakSound(pEntity->v.origin, 800, 32, "debris/bustflesh1");
						}

						pEntity->v.iuser1 = 3;      // m_cGibs
					}

					pEntity->v.enemy = NULL;
					bAdvance = FALSE;
				}
				else if(pEntity->v.enemy && RANDOM_LONG(0, 49) == 0)
				{
					// bite prey every once in a while
					NTF_BarnacleChew(pEntity);

					if(NeoTFIsPlayer(pEntity->v.enemy))
					{
						if(NeoTFGetPlayerDamage(pEntity->v.enemy, pEntity->v.dmg,
						                        TRUE, TRUE, TRUE) == -1)
						{
							if(iDev > 1)
							{
								sprintf(szMsg, "[NEOTF] BARNACLE%d: Killing Prey index %d.\n",
								        idx, ENTINDEX(pEntity->v.enemy));
								UTIL_LogPrintf(szMsg);
							}

							if(EntBool[ENTINDEX(pEntity->v.enemy)].Frozen)
								EntBool[ENTINDEX(pEntity->v.enemy)].Frozen = 0;
							if(EntBool[ENTINDEX(pEntity->v.enemy)].Barnacled)
								EntBool[ENTINDEX(pEntity->v.enemy)].Barnacled = 0;

							pEntity->v.enemy->v.gravity = 1.0;
							pEntity->v.enemy->v.movetype = MOVETYPE_WALK;
							NeoTFKillThisPlayer(pEntity->v.enemy, 9);
						}
					}
				}
			}
		}
		else
		{
			// prey died or went invalid while dangling
			edict_t *pPrey = pEntity->v.enemy;

			pEntity->v.iuser3 = 0;
			pPrey->v.gravity = 1.0;
			pPrey->v.movetype = MOVETYPE_WALK;

			if(EntBool[ENTINDEX(pPrey)].Frozen)
				EntBool[ENTINDEX(pPrey)].Frozen = 0;
			if(EntBool[ENTINDEX(pPrey)].Barnacled)
				EntBool[ENTINDEX(pPrey)].Barnacled = 0;

			pEntity->v.enemy = NULL;
			bAdvance = FALSE;

			if(iDev > 2)
			{
				sprintf(szMsg, "[NEOTF] BARNACLE#%d: In Ready, Prey Died/Invalid.\n", idx);
				UTIL_LogPrintf(szMsg);
			}
		}
	}
	else if(pEntity->v.iuser2 == BARNACLE_THINK_DIE)
	{
		NTF_StudioFrameAdvance(pEntity, 0.1);

		if(pEntity->v.pain_finished < gpGlobals->time)
		{
			NTF_BarnacleGibs(pEntity, 15, 20);
			pEntity->v.pain_finished = gpGlobals->time + RANDOM_LONG(2, 4);
		}

		if(pMonster->m_fSequenceFinished)
		{
			pEntity->v.framerate = 0;                   // StopAnimation()
			pEntity->v.rendermode = kRenderTransAdd;
			if(pEntity->v.iuser2 != BARNACLE_THINK_FADE)
				pEntity->v.iuser2 = BARNACLE_THINK_FADE;
		}
	}
	else if(pEntity->v.iuser2 == BARNACLE_THINK_FADE)
	{
		if(pEntity->v.renderamt > 0)
		{
			pEntity->v.renderamt -= 5;
		}
		else if(pEntity->v.renderamt <= 0)
		{
			pEntity->v.renderamt = 0;
			pEntity->v.iuser2 = BARNACLE_THINK_WAIT;
			pEntity->v.deadflag = DEAD_DEAD;
			pEntity->v.fuser1 = gpGlobals->time;
			pEntity->v.health = -1.0;
		}
	}

	if(bAdvance && pEntity->v.deadflag <= DEAD_NO)
	{
		NTF_SetController(pEntity, 0, -(pEntity->v.fuser3 + pEntity->v.fuser1));
		NTF_StudioFrameAdvance(pEntity, flInterval);
	}

	pEntity->v.nextthink = gpGlobals->time + flInterval;
	return TRUE;
}

//=============================================================================
//  C Y C L E R   /   C L I P   B R U S H
//=============================================================================

//=============================================================================
// NTF_CreateCycler @ 000dfc84   -- loosely SDK dlls/h_cycler.cpp, CCycler
//
// Spawns a plain "cycler" prop. iModel picks the model:
//   0      the gargantua (the admin "gargantua" toy), 64-unit hull
//   1..9   the TFC player models, indexed by TFC_CLASS_*
//   11,12  neo_apache.mdl,  skin 0 / 1, MOVETYPE_FLY
//   13..15 neo_osprey.mdl,  skin 0 / 1 / 2, MOVETYPE_FLY
//   other  models/player.mdl
// Everything else gets MOVETYPE_TOSS and a 36-unit hull.
//=============================================================================
edict_t *NTF_CreateCycler(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                          const Vector &vecVelocity, int iModel)
{
	Vector vecMins = Vector(-16, -16, -36);
	Vector vecMaxs = Vector(16, 16, 36);
	int iMoveType = MOVETYPE_TOSS;
	int iSkin = 0;

	edict_t *pCycler = CREATE_NAMED_ENTITY(MAKE_STRING("cycler"));

	pCycler->v.origin = vecOrigin;

	switch(iModel)
	{
	case NTF_CYCLER_GARG:
		SET_MODEL(pCycler, "models/garg.mdl");
		vecMins = Vector(-32, -32, 0);
		vecMaxs = Vector(32, 32, 64);
		break;
	case TFC_CLASS_SCOUT:
		SET_MODEL(pCycler, "models/player/scout/scout.mdl");
		break;
	case TFC_CLASS_SNIPER:
		SET_MODEL(pCycler, "models/player/sniper/sniper.mdl");
		break;
	case TFC_CLASS_SOLDIER:
		SET_MODEL(pCycler, "models/player/soldier/soldier.mdl");
		break;
	case TFC_CLASS_DEMOMAN:
		SET_MODEL(pCycler, "models/player/demo/demo.mdl");
		break;
	case TFC_CLASS_MEDIC:
		SET_MODEL(pCycler, "models/player/medic/medic.mdl");
		break;
	case TFC_CLASS_HWGUY:
		SET_MODEL(pCycler, "models/player/hvyweapon/hvyweapon.mdl");
		break;
	case TFC_CLASS_PYRO:
		SET_MODEL(pCycler, "models/player/pyro/pyro.mdl");
		break;
	case TFC_CLASS_SPY:
		SET_MODEL(pCycler, "models/player/spy/spy.mdl");
		break;
	case TFC_CLASS_ENGINEER:
		SET_MODEL(pCycler, "models/player/engineer/engineer.mdl");
		break;
	case NTF_CYCLER_APACHE:
		SET_MODEL(pCycler, "models/neotf/neo_apache.mdl");
		vecMins = Vector(-16, -16, -48);
		vecMaxs = Vector(16, 16, 0);
		iSkin = 0;
		iMoveType = MOVETYPE_FLY;
		break;
	case NTF_CYCLER_APACHE2:
		SET_MODEL(pCycler, "models/neotf/neo_apache.mdl");
		vecMins = Vector(-16, -16, -48);
		vecMaxs = Vector(16, 16, 0);
		iSkin = 1;
		iMoveType = MOVETYPE_FLY;
		break;
	case NTF_CYCLER_OSPREY:
		SET_MODEL(pCycler, "models/neotf/neo_osprey.mdl");
		vecMins = Vector(-32, -32, -48);
		vecMaxs = Vector(32, 32, 0);
		iSkin = 0;
		iMoveType = MOVETYPE_FLY;
		break;
	case NTF_CYCLER_OSPREY2:
		SET_MODEL(pCycler, "models/neotf/neo_osprey.mdl");
		vecMins = Vector(-32, -32, -48);
		vecMaxs = Vector(32, 32, 0);
		iSkin = 1;
		iMoveType = MOVETYPE_FLY;
		break;
	case NTF_CYCLER_OSPREY3:
		SET_MODEL(pCycler, "models/neotf/neo_osprey.mdl");
		vecMins = Vector(-32, -32, -48);
		vecMaxs = Vector(32, 32, 0);
		iSkin = 2;
		iMoveType = MOVETYPE_FLY;
		break;
	default:
		SET_MODEL(pCycler, "models/player.mdl");
		break;
	}

	pCycler->v.frame = 0;
	pCycler->v.framerate = 1.0;
	pCycler->v.skin = iSkin;
	pCycler->v.sequence = 0;

	NTF_StudioFrameAdvance(pCycler, 0.1);

	UTIL_SetSize(VARS(pCycler), vecMins, vecMaxs);
	UTIL_SetOrigin(VARS(pCycler), pCycler->v.origin);

	pCycler->v.angles = vecAngles;

	pCycler->v.spawnflags |= (1 << 30);
	m_DispatchSpawn(pCycler);

	NTF_InitBoneControllers(pCycler);
	UTIL_SetSize(VARS(pCycler), vecMins, vecMaxs);

	pCycler->v.solid = SOLID_SLIDEBOX;
	pCycler->v.movetype = iMoveType;
	pCycler->v.velocity = vecVelocity;

	NEOFLAG(pCycler, 3);

	if(pOwner)
		pCycler->v.euser1 = pOwner;

	return pCycler;
}

//=============================================================================
// NTF_CreateClipBrush @ 000de65c
//
// An invisible 2x2x2 SOLID_BBOX proxy that carries the damage for a composite
// object (a func_tank group, or any owner entity). No SDK counterpart -- it is
// NeoTF's own. LinkList[i] is wiped so NTF_ClipBrushThink has a clean child
// list to tear down later.
//=============================================================================
edict_t *NTF_CreateClipBrush(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                             const Vector &vecVelocity)
{
	edict_t *pClip = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));

	pClip->v.spawnflags |= (1 << 30);
	m_DispatchSpawn(pClip);

	pClip->v.euser1 = pOwner ? pOwner : INDEXENT(0);

	pClip->v.origin = vecOrigin;
	pClip->v.angles = vecAngles;
	pClip->v.velocity = vecVelocity;

	pClip->v.takedamage = DAMAGE_YES;
	pClip->v.health = NTF_MONSTER_HEALTH;
	pClip->v.fuser1 = NTF_MONSTER_HEALTH;       // last-seen health
	pClip->v.movetype = MOVETYPE_FLY;
	pClip->v.solid = SOLID_BBOX;

	SET_MODEL(pClip, "models/nail.mdl");
	UTIL_SetSize(VARS(pClip), Vector(-1, -1, -1), Vector(1, 1, 1));

	pClip->v.effects |= EF_NODRAW;
	pClip->v.classname = MAKE_STRING("ntf_clipbrush");
	NEOFLAG(pClip, 7);

	pClip->v.nextthink = gpGlobals->time;

	for(int i = 0; i < 32; i++)
		LinkList[ENTINDEX(pClip)].pChild[i] = NULL;

	return pClip;
}

//=============================================================================
// NTF_ClipBrushThink @ 000de800
//
// Follows its owner, mirrors damage feedback onto whichever of the two is
// visible, and on death tears down every child entity recorded in LinkList[].
// No SDK counterpart.
//
// NOTE the func_tank case: when the owner is a func_tank the clip brush copies
// the owner's angles with roll zeroed and pitch inverted, and it is the CLIP
// BRUSH that glows on damage (the owner is a brush model with no renderfx of
// its own).
//=============================================================================
bool NTF_ClipBrushThink(edict_t *pEntity)
{
	edict_t *pOwner = pEntity->v.euser1;
	bool bTank = FALSE;

	if(!strncmp("ntf_tank", STRING(pEntity->v.netname), 8))
	{
		bTank = TRUE;
	}
	else if(!FNullEnt(pOwner) && !pOwner->free
	        && !strncmp("func_tank", STRING(pOwner->v.classname), 9))
	{
		bTank = TRUE;
	}

	if(!FNullEnt(pOwner) && !pOwner->free && UTIL_IsValidEntity(pOwner)
	   && pEntity->v.health > BARNACLE_DEATH_THRESHOLD
	   && pEntity->v.iuser1 != 187)
	{
		bool bPlayerOwner = FStrEq(STRING(pOwner->v.classname), "player");

		if(pEntity->v.health == pEntity->v.fuser1)
		{
			if(!bPlayerOwner)
			{
				if(bTank)
				{
					pEntity->v.renderfx = kRenderFxNone;
					pEntity->v.rendercolor = Vector(0, 0, 0);
				}
				else
				{
					pOwner->v.renderfx = kRenderFxNone;
					pOwner->v.rendercolor = Vector(0, 0, 0);
				}
			}
		}
		else
		{
			pEntity->v.fuser1 = pEntity->v.health;

			if(!bPlayerOwner)
			{
				if(bTank)
				{
					pEntity->v.renderfx = kRenderFxGlowShell;
					pEntity->v.rendercolor = Vector(255, 255, 255);
				}
				else
				{
					pOwner->v.renderfx = kRenderFxGlowShell;
					pOwner->v.rendercolor = Vector(255, 255, 255);
				}
			}
		}

		if(!bPlayerOwner && !FVectorEq(pEntity->v.origin, pOwner->v.origin))
		{
			pEntity->v.origin = pOwner->v.origin;
			UTIL_SetOrigin(VARS(pEntity), pOwner->v.origin);
		}

		if(bTank)
		{
			pEntity->v.angles = pOwner->v.angles;
			pEntity->v.angles.z = 0;
			pEntity->v.angles.x = -pOwner->v.angles.x;
		}

		pEntity->v.nextthink = gpGlobals->time + 0.1;
		return TRUE;
	}

	// ---- dying: give every nearby driver their weapons back ----
	if(bTank)
	{
		for(int i = 1; i <= gpGlobals->maxClients; i++)
		{
			edict_t *pPlayer = INDEXENT(i);

			if(!pPlayer || pPlayer->free || !pPlayer->v.netname)
				continue;

			float flDist = (pEntity->v.origin - pPlayer->v.origin).Length();

			if(flDist > 512.0 || (pPlayer->v.flags & FL_FAKECLIENT) || pPlayer->v.deadflag)
				continue;

			if(NTF_EntHideWeapon(i) & 1)
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdHideWeapon, NULL, pPlayer);
					WRITE_BYTE(2);
				MESSAGE_END();

				NeoTFExecClientCommand(pPlayer, "invprev;");
				NTF_EntHideWeapon(i) = 2;
			}
		}
	}

	for(int j = 0; j < 32; j++)
	{
		edict_t *pChild = LinkList[ENTINDEX(pEntity)].pChild[j];

		if(!pChild || !UTIL_IsValidEntity(pChild))
			continue;

		const char *pszChild = STRING(pChild->v.classname);

		if(FStrEq(pszChild, "func_tank")
		   || FStrEq(pszChild, "func_tanklaser")
		   || FStrEq(pszChild, "func_tankmortar")
		   || FStrEq(pszChild, "func_tankcontrols")
		   || FStrEq(pszChild, "env_laser")
		   || FStrEq(pszChild, "ambient_generic"))
		{
			pChild->v.flags |= FL_KILLME;
		}
	}

	UTIL_ComputerGibs(pEntity->v.origin, 352.0, 3, 10.0);
	pEntity->v.flags |= FL_KILLME;

	return FALSE;
}

//=============================================================================
//  T A N K S
//=============================================================================

//=============================================================================
// NTF_CreateTank @ 000eb1f0 and NTF_CreateHGrunt @ 000e5178
//
// DEAD in 1.9.0. Both compile to a bare "return 0" in the shipped .so -- 12
// and 12 bytes of code respectively, no prologue that touches the arguments.
// The live spawners are NTF_CreateTankGroup / NTF_CreateTankLaserGroup, which
// build a func_tank plus a clip brush rather than a monster; the hgrunt is
// only ever spawned by NTF_TransBeaconThink, which calls this stub and so can
// never actually produce one.
//=============================================================================
edict_t *NTF_CreateTank(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                        const Vector &vecVelocity, int iType)
{
	return NULL;
}

edict_t *NTF_CreateHGrunt(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                          const Vector &vecVelocity, int iType)
{
	return NULL;
}

//=============================================================================
// NTF_TankTouch @ 000edb34   -- SDK CFuncTank / CFuncTrackTrain touch
//
// A player standing on the tank gets carried along with it via basevelocity;
// anything else that can take damage is treated as blocked. pev->playerclass
// on the tank is the "crush non-drivers" flag.
//=============================================================================
void NTF_TankTouch(edict_t *pEntity, edict_t *pOther)
{
	if(!FStrEq(STRING(pOther->v.classname), "player"))
	{
		if(pOther->v.takedamage != 0)
			m_DispatchBlocked(pEntity, pOther);
		return;
	}

	if(pOther->v.groundentity && pOther->v.groundentity == pEntity)
	{
		if(!FVectorEq(pEntity->v.velocity, g_vecZero))
		{
			pOther->v.basevelocity = pEntity->v.velocity;
			pOther->v.flags |= FL_BASEVELOCITY;
		}
		return;
	}

	if(!pEntity->v.playerclass)
		return;

	m_DispatchBlocked(pEntity, pOther);
}

//=============================================================================
// NTF_TankThink @ 000eb1fc
//
// The driveable NeoTank. No SDK counterpart at all -- CFuncTank is a fixed
// emplacement; this is NeoTF's own vehicle, built on top of one.
//
// Recovered from a relocation-folded disassembly (ndis.py) cross-checked
// against Hex-Rays; see ntf_monsters.h for the entvars_t state map. Three
// literal oddities are reproduced with comments rather than "fixed" -- see
// TANK BUG 1..3 below.
//
// Returns FALSE when the tank has been marked for removal.
//=============================================================================
bool NTF_TankThink(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);
	int iDev = 0;
	char szMsg[128];

	// keep the hull yaw inside 0..360
	if(pEntity->v.angles.y >= 360.0)
		pEntity->v.angles.y -= 360.0;
	if(pEntity->v.angles.y < 0.0)
		pEntity->v.angles.y += 360.0;

	NTF_StudioFrameAdvance(pEntity, 0.0);

	// ------------------------------------------------------------ destroyed
	if(pEntity->v.deadflag || pEntity->v.health <= TANK_DEATH_THRESHOLD)
	{
		edict_t *pDriver = pEntity->v.euser3;

		if(!FNullEnt(pDriver) && !pDriver->free)
		{
			if(!pDriver->v.deadflag)
			{
				pDriver->v.rendermode = kRenderNormal;
				pDriver->v.renderamt = 255;
				pDriver->v.gravity = 1.0;
				pDriver->v.movetype = MOVETYPE_WALK;
				pDriver->v.solid = SOLID_BBOX;
				NeoTFKillThisPlayer(pDriver, 11);
			}

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
				WRITE_STRING("grenade");
			MESSAGE_END();

			NeoTFLogTriggerCommand(pDriver, "ntf_destroyed_tank", pDriver);
			UTIL_KillEntityByOwner(pDriver, 5, "ntf_view_ent");

			if(NTF_EntInVehicle(ENTINDEX(pDriver)))
				NTF_EntInVehicle(ENTINDEX(pDriver)) = 0;
		}

		// stop the engine loop
		EMIT_SOUND_DYN2(pEntity, CHAN_STATIC, "ambience/truck2.wav", 0, 0, SND_STOP, PITCH_NORM);

		int iGibModel = PRECACHE_MODEL("models/computergibs.mdl");
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY, pEntity->v.origin);
			WRITE_BYTE(TE_EXPLODEMODEL);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z);
			WRITE_COORD(350.0);             // gib velocity
			WRITE_SHORT(iGibModel);
			WRITE_SHORT(6);                 // count
			WRITE_BYTE(25);                 // life, 2.5s
		MESSAGE_END();

		float flHealth = pEntity->v.health;

		pEntity->v.speed = 0;
		pEntity->v.euser3 = NULL;
		pEntity->v.euser4 = NULL;
		pEntity->v.playerclass = TANKCTRL_NODRIVER;
		pEntity->v.iuser2 = 0;
		pEntity->v.team = 0;
		pEntity->v.button = 0;
		pEntity->v.oldbuttons = 0;

		if(flHealth == -1.0)
		{
			pEntity->v.flags |= FL_KILLME;
			return FALSE;
		}

		if(flHealth <= TANK_DEATH_THRESHOLD || pEntity->v.deadflag)
		{
			// respawn back where it was built
			NTF_InitBoneControllers(pEntity);
			pEntity->v.health = NTF_MONSTER_HEALTH;
			pEntity->v.fuser1 = NTF_MONSTER_HEALTH;
			pEntity->v.sequence = 0;
			pEntity->v.deadflag = DEAD_NO;
			UTIL_SetOrigin(VARS(pEntity), pEntity->v.vuser1);
			EMIT_SOUND_DYN2(pEntity, CHAN_STATIC, "ambience/truck2.wav", 1.0, ATTN_NORM, 0, PITCH_NORM);
			DROP_TO_FLOOR(pEntity);
		}
	}

	// -------------------------------------------------- damage feedback glow
	if(pEntity->v.health == pEntity->v.fuser1)
	{
		if(pEntity->v.renderfx)
		{
			pEntity->v.renderfx = kRenderFxNone;
			pEntity->v.rendercolor = Vector(0, 0, 0);
		}
	}
	else
	{
		pEntity->v.fuser1 = pEntity->v.health;
		pEntity->v.renderfx = kRenderFxGlowShell;

		switch(pEntity->v.team)
		{
		case 1:  pEntity->v.rendercolor = Vector(0, 0, 255);     break;  // blue
		case 2:  pEntity->v.rendercolor = Vector(255, 0, 0);     break;  // red
		case 3:  pEntity->v.rendercolor = Vector(255, 255, 0);   break;  // yellow
		case 4:  pEntity->v.rendercolor = Vector(0, 255, 0);     break;  // green
		default: pEntity->v.rendercolor = Vector(255, 255, 255); break;
		}

		// tell a seated driver how much hull is left
		if(!FNullEnt(pEntity->v.euser3) && !pEntity->v.euser3->free && pEntity->v.playerclass)
		{
			float flPct = NeoTFGetEntityHealthPercent(pEntity->v.health, TANK_MAX_HEALTH);
			if(flPct > 0)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "Tank Health: %.f%%%%.\n", flPct);
				ClientPrint(pEntity->v.euser3, HUD_PRINTNOTIFY, szMsg);
			}
		}
	}

	// ------------------------------------------------- validate the occupant
	if(pEntity->v.playerclass)
	{
		edict_t *pDriver = pEntity->v.euser3;
		bool bInvalid = FALSE;

		if(FNullEnt(pDriver) || pDriver->free
		   || GETPLAYERUSERID(pDriver) == -1
		   || pDriver->v.deadflag
		   || !pDriver->v.team
		   || !pDriver->v.playerclass)
		{
			bInvalid = TRUE;
		}

		if(bInvalid)
		{
			if(!FNullEnt(pDriver) && !pDriver->free)
			{
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
					WRITE_STRING("grenade");
				MESSAGE_END();

				pDriver->v.rendermode = kRenderNormal;
				pDriver->v.renderamt = 255;
				pDriver->v.gravity = 1.0;
				pDriver->v.movetype = MOVETYPE_WALK;
				pDriver->v.solid = SOLID_BBOX;
				pDriver->v.avelocity = g_vecZero;

				UTIL_KillEntityByOwner(pDriver, 5, "ntf_view_ent");

				if(NTF_EntInVehicle(ENTINDEX(pDriver)))
					NTF_EntInVehicle(ENTINDEX(pDriver)) = 0;
			}

			// TANK BUG 1 (reproduced literally): the velocity is zeroed except
			// for Z, which is DOUBLED rather than preserved.
			float flVelZ = pEntity->v.velocity.z + pEntity->v.velocity.z;

			pEntity->v.euser3 = NULL;
			pEntity->v.euser4 = NULL;
			pEntity->v.team = 0;
			pEntity->v.playerclass = TANKCTRL_NODRIVER;
			pEntity->v.iuser2 = 0;
			pEntity->v.velocity = Vector(0, 0, flVelZ);

			szMsg[0] = 0;
			sprintf(szMsg, "NEOTANK%d: Invalid Driver.\n", idx);
			ALERT(at_console, szMsg);
		}

		pDriver = pEntity->v.euser3;

		if(pDriver)
		{
			// keep the (invisible) player glued to the hull
			UTIL_SetOrigin(VARS(pDriver), pEntity->v.origin + Vector(0, 0, 40));

			if(pDriver->v.rendermode != kRenderTransColor)
				pDriver->v.rendermode = kRenderTransColor;
			if(pDriver->v.renderamt != 0)
				pDriver->v.renderamt = 0;

			// ---- +USE while seated: get out ----
			if((pDriver->v.button & IN_USE) && pEntity->v.dmgtime < gpGlobals->time)
			{
				pDriver->v.button &= ~IN_USE;

				pEntity->v.speed = 0;
				pEntity->v.angles.x = 0;
				pEntity->v.angles.z = 0;
				pEntity->v.playerclass = TANKCTRL_NODRIVER;
				pEntity->v.iuser2 = 0;
				pEntity->v.velocity = Vector(0, 0, pEntity->v.velocity.z + pEntity->v.velocity.z);
				pEntity->v.avelocity = g_vecZero;
				pEntity->v.dmgtime = gpGlobals->time + 8.0;
				pEntity->v.fuser3 = gpGlobals->time + 8.0;
				pEntity->v.solid = SOLID_NOT;

				NTF_InitBoneControllers(pEntity);

				edict_t *pView = UTIL_GetEntityByOwner(pDriver, 5, "ntf_view_ent");
				if(pView)
				{
					pView->v.iuser2 = 3;
					pView->v.iuser3 = 1;

					MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pDriver->v.origin);
						WRITE_BYTE(TE_TELEPORT);
						WRITE_COORD(pDriver->v.origin.x);
						WRITE_COORD(pDriver->v.origin.y);
						WRITE_COORD(pDriver->v.origin.z);
					MESSAGE_END();
				}

				pDriver->v.rendermode = kRenderNormal;
				pDriver->v.renderamt = 255;
				pDriver->v.gravity = 1.0;
				pDriver->v.movetype = MOVETYPE_WALK;
				pDriver->v.solid = SOLID_BBOX;
				pDriver->v.avelocity = g_vecZero;

				UTIL_SetOrigin(VARS(pDriver), pEntity->v.origin + Vector(0, 0, 40));
				NTF_GiveClassTFCWeapon(pDriver);

				if(NTF_EntInVehicle(ENTINDEX(pDriver)))
					NTF_EntInVehicle(ENTINDEX(pDriver)) = 0;

				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
					WRITE_STRING("grenade");
				MESSAGE_END();

				pEntity->v.euser3 = NULL;
				pEntity->v.euser4 = NULL;
				pEntity->v.playerclass = TANKCTRL_NODRIVER;
				pEntity->v.iuser2 = 0;
				pEntity->v.team = 0;
				pEntity->v.button = 0;
				pEntity->v.oldbuttons = 0;
				pEntity->v.nextthink = gpGlobals->time + 2.0;
				return TRUE;
			}
		}
	}

	// ------------------------------------------------------- speed decay
	if(pEntity->v.speed > 10.0)
		pEntity->v.speed -= 5.0;
	if(pEntity->v.speed < -10.0)
		pEntity->v.speed += 5.0;
	if(fabs(pEntity->v.speed) < 5.0)
		pEntity->v.speed = 0;

	int iCtrl = pEntity->v.playerclass;

	if(iCtrl == TANKCTRL_DRIVERREADY)
	{
		edict_t *pDriver = pEntity->v.euser3;

		if(pEntity->v.movetype != MOVETYPE_PUSHSTEP)
			pEntity->v.movetype = MOVETYPE_PUSHSTEP;

		// ---- throttle ----
		if((pDriver->v.button & IN_FORWARD) && !pEntity->v.weapons)
		{
			pEntity->v.flags &= ~FL_ONGROUND;
			pEntity->v.speed += 10.0;
			if(pEntity->v.speed > 450.0)
				pEntity->v.speed = 450.0;
		}
		else if((pDriver->v.button & IN_BACK) && !pEntity->v.weapons)
		{
			pEntity->v.flags &= ~FL_ONGROUND;
			pEntity->v.speed -= 10.0;
			if(pEntity->v.speed < -250.0)
				pEntity->v.speed = -250.0;
		}

		// ---- jump toggles between the driving and gunning seats ----
		if((pDriver->v.button & IN_JUMP) && pEntity->v.teleport_time < gpGlobals->time)
		{
			if(pEntity->v.iuser2 == TANKMODE_DRIVER)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "NEOTANK%d: Switching from Driver to TransGunner.\n", idx);
				UTIL_LogPrintf(szMsg);
				ALERT(at_console, szMsg);
				pEntity->v.iuser2 = TANKMODE_TRANSGUNNER;
				pEntity->v.teleport_time = gpGlobals->time + 1.0;
			}
			else if(pEntity->v.iuser2 == TANKMODE_GUNNER)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "NEOTANK%d: Switching from Gunner to TransDriver.\n", idx);
				UTIL_LogPrintf(szMsg);
				ALERT(at_console, szMsg);
				pEntity->v.iuser2 = TANKMODE_TRANSDRIVER;
				pEntity->v.teleport_time = gpGlobals->time + 1.0;
			}
		}

		switch(pEntity->v.iuser2)
		{
		case TANKMODE_DRIVER:
			// hull tracks the driver's own yaw
			pEntity->v.v_angle = pDriver->v.v_angle;
			pEntity->v.angles.y = UTIL_AngleMod(pDriver->v.angles.y);
			break;

		case TANKMODE_GUNNER:
			{
				// TANK BUG 2 (reproduced literally): this reads the buttons of
				// pev->euser1 (the player who BUILT the tank) instead of
				// pev->euser3 (the current driver), so only the builder can
				// slew the hull from the gunner's seat.
				int iButton = pEntity->v.euser1->v.button;

				if(iButton & IN_MOVERIGHT)
				{
					pEntity->v.angles.y -= 2.0;
					// TANK BUG 3 (harmless, reproduced literally): the wrap
					// test is "< 360" where "< 0" was meant. The unconditional
					// normalise at the top of this function undoes the extra
					// +360 next frame, so the net rate is still -2/frame.
					if(pEntity->v.angles.y < 360.0)
						pEntity->v.angles.y += 360.0;
				}
				else if(iButton & IN_MOVELEFT)
				{
					pEntity->v.angles.y += 2.0;
					if(pEntity->v.angles.y > 360.0)
						pEntity->v.angles.y -= 360.0;
				}
			}
			break;

		case TANKMODE_TRANSDRIVER:
			szMsg[0] = 0;
			sprintf(szMsg, "NEOTANK%d: Switching from TransDriver to Driver.\n", idx);
			UTIL_LogPrintf(szMsg);
			ALERT(at_console, szMsg);
			pDriver->v.angles.y = UTIL_AngleMod(pEntity->v.angles.y);
			pDriver->v.fixangle = 1;
			pEntity->v.iuser2 = TANKMODE_DRIVER;
			szMsg[0] = 0;
			sprintf(szMsg, "Setting NeoTank mode: DRIVER.\n");
			ClientPrint(pDriver, HUD_PRINTCENTER, szMsg);
			break;

		case TANKMODE_TRANSGUNNER:
			szMsg[0] = 0;
			sprintf(szMsg, "NEOTANK%d: Switching from TransGunner to Gunner.\n", idx);
			UTIL_LogPrintf(szMsg);
			ALERT(at_console, szMsg);
			pDriver->v.angles.y = UTIL_AngleMod(pEntity->v.angles.y);
			pDriver->v.fixangle = 1;
			pEntity->v.iuser2 = TANKMODE_GUNNER;
			szMsg[0] = 0;
			sprintf(szMsg, "Setting NeoTank mode: GUNNER.\n");
			ClientPrint(pDriver, HUD_PRINTCENTER, szMsg);
			break;
		}

		// ------------------------------------------------------ turret + guns
		Vector vecTurret = NTF_MoveTankTurret(pEntity);

		iDev = (int)CVAR_GET_FLOAT("ntf_feature_devmode");
		if(iDev == 5)
		{
			szMsg[0] = 0;
			sprintf(szMsg, "NEOTANK%d: <pitch: %.0f> <yaw: %.0f> ", idx, vecTurret.x, vecTurret.y);
			ALERT(at_console, szMsg);
		}

		pDriver = pEntity->v.euser3;

		if(pDriver)
		{
			// ---- +reload: feed one shell from the reserve into the clip ----
			if((pDriver->v.button & IN_RELOAD) && pEntity->v.radsuit_finished < gpGlobals->time)
			{
				if(pEntity->v.button > 0 && pEntity->v.oldbuttons <= 5)
				{
					pEntity->v.button--;
					pEntity->v.oldbuttons++;
					NTF_TankAdjPlayerRocketAmmo(pDriver, -1);

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdCurWeapon, NULL, pDriver);
						WRITE_BYTE(1);
						WRITE_BYTE(30);
						WRITE_BYTE(pEntity->v.oldbuttons);
					MESSAGE_END();

					MESSAGE_BEGIN(MSG_ONE, ntfMsgIdAmmoX, NULL, pDriver);
						WRITE_BYTE(4);
						WRITE_BYTE(pEntity->v.button);
					MESSAGE_END();

					pEntity->v.radsuit_finished = gpGlobals->time + 1.5;
				}
			}

			// ---- +attack: main gun ----
			if((pDriver->v.button & IN_ATTACK) && pEntity->v.fuser2 < gpGlobals->time)
			{
				if(pEntity->v.oldbuttons)
				{
					Vector vecSrc, vecAngles;
					GET_ATTACHMENT(pEntity, 0, vecSrc, vecAngles);

					pEntity->v.weaponanim |= 2;

					Vector vecAim = pDriver->v.v_angle;
					if(vecAim.x < -180) vecAim.x += 360;
					if(vecAim.x > 180)  vecAim.x -= 360;
					vecAim.x = -vecAim.x;
					if(vecAim.x > 90)       vecAim.x = 90;
					else if(vecAim.x < -15) vecAim.x = -15;

					UTIL_MakeVectors(vecAim);

					TraceResult tr;
					UTIL_TraceLine(vecSrc, vecSrc + gpGlobals->v_forward * 256,
					               ignore_monsters, pEntity, &tr);

					Vector vecDir = (tr.vecEndPos - vecSrc).Normalize();

					edict_t *pRocket = NTF_SpawnRocket(vecSrc, vecDir, 150, pEntity);

					if(pRocket)
					{
						pEntity->v.oldbuttons--;
						pRocket->v.classname = MAKE_STRING("ntf_tank_shell");
						pRocket->v.velocity = pRocket->v.velocity.Normalize() * 1500;
						pRocket->v.angles = UTIL_VecToAngles(pRocket->v.velocity.Normalize());
						pRocket->v.nextthink = gpGlobals->time + 8.0;
						pRocket->v.euser1 = pDriver;

						EMIT_SOUND_DYN2(pRocket, CHAN_VOICE, "weapons/rocketfire1.wav",
						                1.0, ATTN_NORM, 0, PITCH_NORM);

						pEntity->v.sequence = TANK_SEQ_ROCKETFIRE;

						MESSAGE_BEGIN(MSG_ONE, ntfMsgIdCurWeapon, NULL, pDriver);
							WRITE_BYTE(1);
							WRITE_BYTE(30);
							WRITE_BYTE(pEntity->v.oldbuttons);
						MESSAGE_END();

						int iSteam = PRECACHE_MODEL("sprites/steam1.spr");
						MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecSrc);
							WRITE_BYTE(TE_SMOKE);
							WRITE_COORD(vecSrc.x);
							WRITE_COORD(vecSrc.y);
							WRITE_COORD(vecSrc.z);
							WRITE_SHORT(iSteam);
							WRITE_BYTE(10);         // scale
							WRITE_BYTE(10);         // framerate
						MESSAGE_END();

						MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
							WRITE_BYTE(TE_BEAMFOLLOW);
							WRITE_SHORT(ENTINDEX(pRocket));
							WRITE_SHORT(precached_models[0]);
							WRITE_BYTE(10);         // life
							WRITE_BYTE(2);          // width
							WRITE_BYTE(255);
							WRITE_BYTE(255);
							WRITE_BYTE(255);
							WRITE_BYTE(128);
						MESSAGE_END();
					}
				}
				else if(pEntity->v.button <= 0)
				{
					szMsg[0] = 0;
					sprintf(szMsg, "NeoTank: NO ROCKET AMMO!\n");
					ClientPrint(pDriver, HUD_PRINTCENTER, szMsg);
				}
				else
				{
					szMsg[0] = 0;
					sprintf(szMsg, "NeoTank: RELOAD!!!\n");
					ClientPrint(pDriver, HUD_PRINTCENTER, szMsg);
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/357_cock1.wav",
					                0.8, ATTN_NORM, 0, PITCH_NORM);
				}

				pEntity->v.fuser2 = gpGlobals->time + 2.0;
			}

			// ---- +duck: coaxial machine gun, alternating muzzles ----
			if((pDriver->v.button & IN_DUCK) && pEntity->v.pain_finished < gpGlobals->time)
			{
				if(fabs((float)pEntity->v.iuser3) != 1.0)
					pEntity->v.iuser3 = 1;

				int iAttach = (pEntity->v.iuser3 == 1) ? 2 : 3;

				Vector vecSrc, vecAngles;
				GET_ATTACHMENT(pEntity, iAttach, vecSrc, vecAngles);

				pEntity->v.weaponanim |= 1;

				EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/pl_gun3.wav",
				                1.0, ATTN_NORM, 0, PITCH_NORM);

				UTIL_MakeAimVectors(pEntity->v.angles);

				Vector vecSpread = Vector(0.026179999f, 0.026179999f, 0.026179999f);
				NTF_FireBullets(pEntity, 1, vecSrc, gpGlobals->v_forward, vecSpread,
				                8192.0, 7, 1, 75, pDriver, "ntf_tank_bullet");

				pEntity->v.iuser3 = -pEntity->v.iuser3;
				pEntity->v.weaponanim |= 2;
				pEntity->v.pain_finished = gpGlobals->time + 0.15000001f;
			}
		}

		// ---- fold the pending muzzle-flash bits into the hull sequence ----
		int iAnim = pEntity->v.weaponanim;

		if(iAnim & 2)
		{
			pEntity->v.weaponanim = iAnim & ~2;
			if(pEntity->v.sequence != TANK_SEQ_ROCKETFIRE)
			{
				pEntity->v.sequence = TANK_SEQ_ROCKETFIRE;
				NTF_ResetSequenceInfo(pEntity);
			}
		}
		else if(iAnim & 1)
		{
			pEntity->v.weaponanim = iAnim & ~1;
			if(pEntity->v.sequence != TANK_SEQ_MGFIRE)
			{
				pEntity->v.sequence = TANK_SEQ_MGFIRE;
				NTF_ResetSequenceInfo(pEntity);
			}
		}
		else
		{
			pEntity->v.weaponanim = 0;
			if(pEntity->v.sequence != TANK_SEQ_IDLE)
			{
				pEntity->v.sequence = TANK_SEQ_IDLE;
				NTF_ResetSequenceInfo(pEntity);
			}
		}
	}
	else if(iCtrl == TANKCTRL_NEWDRIVER)
	{
		// waiting for the ntf_view_ent camera to finish locking on
		edict_t *pDriver = pEntity->v.euser3;

		if(pEntity->v.euser4->v.iuser2 != 2)
		{
			szMsg[0] = 0;
			sprintf(szMsg, "NEOTANK%d, In CTRL_NEWDRIVER: Camera not locked.\n", idx);
			ALERT(at_console, szMsg);
			pEntity->v.nextthink = gpGlobals->time + 0.050000001f;
			return TRUE;
		}

		szMsg[0] = 0;
		sprintf(szMsg, "NEOTANK%d, Setting CTRL State: DRIVERREADY\n", idx);
		UTIL_LogPrintf(szMsg);
		ALERT(at_console, szMsg);

		pEntity->v.playerclass = TANKCTRL_DRIVERREADY;
		NTF_EntInVehicle(ENTINDEX(pDriver)) = 1;

		if(!UTIL_WeaponStrip(pDriver))
			SERVER_PRINT("DEBUG NEOTANK> ERROR Removing player weapons.\n");

		// take the driver's rockets away and hand back a six-round clip
		pEntity->v.button = 0;
		pEntity->v.oldbuttons = 0;

		int iRockets = CurrAmmo[ENTINDEX(pDriver)][2];

		if(iRockets <= 30)
		{
			if(iRockets <= 0)
			{
				pEntity->v.button = 0;
				pEntity->v.oldbuttons = 0;
			}
			else if(iRockets <= 5)
			{
				pEntity->v.oldbuttons = iRockets;
				pEntity->v.button = 0;
				NTF_TankAdjPlayerRocketAmmo(pDriver, -iRockets);
			}
			else
			{
				pEntity->v.oldbuttons = 6;
				pEntity->v.button = iRockets - 6;
				NTF_TankAdjPlayerRocketAmmo(pDriver, -6);
			}
		}
		else
		{
			NTF_TankAdjPlayerRocketAmmo(pDriver, 24 - iRockets);
			pEntity->v.button = 24;
			pEntity->v.oldbuttons = 6;
		}

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdWeaponList, NULL, pDriver);
			WRITE_STRING("weapon_rpg");
			WRITE_BYTE(4);
			WRITE_BYTE(-1);
			WRITE_BYTE(-1);
			WRITE_BYTE(-1);
			WRITE_BYTE(5);
			WRITE_BYTE(0);
			WRITE_BYTE(30);
			WRITE_BYTE(1);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdCurWeapon, NULL, pDriver);
			WRITE_BYTE(1);
			WRITE_BYTE(30);
			WRITE_BYTE(pEntity->v.oldbuttons);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdAmmoX, NULL, pDriver);
			WRITE_BYTE(4);
			WRITE_BYTE(pEntity->v.button);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdSecAmmoIcon, NULL, pDriver);
			WRITE_STRING("d_sentrygun");
		MESSAGE_END();
	}
	else if((pEntity->v.flags & FL_ONGROUND) && pEntity->v.dmgtime < gpGlobals->time)
	{
		// ---- TANKCTRL_NODRIVER: look for someone to climb aboard ----
		CBaseEntity *pCPlayer = NULL;
		edict_t *pChosen = NULL;

		while((pCPlayer = UTIL_FindEntityByClassname(pCPlayer, "player")) != NULL)
		{
			edict_t *pPlayer = pCPlayer->pev->pContainingEntity;

			if((pPlayer->v.origin - VecBModelOrigin(VARS(pEntity))).Length() > 256.0)
				continue;
			if(NeoTFIsPlayerBot(pPlayer))
				continue;
			if(pPlayer->v.deadflag)
				continue;
			if(!pPlayer->v.playerclass || pPlayer->v.playerclass > TFC_CLASS_ENGINEER)
				continue;
			if(NTF_EntInVehicle(ENTINDEX(pPlayer)))
				continue;

			// standing right on top of it gets you crushed
			if((pPlayer->v.origin - VecBModelOrigin(VARS(pEntity))).Length() < 30.0)
			{
				NeoTFKillThisPlayer(pPlayer, 11);
				continue;
			}

			if(pEntity->v.fuser4 < gpGlobals->time)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "Press your 'USE' key to enter\n or exit the Tank\n");
				ClientPrint(pPlayer, HUD_PRINTCENTER, szMsg);

				// DELIBERATE: the second format at 0x000ED41F reuses the same
				// buffer and is then never read -- no LogPrintf, no ALERT, no
				// ClientPrint follows it, unlike the sibling trace at
				// 0x000ED652 which does log. There is no devmode gate here
				// either; the only gate is the fuser4 rate limit above. The
				// call is kept because the shipped code makes it.
				szMsg[0] = 0;
				sprintf(szMsg, "NEOTANK%d, In CTRL_NODRIVER: Send huduse to player index %d.\n",
				        idx, ENTINDEX(pPlayer));

				pEntity->v.fuser4 = gpGlobals->time + 3.0;
			}

			if(!(pPlayer->v.button & IN_USE))
				continue;

			if(pPlayer == pEntity->v.euser1)
				pChosen = pPlayer;                          // the builder, always
			else if(!pEntity->v.team)
				pChosen = pPlayer;                          // unowned tank, anyone
			else if(NeoTFGetIFF(pPlayer, pEntity->v.euser1) != 3)
				pChosen = pPlayer;                          // not an enemy

			if(pChosen)
				break;
		}

		if(pChosen)
		{
			pEntity->v.euser3 = pChosen;
			NTF_InitBoneControllers(pEntity);
			pEntity->v.team = pChosen->v.team;
			pEntity->v.dmgtime = gpGlobals->time + 4.0;
			pChosen->v.button &= ~IN_USE;
			pEntity->v.flags &= ~FL_ONGROUND;
			pEntity->v.playerclass = TANKCTRL_NEWDRIVER;
			pEntity->v.iuser2 = TANKMODE_TRANSDRIVER;
			pEntity->v.sequence = TANK_SEQ_IDLE;

			float flCeil = UTIL_CeilingZ(pChosen->v.absmax);
			if(flCeil > 1024.0)
				flCeil = 1024.0;

			Vector vecCam = pChosen->v.origin + Vector(0, 0, flCeil);
			edict_t *pView = NTF_DeployViewEnt(pChosen, pEntity, vecCam, Vector(-84, 0, 128));

			if(pView)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "NEOTANK%d, In CTRL_NODRIVER: Got Driver index %d.\n",
				        idx, ENTINDEX(pChosen));
				UTIL_LogPrintf(szMsg);
				ALERT(at_console, szMsg);

				pEntity->v.euser4 = pView;
				pView->v.iuser2 = 1;

				pChosen->v.rendermode = kRenderTransColor;
				pChosen->v.renderamt = 0;
				pChosen->v.gravity = 0.1;
				pChosen->v.movetype = MOVETYPE_NOCLIP;
				pChosen->v.solid = SOLID_NOT;
				pChosen->v.avelocity = g_vecZero;

				MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pChosen->v.origin);
					WRITE_BYTE(TE_TELEPORT);
					WRITE_COORD(pChosen->v.origin.x);
					WRITE_COORD(pChosen->v.origin.y);
					WRITE_COORD(pChosen->v.origin.z);
				MESSAGE_END();
			}
		}
	}

	// ------------------------------------------------------------- tail
	if(pEntity->v.fuser3 != 0 && pEntity->v.fuser3 < gpGlobals->time)
	{
		if(pEntity->v.solid != SOLID_BBOX)
			pEntity->v.solid = SOLID_BBOX;
		pEntity->v.fuser3 = 0;
	}

	if(pEntity->v.speed != 0)
	{
		if(!pEntity->v.weapons)
		{
			UTIL_MakeVectors(pEntity->v.angles);
			pEntity->v.velocity = gpGlobals->v_forward * pEntity->v.speed;
		}
	}
	else
	{
		pEntity->v.velocity = Vector(0, 0, pEntity->v.velocity.z);
	}

	float flSpeed = (float)sqrt(pEntity->v.velocity.x * pEntity->v.velocity.x
	                          + pEntity->v.velocity.y * pEntity->v.velocity.y);
	if(flSpeed < 50.0)
		flSpeed = 50.0;
	if(flSpeed >= 300.0)
		flSpeed = 300.0;
	pEntity->v.dmg = flSpeed;

	if(!pEntity->v.weapons)
		NTF_RunTankPhysics(pEntity);

	pEntity->v.nextthink = gpGlobals->time + 0.050000001f;
	return TRUE;
}

//=============================================================================
// NTF_RunTankPhysics @ 000edcdc
//
// The tank's step/obstacle climber, run once per NTF_TankThink frame while the
// tank is moving. No SDK counterpart -- CFuncTank does not move.
//
// It fires twelve probes forward from four heights (top / model centre / low /
// bottom) x three lateral offsets (centre / +right / -right), builds a
// 12-bit contact mask, folds that into a set of derived "whole ring blocked"
// flags, and if the top and centre rings are clear while the low and bottom
// rings are blocked -- i.e. the tank is against a step it could climb -- it
// takes itself off the ground, adds an upward impulse and walks itself up.
//
// Recovered from a relocation-folded disassembly (ndis.py); Hex-Rays could not
// render the vector algebra. Two literal oddities are reproduced with comments
// rather than "fixed": the direction sign is dead, and the MoveToOrigin
// distance is the length of the goal POSITION rather than of the delta.
//=============================================================================
void NTF_RunTankPhysics(edict_t *pEntity)
{
	char szMsg[96];

	// per-frame gravity, applied by hand because the tank is MOVETYPE_PUSHSTEP
	pEntity->v.velocity.z -= 115.2f;

	float flHalfX = (float)(fabs(pEntity->v.maxs.x) + fabs(pEntity->v.mins.x)) * 0.5f;
	float flHalfY = (float)(fabs(pEntity->v.mins.y) + fabs(pEntity->v.maxs.y)) * 0.5f;
	float flHalfZ = (float)(fabs(pEntity->v.mins.z) + fabs(pEntity->v.maxs.z)) * 0.5f;

	if(fabs(pEntity->v.speed) <= 0)
		return;

	// NOTE (bug, reproduced literally): this is meant to be the sign of
	// pev->speed so the probes point the way the tank is travelling, but the
	// generated test is "speed == 0" rather than "speed > 0" -- and we already
	// know |speed| > 0 here, so iDir is always +1 and a reversing tank probes
	// forwards.
	int iDir = -1;
	if(pEntity->v.speed != 0)
		iDir = 1;

	UTIL_MakeVectors(pEntity->v.angles);

	Vector vecFwd = gpGlobals->v_forward * (float)iDir;
	Vector vecUp = gpGlobals->v_up;
	Vector vecRight = gpGlobals->v_right;

	Vector vecTop    = pEntity->v.origin + Vector(0, 0, pEntity->v.maxs.z);
	Vector vecBottom = pEntity->v.origin + Vector(0, 0, pEntity->v.mins.z);
	Vector vecLow    = vecBottom + Vector(0, 0, 16);

	Vector vecProbe = vecFwd * (flHalfX + 8);
	Vector vecSide  = vecRight * flHalfY;
	Vector vecLift  = vecUp * flHalfZ;

	Vector vecDir[12];

	// top ring gets the extra upward lift; the other three do not
	vecDir[0]  = vecProbe;
	vecDir[1]  = vecProbe + vecSide + vecLift;
	vecDir[2]  = vecProbe - vecSide + vecLift;
	vecDir[3]  = vecProbe;
	vecDir[4]  = vecProbe + vecSide;
	vecDir[5]  = vecProbe - vecSide;
	vecDir[6]  = vecProbe;
	vecDir[7]  = vecProbe + vecSide;
	vecDir[8]  = vecProbe - vecSide;
	vecDir[9]  = vecProbe;
	vecDir[10] = vecProbe + vecSide;
	vecDir[11] = vecProbe - vecSide;

	edict_t *pHitList[12];      // filled but never read again in 1.9.0
	int iMask = 0;
	int i;

	for(i = 0; i < 12; i++)
		pHitList[i] = NULL;

	for(i = 0; i < 12; i++)
	{
		Vector vecStart;
		TraceResult tr;

		if(i <= 2)
			vecStart = vecTop;
		else if(i >= 9)
			vecStart = vecBottom;
		else if(i >= 6)
			vecStart = vecLow;
		else
			vecStart = VecBModelOrigin(VARS(pEntity));

		UTIL_TraceLine(vecStart, vecStart + vecDir[i], dont_ignore_monsters, pEntity, &tr);

		if(tr.pHit)
			pHitList[i] = tr.pHit;

		if(tr.flFraction < 1.0)
			iMask |= (1 << i);
	}

	// ---- fold the raw contacts into "whole ring blocked" flags ----
	if((iMask & 1) && (iMask & 6) == 6)     iMask |= 0x1000;    // top ring
	if((iMask & 0x38) == 0x38)              iMask |= 0x2000;    // centre ring
	if((iMask & 0x1C0) == 0x1C0)            iMask |= 0x4000;    // low ring
	if((iMask & 0xE00) == 0xE00)            iMask |= 0x8000;    // bottom ring
	if((iMask & 1) && (iMask & 8))          iMask |= 0x10000;   // centre column
	if((iMask & 0x492) == 0x492)            iMask |= 0x20000;   // +right column
	if((iMask & 0x924) == 0x924)            iMask |= 0x40000;   // -right column
	if(iMask & 0x70000)                     iMask |= 0x80000000;

	// A full-height column blocked anywhere, or a blocked top ring, or any
	// centre-ring/low-front contact, means this is a wall and not a step.
	if(iMask & 0x80000000)  return;
	if(iMask & 0x1000)      return;
	if(iMask & 0x2007)      return;
	if(iMask & 0x38)        return;
	if(!(iMask & 0xFC0))    return;         // nothing under the nose to climb

	pEntity->v.flags &= ~FL_ONGROUND;
	pEntity->v.velocity = pEntity->v.velocity + vecUp * 131.20001f;

	Vector vecGoal = pEntity->v.origin + vecUp.Normalize() * 300;

	// NOTE (bug, reproduced literally): the distance handed to MoveToOrigin is
	// the length of the goal POSITION, not of (goal - origin). In practice it
	// is always well over 16 so the clamp below makes it a flat 16 units.
	float flDist = vecGoal.Length();
	if(flDist > 16.0)
		flDist = 16.0;

	pEntity->v.movetype = MOVETYPE_STEP;
	UTIL_MoveToOrigin(pEntity, vecGoal, flDist, WALKMOVE_NORMAL);
	pEntity->v.movetype = MOVETYPE_PUSHSTEP;

	szMsg[0] = 0;
	sprintf(szMsg, "NEOTANK%d: Adding velocity.\n", ENTINDEX(pEntity));
	ALERT(at_console, szMsg);
}

//=============================================================================
// NTF_MoveTankTurret @ 000ed938
//
// Drives the tank model's two bone controllers from its driver's view angles.
// pev->euser3 is the driver, pev->iuser2 the tank's state (2 == "manned").
// Returns Vector(pitchSetting, yawSetting, 0) -- the two values the bone
// controllers actually settled on.
//=============================================================================
Vector NTF_MoveTankTurret(edict_t *pEntity)
{
	Vector vecResult = g_vecZero;

	if(FNullEnt(pEntity) || pEntity->free)
		return vecResult;

	edict_t *pDriver = pEntity->v.euser3;

	if(FNullEnt(pDriver) || pDriver->free)
		return vecResult;

	if(!pEntity->v.iuser2)
		return vecResult;

	if(pEntity->v.iuser2 == 2)
	{
		float flYaw = pDriver->v.angles.y;

		if(flYaw > 360)
			flYaw -= 360;
		if(flYaw < 0)
			flYaw += 360;

		vecResult.y = NTF_SetController(pEntity, 0, flYaw - pEntity->v.angles.y);
	}
	else if(pEntity->v.controller[0] != 0)
	{
		// only bother re-centring the yaw controller if it is off-centre
		vecResult.y = NTF_SetController(pEntity, 0, 0.0);
	}

	float flPitch = pDriver->v.v_angle.x;

	if(flPitch < -180)
		flPitch += 360;
	if(flPitch > 180)
		flPitch -= 360;

	flPitch = -flPitch;

	if(flPitch > 85)
		flPitch = 85;
	else if(flPitch < -15)
		flPitch = -15;

	vecResult.x = NTF_SetController(pEntity, 1, -flPitch);

	return vecResult;
}

//=============================================================================
// SetTurretAnim @ 000cac84   -- SDK CBaseTurret::SetTurretAnim
//
// m_iAnimation is kept in pev->sequence rather than a class member, so the
// SDK's "don't reset the frame between FIRE and SPIN" test reads the old
// sequence directly. 4 == TURRET_ANIM_RETIRE, 5 == TURRET_ANIM_DIE.
//=============================================================================
void SetTurretAnim(edict_t *pEntity, int iAnim)
{
	if(!pEntity)
		return;

	int iOldAnim = pEntity->v.sequence;

	if(iOldAnim == iAnim)
		return;

	if(iAnim < 1 || iAnim > 2)
		pEntity->v.frame = 0;               // TURRET_ANIM_FIRE / _SPIN only
	else if(iOldAnim < 1 || iOldAnim > 2)
		pEntity->v.frame = 0;

	pEntity->v.sequence = iAnim;
	NTF_ResetSequenceInfo(pEntity);

	if(iAnim == 4)          // TURRET_ANIM_RETIRE
	{
		pEntity->v.frame = 255;
		pEntity->v.framerate = -1.0;
	}
	else if(iAnim == 5)     // TURRET_ANIM_DIE
	{
		pEntity->v.framerate = 1.0;
	}
}

//=============================================================================
// NTF_CreateTankGroup @ 000e0140
//
// The live tank spawner (NTF_CreateTank is dead, see above). Builds four
// entities and wires them together through LinkList[clipbrush]:
//     pChild[0]  func_tank           the gun itself, EF_NODRAW + MOVETYPE_PUSH
//     pChild[1]  func_tankcontrols   the +use volume
//     pChild[2]  ambient_generic     the firing sound, targeted by the tank
//     (owner)    ntf_clipbrush       the visible sentry1.mdl and the health
// All four are driven entirely through NeoTFSetEntKeyValue(), i.e. through the
// game DLL's own KeyValue handlers, because NeoTF cannot construct a CFuncTank.
//
// The func_tank keyvalue block is NeoTF's own; the numeric constants below
// were read out of .rodata at the addresses the Hex-Rays output references
// (off_140C05 "200", off_140D59 "175", off_140D73 "120", off_1390E2 "0.5",
// off_140E0D "0.2", off_1346D9 "100").
//=============================================================================
bool NTF_CreateTankGroup(edict_t *pOwner, const Vector &vecOrigin, int iTeam, bool bTakeDamage)
{
	char szName[128];
	char szMsg[256];

	Vector vecMins = Vector(-16, -16, 0);
	Vector vecMaxs = Vector(16, 16, 32);
	Vector vecAngles = g_vecZero;

	edict_t *pTalkTo;
	int iIndex = 0;

	if(pOwner)
	{
		pTalkTo = pOwner;
		iIndex = ENTINDEX(pOwner);
		vecAngles = Vector(0, pOwner->v.angles.y, 0);
	}
	else
	{
		pTalkTo = INDEXENT(0);
	}

	int iTeamNo = (int)NTF_SetInputLimits((float)iTeam, 0.0, 4.0);

	// ------------------------------------------------------------------ tank
	edict_t *pTank = CREATE_NAMED_ENTITY(MAKE_STRING("func_tank"));

	pTank->v.spawnflags |= (0x40000000 | SF_TANK_CANCONTROL);
	SET_MODEL(pTank, "models/sentry1.mdl");

	szName[0] = 0;
	szMsg[0] = 0;
	sprintf(szName, "FUNC_TANK-%s%d", NTF_RANDOM_STRING(6), iIndex);
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pTank->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	NeoTFSetEntKeyValue(pTank, "targetname", szName);
	strcat(szName, "wav");
	NeoTFSetEntKeyValue(pTank, "target", szName);

	NeoTFSetEntKeyValue(pTank, "owned_by", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pTank, "team_no", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pTank, "yawrate", "200");
	NeoTFSetEntKeyValue(pTank, "yawrange", "175");
	NeoTFSetEntKeyValue(pTank, "yawtolerance", "15");
	NeoTFSetEntKeyValue(pTank, "pitchrate", "120");
	NeoTFSetEntKeyValue(pTank, "pitchrange", "45");
	NeoTFSetEntKeyValue(pTank, "pitchtolerance", "5");
	NeoTFSetEntKeyValue(pTank, "barrel", "32");
	NeoTFSetEntKeyValue(pTank, "barrely", "0");
	NeoTFSetEntKeyValue(pTank, "barrelz", "16");
	NeoTFSetEntKeyValue(pTank, "spritescale", "0.5");
	NeoTFSetEntKeyValue(pTank, "firerate", "8");
	NeoTFSetEntKeyValue(pTank, "bullet_damage", "25");
	NeoTFSetEntKeyValue(pTank, "persistence", "3");
	NeoTFSetEntKeyValue(pTank, "firespread", "1");
	NeoTFSetEntKeyValue(pTank, "minRange", "0");
	NeoTFSetEntKeyValue(pTank, "maxRange", "0");
	NeoTFSetEntKeyValue(pTank, "bullet", UTIL_dtos1(2));     // TANK_BULLET_MEDIUM
	NeoTFSetEntKeyValue(pTank, "_minlight", "0.2");
	NeoTFSetEntKeyValue(pTank, "spritesmoke", "sprites/steam1.spr");
	NeoTFSetEntKeyValue(pTank, "angle", UTIL_dtos1((int)pTalkTo->v.angles.y));
	NeoTFSetEntKeyValue(pTank, "rendermode", UTIL_dtos1(kRenderTransTexture));
	NeoTFSetEntKeyValue(pTank, "renderamt", "0");
	NeoTFSetEntKeyValue(pTank, "rendercolor", "0 0 0");

	pTank->v.angles = vecAngles;
	pTank->v.origin = vecOrigin;

	m_DispatchSpawn(pTank);
	NTF_InitBoneControllers(pTank);
	NEOFLAG(pTank, 3);

	UTIL_SetOrigin(VARS(pTank), pTank->v.origin);
	UTIL_SetSize(VARS(pTank), vecMins, vecMaxs);

	pTank->v.colormap = NTF_TANK_COLORMAP;
	pTank->v.solid = SOLID_NOT;
	pTank->v.movetype = MOVETYPE_PUSH;
	pTank->v.effects |= EF_NODRAW;

	// -------------------------------------------------------------- controls
	edict_t *pControls = CREATE_NAMED_ENTITY(MAKE_STRING("func_tankcontrols"));

	pControls->v.spawnflags |= (1 << 30);
	SET_MODEL(pControls, "models/sentry1.mdl");
	pControls->v.origin = pTank->v.origin;
	pControls->v.mins = Vector(-20, -20, 0);
	pControls->v.maxs = Vector(20, 20, 40);

	UTIL_SetOrigin(VARS(pControls), pControls->v.origin);
	UTIL_SetSize(VARS(pControls), pControls->v.mins, pControls->v.maxs);

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	NeoTFSetEntKeyValue(pControls, "target", szName);

	m_DispatchSpawn(pControls);
	UTIL_SetOrigin(VARS(pControls), pControls->v.origin);
	UTIL_SetSize(VARS(pControls), pControls->v.mins, pControls->v.maxs);
	NEOFLAG(pControls, 3);

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Target: \"%s\"\n", STRING(pControls->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	// ------------------------------------------------------------- fire sound
	edict_t *pSound = CREATE_NAMED_ENTITY(MAKE_STRING("ambient_generic"));

	pSound->v.spawnflags |= 0x38;
	pSound->v.origin = pTank->v.origin + Vector(0, 0, 48);
	pSound->v.mins = Vector(-32, -32, 0);
	pSound->v.maxs = Vector(32, 32, 72);

	UTIL_SetOrigin(VARS(pSound), pSound->v.origin);
	UTIL_SetSize(VARS(pSound), pSound->v.mins, pSound->v.maxs);

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	strcat(szName, "wav");
	NeoTFSetEntKeyValue(pSound, "targetname", szName);
	NeoTFSetEntKeyValue(pSound, "angle", "90");
	NeoTFSetEntKeyValue(pSound, "message", "weapons/sniper.wav");
	NeoTFSetEntKeyValue(pSound, "health", "10");
	NeoTFSetEntKeyValue(pSound, "pitch", "120");
	NeoTFSetEntKeyValue(pSound, "pitchstart", "100");

	m_DispatchSpawn(pSound);
	UTIL_SetOrigin(VARS(pSound), pTank->v.origin);
	UTIL_SetSize(VARS(pSound), pSound->v.mins, pSound->v.maxs);
	NEOFLAG(pSound, 3);

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pSound->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	// ------------------------------------------------------------ clip brush
	edict_t *pClip = NTF_CreateClipBrush(pTank, pTank->v.origin, pTank->v.angles, pTank->v.velocity);

	if(!pClip)
	{
		pTank->v.flags |= FL_KILLME;
		pControls->v.flags |= FL_KILLME;
		pSound->v.flags |= FL_KILLME;
		return FALSE;
	}

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	strcat(szName, "-NTF-ClipBrush");
	NeoTFSetEntKeyValue(pClip, "targetname", szName);

	SET_MODEL(pClip, "models/sentry1.mdl");
	pClip->v.colormap = pTank->v.colormap;
	NTF_InitBoneControllers(pClip);
	pClip->v.effects &= ~EF_NODRAW;         // the clip brush is what you see
	pClip->v.euser2 = pTalkTo;

	UTIL_SetSize(VARS(pClip), vecMins - Vector(2, 2, 0), vecMaxs + Vector(2, 2, 2));
	NEOFLAG(pClip, 7);

	if(!bTakeDamage)
		pClip->v.takedamage = DAMAGE_NO;

	pClip->v.nextthink = gpGlobals->time;

	NeoTFSetEntKeyValue(pClip, "owned_by", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pClip, "team_no", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pClip, "netname", "ntf_tank");

	LinkList[ENTINDEX(pClip)].pChild[0] = pTank;
	LinkList[ENTINDEX(pClip)].pChild[1] = pControls;
	LinkList[ENTINDEX(pClip)].pChild[2] = pSound;

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pClip->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	return TRUE;
}

//=============================================================================
// NTF_CreateTankLaserGroup @ 000e0f78
//
// The same construction as NTF_CreateTankGroup with a func_tanklaser, the
// sentry2.mdl, a fifth child (env_laser, LinkList slot 3) and its own
// colormap. The func_tanklaser stores its "laserentity" keyvalue in
// pev->message, which is where the env_laser's targetname is read back from.
//=============================================================================
bool NTF_CreateTankLaserGroup(edict_t *pOwner, const Vector &vecOrigin, int iTeam, bool bTakeDamage)
{
	char szName[128];
	char szMsg[256];

	Vector vecMins = Vector(-16, -16, 0);
	Vector vecMaxs = Vector(16, 16, 32);
	Vector vecAngles = g_vecZero;

	edict_t *pTalkTo;
	int iIndex = 0;

	if(pOwner)
	{
		pTalkTo = pOwner;
		iIndex = ENTINDEX(pOwner);
		vecAngles = Vector(0, pOwner->v.angles.y, 0);
	}
	else
	{
		pTalkTo = INDEXENT(0);
	}

	int iTeamNo = (int)NTF_SetInputLimits((float)iTeam, 0.0, 4.0);

	// ------------------------------------------------------------ laser tank
	edict_t *pTank = CREATE_NAMED_ENTITY(MAKE_STRING("func_tanklaser"));

	pTank->v.spawnflags |= (0x40000000 | SF_TANK_CANCONTROL);
	SET_MODEL(pTank, "models/sentry2.mdl");

	szName[0] = 0;
	szMsg[0] = 0;
	sprintf(szName, "FUNC_TANKLASER-%s%d", NTF_RANDOM_STRING(6), iIndex);
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pTank->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	NeoTFSetEntKeyValue(pTank, "targetname", szName);
	strcat(szName, "wav");
	NeoTFSetEntKeyValue(pTank, "target", szName);

	szName[0] = 0;
	sprintf(szName, "%s-Laserentity", STRING(pTank->v.targetname));
	NeoTFSetEntKeyValue(pTank, "laserentity", szName);

	NeoTFSetEntKeyValue(pTank, "owned_by", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pTank, "team_no", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pTank, "yawrate", "200");
	NeoTFSetEntKeyValue(pTank, "yawrange", "175");
	NeoTFSetEntKeyValue(pTank, "yawtolerance", "15");
	NeoTFSetEntKeyValue(pTank, "pitchrate", "120");
	NeoTFSetEntKeyValue(pTank, "pitchrange", "45");
	NeoTFSetEntKeyValue(pTank, "pitchtolerance", "5");
	NeoTFSetEntKeyValue(pTank, "barrel", "32");
	NeoTFSetEntKeyValue(pTank, "barrely", "0");
	NeoTFSetEntKeyValue(pTank, "barrelz", "16");
	NeoTFSetEntKeyValue(pTank, "spritescale", "0.5");
	NeoTFSetEntKeyValue(pTank, "firerate", "2");
	NeoTFSetEntKeyValue(pTank, "bullet_damage", "0");
	NeoTFSetEntKeyValue(pTank, "persistence", "3");
	NeoTFSetEntKeyValue(pTank, "firespread", "1");
	NeoTFSetEntKeyValue(pTank, "minRange", "0");
	NeoTFSetEntKeyValue(pTank, "maxRange", "0");
	NeoTFSetEntKeyValue(pTank, "bullet", UTIL_dtos1(0));     // TANK_BULLET_NONE
	NeoTFSetEntKeyValue(pTank, "_minlight", "0.2");
	NeoTFSetEntKeyValue(pTank, "angle", UTIL_dtos1((int)pTalkTo->v.angles.y));
	NeoTFSetEntKeyValue(pTank, "rendermode", UTIL_dtos1(kRenderTransTexture));
	NeoTFSetEntKeyValue(pTank, "renderamt", "0");
	NeoTFSetEntKeyValue(pTank, "rendercolor", "0 0 0");

	pTank->v.angles = vecAngles;
	pTank->v.origin = vecOrigin;

	m_DispatchSpawn(pTank);
	NTF_InitBoneControllers(pTank);
	NEOFLAG(pTank, 3);

	UTIL_SetOrigin(VARS(pTank), pTank->v.origin);
	UTIL_SetSize(VARS(pTank), vecMins, vecMaxs);

	pTank->v.colormap = 14125;      // topcolor 45 / bottomcolor 55
	pTank->v.solid = SOLID_NOT;
	pTank->v.movetype = MOVETYPE_PUSH;
	pTank->v.effects |= EF_NODRAW;

	// -------------------------------------------------------------- controls
	edict_t *pControls = CREATE_NAMED_ENTITY(MAKE_STRING("func_tankcontrols"));

	pControls->v.spawnflags |= (1 << 30);
	SET_MODEL(pControls, "models/sentry2.mdl");
	pControls->v.origin = pTank->v.origin;
	pControls->v.mins = Vector(-20, -20, 0);
	pControls->v.maxs = Vector(20, 20, 40);

	UTIL_SetOrigin(VARS(pControls), pControls->v.origin);
	UTIL_SetSize(VARS(pControls), pControls->v.mins, pControls->v.maxs);

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	NeoTFSetEntKeyValue(pControls, "target", szName);

	m_DispatchSpawn(pControls);
	UTIL_SetOrigin(VARS(pControls), pControls->v.origin);
	UTIL_SetSize(VARS(pControls), pControls->v.mins, pControls->v.maxs);
	NEOFLAG(pControls, 3);

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Target: \"%s\"\n", STRING(pControls->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	// ----------------------------------------------------------- laser beam
	edict_t *pLaser = CREATE_NAMED_ENTITY(MAKE_STRING("env_laser"));

	pLaser->v.origin = pTank->v.origin + Vector(0, 0, 32);
	pLaser->v.mins = Vector(-2, -2, 0);
	pLaser->v.maxs = Vector(2, 2, 32);

	UTIL_SetOrigin(VARS(pLaser), pLaser->v.origin);
	UTIL_SetSize(VARS(pLaser), pLaser->v.mins, pLaser->v.maxs);

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.message));    // the "laserentity" name
	NeoTFSetEntKeyValue(pLaser, "targetname", szName);
	NeoTFSetEntKeyValue(pLaser, "rendercolor", "200 200 200");
	NeoTFSetEntKeyValue(pLaser, "renderamt", "255");
	NeoTFSetEntKeyValue(pLaser, "framestart", "1");
	NeoTFSetEntKeyValue(pLaser, "angles", "0 0 0");
	NeoTFSetEntKeyValue(pLaser, "width", "30");
	NeoTFSetEntKeyValue(pLaser, "texture", "sprites/laserbeam.spr");
	NeoTFSetEntKeyValue(pLaser, "TextureScroll", "32");
	NeoTFSetEntKeyValue(pLaser, "damage", "50");
	NeoTFSetEntKeyValue(pLaser, "NoiseAmplitude", "24");

	m_DispatchSpawn(pLaser);
	NEOFLAG(pLaser, 3);

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pLaser->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	// ------------------------------------------------------------- fire sound
	edict_t *pSound = CREATE_NAMED_ENTITY(MAKE_STRING("ambient_generic"));

	pSound->v.spawnflags |= 0x38;
	pSound->v.origin = pTank->v.origin + Vector(0, 0, 48);
	pSound->v.mins = Vector(-32, -32, 0);
	pSound->v.maxs = Vector(32, 32, 72);

	UTIL_SetOrigin(VARS(pSound), pSound->v.origin);
	UTIL_SetSize(VARS(pSound), pSound->v.mins, pSound->v.maxs);

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	strcat(szName, "wav");
	NeoTFSetEntKeyValue(pSound, "targetname", szName);
	NeoTFSetEntKeyValue(pSound, "angle", "90");
	NeoTFSetEntKeyValue(pSound, "message", "debris/beamstart11.wav");
	NeoTFSetEntKeyValue(pSound, "health", "10");
	NeoTFSetEntKeyValue(pSound, "pitch", "120");
	NeoTFSetEntKeyValue(pSound, "pitchstart", "100");

	m_DispatchSpawn(pSound);
	UTIL_SetOrigin(VARS(pSound), pTank->v.origin);
	UTIL_SetSize(VARS(pSound), pSound->v.mins, pSound->v.maxs);
	NEOFLAG(pSound, 3);

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pSound->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	// ------------------------------------------------------------ clip brush
	edict_t *pClip = NTF_CreateClipBrush(pTank, pTank->v.origin, pTank->v.angles, pTank->v.velocity);

	if(!pClip)
	{
		pTank->v.flags |= FL_KILLME;
		pControls->v.flags |= FL_KILLME;
		pSound->v.flags |= FL_KILLME;
		pLaser->v.flags |= FL_KILLME;
		return FALSE;
	}

	szName[0] = 0;
	sprintf(szName, "%s", STRING(pTank->v.targetname));
	strcat(szName, "-NTF-ClipBrush");
	NeoTFSetEntKeyValue(pClip, "targetname", szName);

	SET_MODEL(pClip, "models/sentry2.mdl");
	pClip->v.colormap = pTank->v.colormap;
	NTF_InitBoneControllers(pClip);
	pClip->v.effects &= ~EF_NODRAW;
	pClip->v.euser2 = pTalkTo;

	UTIL_SetSize(VARS(pClip), vecMins - Vector(2, 2, 0), vecMaxs + Vector(2, 2, 2));
	NEOFLAG(pClip, 7);

	if(!bTakeDamage)
		pClip->v.takedamage = DAMAGE_NO;

	pClip->v.nextthink = gpGlobals->time;

	NeoTFSetEntKeyValue(pClip, "owned_by", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pClip, "team_no", UTIL_dtos1(iTeamNo));
	NeoTFSetEntKeyValue(pClip, "netname", "ntf_tanklaser");

	LinkList[ENTINDEX(pClip)].pChild[0] = pTank;
	LinkList[ENTINDEX(pClip)].pChild[1] = pControls;
	LinkList[ENTINDEX(pClip)].pChild[2] = pSound;
	LinkList[ENTINDEX(pClip)].pChild[3] = pLaser;

	szMsg[0] = 0;
	sprintf(szMsg, "Created %s, Targetname: \"%s\"\n", STRING(pClip->v.classname), szName);
	if(pTalkTo && NeoTFIsPlayer(pTalkTo))
		NeoTFTalkEntity(pTalkTo, szMsg);
	UTIL_LogPrintf(szMsg);

	return TRUE;
}
