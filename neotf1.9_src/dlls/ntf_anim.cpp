//=============================================================================
// ntf_anim.cpp -- NeoTF 1.9.0 studio-model animation layer.
//
// Bodies are the Half-Life SDK's dlls/animation.cpp and the CBaseAnimating /
// CBaseMonster animation members from dlls/monsters.cpp, converted from
// this-based C++ to flat edict_t* C, then diffed against the 1.9.0 Hex-Rays
// output for every function. Where NeoTF diverges from the SDK it is called
// out in a comment. See ntf_anim.h for the Anim[] layout and binary addresses.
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

// studio.h comes in via cbase.h. (Historical note: the pre-Steam copy of
// engine/studio.h that used to be in this tree carried a full definition of
// LookupActivity() *outside* its include guard, so including it a second time
// was a redefinition and including it from two TUs was a link collision. The
// Steam-era header does not, and LookupActivity now lives once in util.cpp.)

// ---------------------------------------------------------------------------
// The one real definition of the per-entity animation table.
// ---------------------------------------------------------------------------
anim_t Anim[NTF_MAX_ENTS];

// ---------------------------------------------------------------------------
// Small helper: the game DLL's CBaseAnimating private data for an edict.
// Identical to the "if (!pent) pent = ENT(0); return GET_PRIVATE(pent);"
// prologue Hex-Rays emits at the top of nearly every function in this file.
// ---------------------------------------------------------------------------
static CBaseAnimating *NTF_AnimPtr(edict_t *pEntity)
{
	return (CBaseAnimating *)CBaseEntity::Instance(pEntity);
}

//=============================================================================
// NTF_InitAnimVars @ 000c469c
//
// Called once per entity. The NeoFlags word is cleared for every entity; the
// rest of the record is only cleared for non-players (players never animate
// through this layer, and clearing their m_Activity would fight TFC).
//=============================================================================
void NTF_InitAnimVars(edict_t *pEntity)
{
	if(!pEntity || pEntity->free)
		return;

	Anim[ENTINDEX(pEntity)].NeoFlags = 0;

	if(!FStrEq(STRING(pEntity->v.classname), "player"))
	{
		Anim[ENTINDEX(pEntity)].iDir = 0;
		Anim[ENTINDEX(pEntity)].unused28 = 0;
		Anim[ENTINDEX(pEntity)].iGoalAnim = 0;
		Anim[ENTINDEX(pEntity)].Activity = ACT_IDLE;
		Anim[ENTINDEX(pEntity)].IdealActivity = ACT_IDLE;
		Anim[ENTINDEX(pEntity)].afCapability = 0;
	}
}

//=============================================================================
// NTF_GetMonsterType @ 000c45e4
//=============================================================================
int NTF_GetMonsterType(edict_t *pEntity)
{
	if(FStrEq(STRING(pEntity->v.classname), "ntf_monster_hgrunt"))
		return NTF_MONSTER_HGRUNT;

	if(FStrEq(STRING(pEntity->v.classname), "ntf_monster_barnacle"))
		return NTF_MONSTER_BARNACLE;

	if(FStrEq(STRING(pEntity->v.classname), "ntf_monster_tentacle"))
		return NTF_MONSTER_TENTACLE;

	return NTF_MONSTER_NONE;
}

//=============================================================================
// NTF_ChangeYaw @ 000c47b8   -- CBaseMonster::ChangeYaw
//
// Body taken from the HL SDK (dlls/monsters.cpp); the binary is byte-for-byte
// the same algorithm with m_afCapability moved into Anim[i].afCapability.
//=============================================================================
float NTF_ChangeYaw(edict_t *pEntity, int yawSpeed)
{
	float ideal, current, move, speed;

	current = UTIL_AngleMod(pEntity->v.angles.y);
	ideal = pEntity->v.ideal_yaw;

	if(current == ideal)
		return 0;

	speed = (float)yawSpeed * gpGlobals->frametime * 10;
	move = ideal - current;

	if(ideal > current)
	{
		if(move >= 180)
			move = move - 360;
	}
	else
	{
		if(move <= -180)
			move = move + 360;
	}

	if(move > 0)
	{
		if(move > speed)
			move = speed;
	}
	else
	{
		if(move < -speed)
			move = -speed;
	}

	if(Anim[ENTINDEX(pEntity)].afCapability & bits_CAP_TURN_HEAD)
	{
		float yaw = pEntity->v.ideal_yaw - pEntity->v.angles.y;
		if(yaw > 180) yaw -= 360;
		if(yaw < -180) yaw += 360;
		NTF_SetController(pEntity, 0, yaw);
	}

	pEntity->v.angles.y = UTIL_AngleMod(current + move);

	return move;
}

//=============================================================================
// NTF_SetYawSpeed @ 000c491c   -- CBaseMonster::SetYawSpeed, dispatched on
// classname instead of on a vtable.
//
// The binary leaves the return value undefined for a non-NeoTF monster (it
// falls out of ESI); returning the entity's current yaw_speed is the only
// sane reading of that and no caller uses the value.
//=============================================================================
float NTF_SetYawSpeed(edict_t *pEntity)
{
	int iType = NTF_GetMonsterType(pEntity);

	if(iType == NTF_MONSTER_HGRUNT)
		return NTF_HgruntSetYawSpeed(pEntity);

	if(iType >= NTF_MONSTER_HGRUNT && iType <= NTF_MONSTER_TENTACLE)
	{
		pEntity->v.yaw_speed = 120;
		return 120;
	}

	return pEntity->v.yaw_speed;
}

//=============================================================================
// NTF_SetActivity @ 000c498c   -- CBaseMonster::SetActivity
//
// NeoTF change vs the SDK: the ALERT(at_aiconsole, "%s has no sequence for
// act:%d") on the failure path is gone (1.9.0 "debug logging removed"), and
// the failure path additionally stamps Activity/IdealActivity to ACT_IDLE --
// dead stores, since both are overwritten with NewActivity two lines later.
// Reproduced anyway so the source matches the binary.
//=============================================================================
void NTF_SetActivity(edict_t *pEntity, int NewActivity)
{
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);
	int iOldActivity = Anim[ENTINDEX(pEntity)].Activity;
	int iSequence = NTF_LookupActivity(pEntity, NewActivity);

	if(iSequence > ACTIVITY_NOT_AVAILABLE)
	{
		if(pEntity->v.sequence != iSequence || !pAnim->m_fSequenceLoops)
		{
			// don't reset frame between walk and run
			if(!(iOldActivity == ACT_WALK || iOldActivity == ACT_RUN)
			   || !(NewActivity == ACT_WALK || NewActivity == ACT_RUN))
			{
				pEntity->v.frame = 0;
			}
		}

		pEntity->v.sequence = iSequence;
		NTF_ResetSequenceInfo(pEntity);
		NTF_SetYawSpeed(pEntity);
	}
	else
	{
		pEntity->v.sequence = 0;
		Anim[ENTINDEX(pEntity)].Activity = ACT_IDLE;
		Anim[ENTINDEX(pEntity)].IdealActivity = ACT_IDLE;
	}

	Anim[ENTINDEX(pEntity)].Activity = NewActivity;
	Anim[ENTINDEX(pEntity)].IdealActivity = NewActivity;
}

//=============================================================================
// NTF_LookupActivity @ 000c4acc   -- SDK ::LookupActivity( pmodel, pev, act )
//=============================================================================
int NTF_LookupActivity(edict_t *pEntity, int activity)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex);

	int weighttotal = 0;
	int seq = ACTIVITY_NOT_AVAILABLE;

	for(int i = 0; i < pstudiohdr->numseq; i++)
	{
		if(pseqdesc[i].activity == activity)
		{
			weighttotal += pseqdesc[i].actweight;
			if(!weighttotal || RANDOM_LONG(0, weighttotal - 1) < pseqdesc[i].actweight)
				seq = i;
		}
	}

	return seq;
}

//=============================================================================
// NTF_LookupActivityHeaviest @ 000c4b68
//=============================================================================
int NTF_LookupActivityHeaviest(edict_t *pEntity, int activity)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex);

	int weight = 0;
	int seq = ACTIVITY_NOT_AVAILABLE;

	for(int i = 0; i < pstudiohdr->numseq; i++)
	{
		if(pseqdesc[i].activity == activity && pseqdesc[i].actweight > weight)
		{
			weight = pseqdesc[i].actweight;
			seq = i;
		}
	}

	return seq;
}

//=============================================================================
// LookupSequence @ 000c4c54
//=============================================================================
int LookupSequence(edict_t *pEntity, const char *label)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex);

	for(int i = 0; i < pstudiohdr->numseq; i++)
	{
		if(stricmp(pseqdesc[i].label, label) == 0)
			return i;
	}

	return -1;
}

//=============================================================================
// NTF_SetSequenceByName @ 000c4cc8   -- CBaseMonster::SetSequenceByName
//=============================================================================
void NTF_SetSequenceByName(edict_t *pEntity, char *label)
{
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);
	int iSequence = LookupSequence(pEntity, label);

	if(iSequence > ACTIVITY_NOT_AVAILABLE)
	{
		if(pEntity->v.sequence != iSequence || !pAnim->m_fSequenceLoops)
			pEntity->v.frame = 0;

		pEntity->v.sequence = iSequence;
		NTF_ResetSequenceInfo(pEntity);
		NTF_SetYawSpeed(pEntity);
	}
	else
	{
		pEntity->v.sequence = 0;
	}
}

//=============================================================================
// NTF_StudioFrameAdvance @ 000c4d54   -- CBaseAnimating::StudioFrameAdvance
//
// Body from the HL SDK; the x87 comparison soup in the Hex-Rays output was
// only used to confirm the branch structure (flInterval == 0, animtime == 0,
// frame < 0 / >= 256, m_fSequenceLoops).
//=============================================================================
float NTF_StudioFrameAdvance(edict_t *pEntity, float flInterval)
{
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);

	if(flInterval == 0.0)
	{
		flInterval = (gpGlobals->time - pEntity->v.animtime);
		if(flInterval <= 0.001)
		{
			pEntity->v.animtime = gpGlobals->time;
			return 0.0;
		}
	}

	if(!pEntity->v.animtime)
		flInterval = 0.0;

	pEntity->v.frame += flInterval * pAnim->m_flFrameRate * pEntity->v.framerate;
	pEntity->v.animtime = gpGlobals->time;

	if(pEntity->v.frame < 0.0 || pEntity->v.frame >= 256.0)
	{
		if(pAnim->m_fSequenceLoops)
			pEntity->v.frame -= (int)(pEntity->v.frame / 256.0) * 256.0;
		else
			pEntity->v.frame = (pEntity->v.frame < 0.0) ? 0 : 255;

		pAnim->m_fSequenceFinished = TRUE;
	}

	return flInterval;
}

//=============================================================================
// NTF_GetSequenceFlags @ 000c4ecc
//=============================================================================
int NTF_GetSequenceFlags(edict_t *pEntity)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr || pEntity->v.sequence >= pstudiohdr->numseq)
		return 0;

	mstudioseqdesc_t *pseqdesc;
	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pEntity->v.sequence;

	return pseqdesc->flags;
}

//=============================================================================
// NTF_GetSequenceInfo @ 000c4f1c
//
// The SDK's GetSequenceInfo() takes out-params; NeoTF folded the two writes
// straight into the private data (m_flFrameRate / m_flGroundSpeed).
//=============================================================================
void NTF_GetSequenceInfo(edict_t *pEntity)
{
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);

	if(!pstudiohdr)
		return;

	if(pEntity->v.sequence >= pstudiohdr->numseq)
	{
		pAnim->m_flFrameRate = 0.0;
		pAnim->m_flGroundSpeed = 0.0;
		return;
	}

	mstudioseqdesc_t *pseqdesc;
	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pEntity->v.sequence;

	if(pseqdesc->numframes > 1)
	{
		pAnim->m_flFrameRate = 256 * pseqdesc->fps / (pseqdesc->numframes - 1);
		pAnim->m_flGroundSpeed = sqrt(pseqdesc->linearmovement[0] * pseqdesc->linearmovement[0]
		                            + pseqdesc->linearmovement[1] * pseqdesc->linearmovement[1]
		                            + pseqdesc->linearmovement[2] * pseqdesc->linearmovement[2]);
		pAnim->m_flGroundSpeed = pAnim->m_flGroundSpeed * pseqdesc->fps / (pseqdesc->numframes - 1);
	}
	else
	{
		pAnim->m_flFrameRate = 256.0;
		pAnim->m_flGroundSpeed = 0.0;
	}
}

//=============================================================================
// NTF_ResetSequenceInfo @ 000c5000   -- CBaseAnimating::ResetSequenceInfo
//=============================================================================
void NTF_ResetSequenceInfo(edict_t *pEntity)
{
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);

	GET_MODEL_PTR(pEntity);

	NTF_GetSequenceInfo(pEntity);

	pAnim->m_fSequenceLoops = ((NTF_GetSequenceFlags(pEntity) & STUDIO_LOOPING) != 0);
	pEntity->v.animtime = gpGlobals->time;
	pEntity->v.framerate = 1.0;
	pAnim->m_fSequenceFinished = FALSE;
	pAnim->m_flLastEventCheck = gpGlobals->time;
}

//=============================================================================
// NTF_DispatchAnimEvents @ 000c508c   -- CBaseAnimating::DispatchAnimEvents
//
// Note the SDK's "FIXME: I have to do this or some events get missed" line:
// the passed flInterval is discarded and 0.1 used, and 1.9.0 kept that.
//=============================================================================
void NTF_DispatchAnimEvents(edict_t *pEntity, float flInterval)
{
	MonsterEvent_t event;
	CBaseAnimating *pAnim = NTF_AnimPtr(pEntity);

	if(!GET_MODEL_PTR(pEntity))
	{
		ALERT(at_aiconsole, "Gibbed monster is thinking!\n");
		return;
	}

	flInterval = 0.1;

	float flStart = pEntity->v.frame
	              + (pAnim->m_flLastEventCheck - pEntity->v.animtime) * pAnim->m_flFrameRate * pEntity->v.framerate;
	float flEnd = pEntity->v.frame + flInterval * pAnim->m_flFrameRate * pEntity->v.framerate;

	pAnim->m_fSequenceFinished = FALSE;
	pAnim->m_flLastEventCheck = pEntity->v.animtime + flInterval;

	if(flEnd >= 256 || flEnd <= 0.0)
		pAnim->m_fSequenceFinished = TRUE;

	int index = 0;
	while((index = GetAnimationEvent(pEntity, &event, flStart, flEnd, index)) != 0)
	{
		NTF_HandleAnimEvent(pEntity, &event);
	}
}

//=============================================================================
// GetAnimationEvent @ 000c5188
//=============================================================================
int GetAnimationEvent(edict_t *pEntity, MonsterEvent_t *pMonsterEvent, float flStart, float flEnd, int index)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);

	if(!pstudiohdr || pEntity->v.sequence >= pstudiohdr->numseq || !pMonsterEvent)
		return 0;

	mstudioseqdesc_t *pseqdesc;
	mstudioevent_t   *pevent;

	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pEntity->v.sequence;
	pevent = (mstudioevent_t *)((byte *)pstudiohdr + pseqdesc->eventindex);

	if(pseqdesc->numevents == 0 || index > pseqdesc->numevents)
		return 0;

	if(pseqdesc->numframes > 1)
	{
		flStart *= (pseqdesc->numframes - 1) / 256.0;
		flEnd *= (pseqdesc->numframes - 1) / 256.0;
	}
	else
	{
		flStart = 0;
		flEnd = 1.0;
	}

	for(; index < pseqdesc->numevents; index++)
	{
		// Don't send client-side events to the server AI
		if(pevent[index].event >= EVENT_CLIENT)
			continue;

		if((pevent[index].frame >= flStart && pevent[index].frame < flEnd)
		   || ((pseqdesc->flags & STUDIO_LOOPING)
		       && flEnd >= pseqdesc->numframes - 1
		       && pevent[index].frame < flEnd - pseqdesc->numframes + 1))
		{
			pMonsterEvent->event = pevent[index].event;
			pMonsterEvent->options = pevent[index].options;
			return index + 1;
		}
	}

	return 0;
}

//=============================================================================
// NTF_FindTransition @ 000c52f4
//
// Thin wrapper over FindTransition(): when the caller does not care about the
// direction it wants -1 back if the transition is not a direct forward hop.
// This wrapper has no SDK counterpart -- it is NeoTF's own.
//=============================================================================
int NTF_FindTransition(edict_t *pEntity, int iEndingAnim, int iGoalAnim, int *piDir)
{
	if(piDir)
		return FindTransition(pEntity, iEndingAnim, iGoalAnim, piDir);

	int iDir;
	int iResult = FindTransition(pEntity, iEndingAnim, iGoalAnim, &iDir);

	if(iDir != 1)
		return -1;

	return iResult;
}

//=============================================================================
// FindTransition @ 000c5334
//=============================================================================
int FindTransition(edict_t *pEntity, int iEndingAnim, int iGoalAnim, int *piDir)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return iGoalAnim;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex);

	// bail if we're going to or from a node 0
	if(pseqdesc[iEndingAnim].entrynode == 0 || pseqdesc[iGoalAnim].entrynode == 0)
		return iGoalAnim;

	int iEndNode;

	if(*piDir > 0)
		iEndNode = pseqdesc[iEndingAnim].exitnode;
	else
		iEndNode = pseqdesc[iEndingAnim].entrynode;

	if(iEndNode == pseqdesc[iGoalAnim].entrynode)
	{
		*piDir = 1;
		return iGoalAnim;
	}

	byte *pTransition = ((byte *)pstudiohdr + pstudiohdr->transitionindex);

	int iInternNode = pTransition[(iEndNode - 1) * pstudiohdr->numtransitions + (pseqdesc[iGoalAnim].entrynode - 1)];

	if(iInternNode == 0)
		return iGoalAnim;

	for(int i = 0; i < pstudiohdr->numseq; i++)
	{
		if(pseqdesc[i].entrynode == iEndNode && pseqdesc[i].exitnode == iInternNode)
		{
			*piDir = 1;
			return i;
		}
		if(pseqdesc[i].nodeflags)
		{
			if(pseqdesc[i].exitnode == iEndNode && pseqdesc[i].entrynode == iInternNode)
			{
				*piDir = -1;
				return i;
			}
		}
	}

	ALERT(at_console, "error in transition graph");
	return iGoalAnim;
}

//=============================================================================
// NTF_SetController @ 000c54a8   -- SDK ::SetController / SetBoneController
//=============================================================================
float NTF_SetController(edict_t *pEntity, int iController, float flValue)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return flValue;

	mstudiobonecontroller_t *pbonecontroller;
	pbonecontroller = (mstudiobonecontroller_t *)((byte *)pstudiohdr + pstudiohdr->bonecontrollerindex);

	// find first controller that matches the index
	int i;
	for(i = 0; i < pstudiohdr->numbonecontrollers; i++, pbonecontroller++)
	{
		if(pbonecontroller->index == iController)
			break;
	}
	if(i >= pstudiohdr->numbonecontrollers)
		return flValue;

	// wrap 0..360 if it's a rotational controller
	if(pbonecontroller->type & (STUDIO_XR | STUDIO_YR | STUDIO_ZR))
	{
		// ugly hack, invert value if end < start
		if(pbonecontroller->end < pbonecontroller->start)
			flValue = -flValue;

		// does the controller not wrap?
		if(pbonecontroller->start + 359.0 >= pbonecontroller->end)
		{
			if(flValue > ((pbonecontroller->start + pbonecontroller->end) / 2.0) + 180)
				flValue = flValue - 360;
			if(flValue < ((pbonecontroller->start + pbonecontroller->end) / 2.0) - 180)
				flValue = flValue + 360;
		}
		else
		{
			if(flValue > 360)
				flValue = flValue - (int)(flValue / 360.0) * 360.0;
			else if(flValue < 0)
				flValue = flValue + (int)((flValue / -360.0) + 1) * 360.0;
		}
	}

	int setting = (int)(255 * (flValue - pbonecontroller->start) / (pbonecontroller->end - pbonecontroller->start));

	if(setting < 0) setting = 0;
	if(setting > 255) setting = 255;
	pEntity->v.controller[iController] = setting;

	return setting * (1.0 / 255.0) * (pbonecontroller->end - pbonecontroller->start) + pbonecontroller->start;
}

//=============================================================================
// NTF_InitBoneControllers @ 000c5688
//=============================================================================
void NTF_InitBoneControllers(edict_t *pEntity)
{
	NTF_SetController(pEntity, 0, 0.0);
	NTF_SetController(pEntity, 1, 0.0);
	NTF_SetController(pEntity, 2, 0.0);
	NTF_SetController(pEntity, 3, 0.0);
}

//=============================================================================
// NTF_SetBlending @ 000c56d8
//=============================================================================
float NTF_SetBlending(edict_t *pEntity, int iBlender, float flValue)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return flValue;

	mstudioseqdesc_t *pseqdesc;
	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pEntity->v.sequence;

	if(pseqdesc->blendtype[iBlender] == 0)
		return flValue;

	if(pseqdesc->blendtype[iBlender] & (STUDIO_XR | STUDIO_YR | STUDIO_ZR))
	{
		// ugly hack, invert value if end < start
		if(pseqdesc->blendend[iBlender] < pseqdesc->blendstart[iBlender])
			flValue = -flValue;

		// does the controller not wrap?
		if(pseqdesc->blendstart[iBlender] + 359.0 >= pseqdesc->blendend[iBlender])
		{
			if(flValue > ((pseqdesc->blendstart[iBlender] + pseqdesc->blendend[iBlender]) / 2.0) + 180)
				flValue = flValue - 360;
			if(flValue < ((pseqdesc->blendstart[iBlender] + pseqdesc->blendend[iBlender]) / 2.0) - 180)
				flValue = flValue + 360;
		}
	}

	int setting = (int)(255 * (flValue - pseqdesc->blendstart[iBlender])
	                   / (pseqdesc->blendend[iBlender] - pseqdesc->blendstart[iBlender]));

	if(setting < 0) setting = 0;
	if(setting > 255) setting = 255;

	pEntity->v.blending[iBlender] = setting;

	return setting * (1.0 / 255.0) * (pseqdesc->blendend[iBlender] - pseqdesc->blendstart[iBlender])
	       + pseqdesc->blendstart[iBlender];
}

//=============================================================================
// SetBodygroup @ 000c583c
//=============================================================================
void SetBodygroup(edict_t *pEntity, int iGroup, int iValue)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return;

	if(iGroup > pstudiohdr->numbodyparts)
		return;

	mstudiobodyparts_t *pbodypart;
	pbodypart = (mstudiobodyparts_t *)((byte *)pstudiohdr + pstudiohdr->bodypartindex) + iGroup;

	if(iValue >= pbodypart->nummodels)
		return;

	int iCurrent = (pEntity->v.body / pbodypart->base) % pbodypart->nummodels;

	pEntity->v.body = (pEntity->v.body - (iCurrent * pbodypart->base) + (iValue * pbodypart->base));
}

//=============================================================================
// GetBodygroup @ 000c58b4
//=============================================================================
int GetBodygroup(edict_t *pEntity, int iGroup)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);
	if(!pstudiohdr)
		return 0;

	if(iGroup > pstudiohdr->numbodyparts)
		return 0;

	mstudiobodyparts_t *pbodypart;
	pbodypart = (mstudiobodyparts_t *)((byte *)pstudiohdr + pstudiohdr->bodypartindex) + iGroup;

	if(pbodypart->nummodels <= 1)
		return 0;

	return (pEntity->v.body / pbodypart->base) % pbodypart->nummodels;
}
