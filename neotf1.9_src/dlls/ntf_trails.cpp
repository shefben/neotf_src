//=============================================================================
// ntf_trails.cpp -- NeoTF 1.9.0 entity trail / marker effect helpers.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). Binary
// addresses are given above each function. Nothing here exists in 1.1 -- the
// trail system arrived with the "funky trails" feature (FEAT_FUNKYTRAILS).
//
// HOW THE SIX BUILDERS WERE RECOVERED
//
// Hex-Rays fails outright on all six ("Failed to decompile function at 0x..."),
// so they were read from raw x86 disassembly instead. The .so ships unrelinked
// -- every intra-module call is `E8 00000000` plus a R_386_PLT32 relocation and
// every global is a zero displacement plus R_386_32 -- so the listing is
// meaningless until .rel.text is folded back in. The scratchpad script
// re/ndis.py does that (capstone plus a hand-rolled ELF32 / .rel.text parser)
// and additionally annotates .rodata strings, float constants and g_engfuncs
// slot numbers. Everything below is READ from that listing, not guessed, with
// the two exceptions called out inline.
//
// All six functions have the identical shape: they spawn THREE trail entities
// (three strands 1/3 of a revolution apart) parented to pEntity through
// pev->euser1, and hand each strand its own colour. The per-entity state they
// set up for NeoTFTrailThink* to animate is:
//
//     pev->euser1     the entity being trailed
//     pev->vuser1     constant offset from the trailed entity, see the table
//     pev->vuser2     this strand's RGB colour
//     pev->iuser1     helix radius            (arg 5)
//     pev->fuser1     this strand's phase == phase / speed
//     pev->fuser2     angular speed           (last arg)
//     pev->fuser3     gpGlobals->time + 2     -- expiry
//
// and the only differences between the six are:
//
//   fn                      addr      classname       model             world axis  plr
//   NeoTFAddDHelixTrail...  001090cc  ntf_trail       models/nail.mdl   fwd * -16   -32
//   ...ToEntity2            001099ec  ntf_trail2      models/nail.mdl   fwd * +16   +32
//   ...ToEntity3            0010a2fc  ntf_trail3      models/nail.mdl   up  * +64   +32
//   ...ToEntity4            0010ac0c  ntf_trail4      models/nail.mdl   rt  * +64   +32
//   ...ToEntity5            0010b51c  ntf_trail5      models/nail.mdl   rt  * -64   +32
//   NeoTFAddTHelixTrail...  0010be2c  see iSkull      see iSkull        fwd * -16   -32
//
// ("world axis" is used when the trailed entity is not a player, and is taken
// from pev->angles; the "plr" column is the multiplier used for players, which
// always uses v_forward and comes from pev->v_angle. Which component of
// v_forward gets zeroed is NOT uniform -- see bStrandZSwap below.)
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
#include "ntf_trails.h"

// Which of gpGlobals' three basis vectors the non-player offset is built from.
#define TRAILAXIS_FORWARD   0
#define TRAILAXIS_UP        1
#define TRAILAXIS_RIGHT     2

// ---------------------------------------------------------------------------
// The strand phases. These are genuinely the truncated decimal literals 0.3333
// and 0.6666 in .rodata (0x144e38 / 0x144e40, stored as IEEE doubles), NOT 1/3
// and 2/3 -- worth preserving because NeoTFTrailThink* wraps against them.
// ---------------------------------------------------------------------------
static const float g_flTrailPhase[3] = { 0.0, 0.3333, 0.6666 };

// ---------------------------------------------------------------------------
// Common body of all six builders.
//
// The three strands are emitted by identical straight-line code in the binary
// (the functions are ~2.3 KB each precisely because this is unrolled three
// times).
//
// THE PLAYER-OFFSET STRAND BUG (bStrandZSwap)
//
// Re-read from the disassembly. This is NOT an x87 scheduling artefact: the
// three strands load *different struct offsets* out of gpGlobals, which is a
// source-level difference and cannot be a scheduler shuffle.
//
//   D builders, strand 1:  fld [gpGlobals+28h] / fld [gpGlobals+2Ch]
//                          -> temp Vector (v_forward.x, v_forward.y, 0)
//                             (001091FF / 00109202 in builder 1)
//   D builders, strands 2 and 3:
//                          fld [gpGlobals+28h] / fld [gpGlobals+30h]
//                          -> temp Vector (v_forward.x, 0, v_forward.z)
//                             (001094FC / 001094FF and 001097FC / 001097FF)
//
// gpGlobals+28h/+2Ch/+30h are v_forward .x/.y/.z, so strands 2 and 3 really do
// zero Y and keep Z. All five D builders have it (builder 2 at 00109E14 /
// 00109E17, builder 5 at 0010B944 / 0010B947 and 0010BC3C / 0010BC3F).
// NeoTFAddTHelixTrailToEntity does NOT: its strand 2 and 3 load 28h/2Ch just
// like strand 1 (0010C27A / 0010C27D, 0010C5AA / 0010C5AD). Reproduced as a
// deliberate 1.9 bug, selected by bStrandZSwap.
//
// (The -0.0 the listing loads for the zeroed component in the D builders is
// just GCC folding `0.0 * -32`; where the multiplier is positive -- builder 5's
// player offset +32 -- it stores a plain integer 0 instead, 0010B671.)
// ---------------------------------------------------------------------------
static void NeoTFAddHelixStrands(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                 Vector vecCol3, int iRadius, bool bGlow,
                                 float flSpeed, const char *pszClassname,
                                 const char *pszModel, float flRenderAmt, int iLife,
                                 int iAxis, float flWorldOfs, float flPlayerOfs,
                                 bool bStrandZSwap)
{
	Vector *pCol[3];
	edict_t *pTrail;
	Vector vecOfs;
	int i;

	pCol[0] = &vecCol1;
	pCol[1] = &vecCol2;
	pCol[2] = &vecCol3;

	for(i = 0; i < 3; i++)
	{
		pTrail = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pTrail);
		pTrail->v.origin = pEntity->v.origin;
		pTrail->v.velocity = g_vecZero;
		pTrail->v.euser1 = pEntity;

		if(!FStrEq(STRING(pEntity->v.classname), "player"))
		{
			UTIL_MakeVectors(pEntity->v.angles);
			if(iAxis == TRAILAXIS_UP)
				vecOfs = gpGlobals->v_up * flWorldOfs;
			else if(iAxis == TRAILAXIS_RIGHT)
				vecOfs = gpGlobals->v_right * flWorldOfs;
			else
				vecOfs = gpGlobals->v_forward * flWorldOfs;
		}
		else
		{
			UTIL_MakeVectors(pEntity->v.v_angle);
			if(bStrandZSwap && i > 0)
				vecOfs = Vector(gpGlobals->v_forward.x, 0,
				                gpGlobals->v_forward.z) * flPlayerOfs;
			else
				vecOfs = Vector(gpGlobals->v_forward.x,
				                gpGlobals->v_forward.y, 0) * flPlayerOfs;
		}
		pTrail->v.vuser1 = vecOfs;

		pTrail->v.vuser2 = *pCol[i];
		pTrail->v.iuser1 = iRadius;
		pTrail->v.fuser1 = g_flTrailPhase[i] / flSpeed;
		pTrail->v.fuser2 = flSpeed;
		pTrail->v.fuser3 = gpGlobals->time + 2;
		pTrail->v.nextthink = gpGlobals->time;

		pTrail->v.classname = MAKE_STRING(pszClassname);
		SET_MODEL(pTrail, pszModel);
		pTrail->v.renderamt = flRenderAmt;
		pTrail->v.rendermode = kRenderTransColor;

		if(bGlow)
			pTrail->v.effects |= EF_LIGHT;

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pTrail));
			WRITE_SHORT(precached_models[0]);
			WRITE_BYTE(iLife);
			WRITE_BYTE(4);
			WRITE_BYTE((int)pCol[i]->x);
			WRITE_BYTE((int)pCol[i]->y);
			WRITE_BYTE((int)pCol[i]->z);
			WRITE_BYTE(128);
		MESSAGE_END();
	}
}

// ---------------------------------------------------------------------------
// NeoTFAddDHelixTrailToEntity  @ 001090cc
// NeoTFAddDHelixTrailToEntity2 @ 001099ec
// NeoTFAddDHelixTrailToEntity3 @ 0010a2fc
// NeoTFAddDHelixTrailToEntity4 @ 0010ac0c
// NeoTFAddDHelixTrailToEntity5 @ 0010b51c
//
// Read from raw disassembly; see the file header for the recovery method and
// for the table of what differs between the five.
//
// The life byte really is 8000 in all five (`push 0x1f40` straight into
// pfnWriteByte), which truncates to 64 == 6.4 seconds on the wire. It is
// preserved verbatim so the bytes sent match the shipped binary; the T variant
// below uses a sane 0x50 instead, so this is a bug in the original rather than
// a misread.
// ---------------------------------------------------------------------------
void NeoTFAddDHelixTrailToEntity(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                 Vector vecCol3, int iRadius, bool bGlow, float flSpeed)
{
	NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
	                     "ntf_trail", "models/nail.mdl", 0, 8000,
	                     TRAILAXIS_FORWARD, -16, -32, true);
}

void NeoTFAddDHelixTrailToEntity2(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                  Vector vecCol3, int iRadius, bool bGlow, float flSpeed)
{
	NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
	                     "ntf_trail2", "models/nail.mdl", 0, 8000,
	                     TRAILAXIS_FORWARD, 16, 32, true);
}

void NeoTFAddDHelixTrailToEntity3(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                  Vector vecCol3, int iRadius, bool bGlow, float flSpeed)
{
	NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
	                     "ntf_trail3", "models/nail.mdl", 0, 8000,
	                     TRAILAXIS_UP, 64, 32, true);
}

void NeoTFAddDHelixTrailToEntity4(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                  Vector vecCol3, int iRadius, bool bGlow, float flSpeed)
{
	NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
	                     "ntf_trail4", "models/nail.mdl", 0, 8000,
	                     TRAILAXIS_RIGHT, 64, 32, true);
}

void NeoTFAddDHelixTrailToEntity5(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                  Vector vecCol3, int iRadius, bool bGlow, float flSpeed)
{
	NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
	                     "ntf_trail5", "models/nail.mdl", 0, 8000,
	                     TRAILAXIS_RIGHT, -64, 32, true);
}

// ---------------------------------------------------------------------------
// NeoTFAddTHelixTrailToEntity @ 0010be2c
//
// Read from raw disassembly. Same shape as the D variants but the 7th argument
// picks the strand appearance:
//
//     iSkull != 0  ->  "ntf_skulltrail", models/hgibs.mdl, renderamt 128
//     iSkull == 0  ->  "ntf_trail",      models/nail.mdl,  renderamt 0
//
// and the TE_BEAMFOLLOW life byte is a sane 0x50 (8.0 s).
//
// The argument is compared as a byte (`cmp byte ptr [ebp+0x20], 0`) so it is a
// flag, despite the mangled name encoding it as an int.
// ---------------------------------------------------------------------------
void NeoTFAddTHelixTrailToEntity(edict_t *pEntity, Vector vecCol1, Vector vecCol2,
                                 Vector vecCol3, int iRadius, bool bGlow, int iSkull,
                                 float flSpeed)
{
	if(iSkull)
		NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
		                     "ntf_skulltrail", "models/hgibs.mdl", 128, 0x50,
		                     TRAILAXIS_FORWARD, -16, -32, false);
	else
		NeoTFAddHelixStrands(pEntity, vecCol1, vecCol2, vecCol3, iRadius, bGlow, flSpeed,
		                     "ntf_trail", "models/nail.mdl", 0, 0x50,
		                     TRAILAXIS_FORWARD, -16, -32, false);
}

//=============================================================================
// THE ANIMATORS
//
// Read from raw disassembly (all five are Hex-Rays failures like the builders).
// Every one of them is the same function with three constants changed, so the
// body lives once in NeoTFTrailThinkStrand below.
//
// Each think re-derives the strand's position from scratch, so the trail tracks
// its owner turning:
//
//     theta  = (fuser1 + time) * fuser2 * 2 * PI
//     vuser1 = <axis> * <scale>                       -- along-axis offset
//     pos    = up * radius * sin(theta) + right * radius * cos(theta)
//     origin = owner->origin + vuser1 + pos
//     velocity = up * radius * cos(theta) - right * radius * sin(theta)
//
// -- i.e. velocity is the exact derivative of pos with respect to theta, left
// unscaled. It is never integrated (movetype is forced to MOVETYPE_NOCLIP
// and origin is assigned outright every think); it only exists so the engine
// interpolates the model's facing sensibly between updates.
//
// The up/right basis is the same in all five: for a player it is world up
// (0,0,1) crossed with v_right from pev->v_angle; for anything else both come
// from pev->angles. Only the along-axis offset differs:
//
//   fn                 addr      axis        non-player  player
//   NeoTFTrailThink    0010c890  v_forward   -32         -32   (one shared
//                                                               constant)
//   NeoTFTrailThink2   0010ce48  v_forward    32          64
//   NeoTFTrailThink3   0010d40c  v_up         64         128
//   NeoTFTrailThink4   0010d9d8  v_right      64         128
//   NeoTFTrailThink5   0010df9c  v_right     -64        -128
//
// Note these are NOT the same numbers the matching builder used for vuser1;
// the builders seed 16/32/64 and the animators immediately overwrite that with
// 32/64/128. The seed only matters for the single frame before the first think.
//=============================================================================

// PI as the exact IEEE double the binary carries at .rodata 0x144ef0 -- MSVC
// does not define M_PI without _USE_MATH_DEFINES and the value must match.
#define NTF_TRAIL_PI 3.1415926535897931

static bool NeoTFTrailThinkStrand(edict_t *pEntity, int iAxis, float flWorldOfs,
                                  float flPlayerOfs)
{
	edict_t *pOwner;
	bool bGone;
	bool bPlayer;
	Vector vecUp, vecRight, vecPos;
	float flRadius, flTheta, flSin, flCos;

	pEntity->v.movetype = MOVETYPE_NOCLIP;

	pOwner = pEntity->v.euser1;

	bGone = false;
	if(!pOwner || !OFFSET(pOwner))
		bGone = true;

	if(bGone || pOwner->free)
	{
		pEntity->v.flags |= FL_KILLME;
		return 1;	// yes, 1 -- the binary returns 1 down this path too
	}

	bPlayer = FStrEq(STRING(pOwner->v.classname), "player");

	// 1. the constant along-axis offset, re-derived from the owner's facing.
	if(!bPlayer)
		UTIL_MakeVectors(pOwner->v.angles);
	else
		UTIL_MakeVectors(Vector(0, pOwner->v.v_angle.y, 0));

	if(iAxis == TRAILAXIS_UP)
		pEntity->v.vuser1 = gpGlobals->v_up * (bPlayer ? flPlayerOfs : flWorldOfs);
	else if(iAxis == TRAILAXIS_RIGHT)
		pEntity->v.vuser1 = gpGlobals->v_right * (bPlayer ? flPlayerOfs : flWorldOfs);
	else
		pEntity->v.vuser1 = gpGlobals->v_forward * (bPlayer ? flPlayerOfs : flWorldOfs);

	// 2. the plane the helix turns in.
	if(!bPlayer)
	{
		UTIL_MakeVectors(pOwner->v.angles);
		vecUp = gpGlobals->v_up;
	}
	else
	{
		vecUp = Vector(0, 0, 1);
	}

	if(!bPlayer)
		UTIL_MakeVectors(pOwner->v.angles);
	else
		UTIL_MakeVectors(pOwner->v.v_angle);
	vecRight = gpGlobals->v_right;

	flRadius = (float)pEntity->v.iuser1;
	vecUp = vecUp * flRadius;
	vecRight = vecRight * flRadius;

	// 3. walk the helix.
	flTheta = (pEntity->v.fuser1 + gpGlobals->time) * pEntity->v.fuser2 * 2 * NTF_TRAIL_PI;
	flSin = sin(flTheta);
	flCos = cos(flTheta);

	vecPos = vecUp * flSin + vecRight * flCos;
	pEntity->v.velocity = vecUp * flCos + vecRight * -flSin;
	pEntity->v.origin = pOwner->v.origin + pEntity->v.vuser1 + vecPos;

	// 4. TE_BEAMFOLLOW only lasts 8 seconds, so re-issue it every 2.
	if(pEntity->v.fuser3 < gpGlobals->time)
	{
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_KILLBEAM);
			WRITE_SHORT(ENTINDEX(pEntity));
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pEntity));
			WRITE_SHORT(precached_models[0]);
			WRITE_BYTE(0x50);
			WRITE_BYTE(4);
			WRITE_BYTE((int)pEntity->v.vuser2.x);
			WRITE_BYTE((int)pEntity->v.vuser2.y);
			WRITE_BYTE((int)pEntity->v.vuser2.z);
			WRITE_BYTE(128);
		MESSAGE_END();

		pEntity->v.fuser3 = gpGlobals->time + 2;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.05;
	return 1;
}

// NeoTFTrailThink @ 0010c890
bool NeoTFTrailThink(edict_t *pEntity)
{
	return NeoTFTrailThinkStrand(pEntity, TRAILAXIS_FORWARD, -32, -32);
}

// NeoTFTrailThink2 @ 0010ce48
bool NeoTFTrailThink2(edict_t *pEntity)
{
	return NeoTFTrailThinkStrand(pEntity, TRAILAXIS_FORWARD, 32, 64);
}

// NeoTFTrailThink3 @ 0010d40c
bool NeoTFTrailThink3(edict_t *pEntity)
{
	return NeoTFTrailThinkStrand(pEntity, TRAILAXIS_UP, 64, 128);
}

// NeoTFTrailThink4 @ 0010d9d8
bool NeoTFTrailThink4(edict_t *pEntity)
{
	return NeoTFTrailThinkStrand(pEntity, TRAILAXIS_RIGHT, 64, 128);
}

// NeoTFTrailThink5 @ 0010df9c
bool NeoTFTrailThink5(edict_t *pEntity)
{
	return NeoTFTrailThinkStrand(pEntity, TRAILAXIS_RIGHT, -64, -128);
}

// ---------------------------------------------------------------------------
// NeoTFKillTrail @ 0010e568
//
// Read from binary. Walks every "ntf_trail" and kills the ones whose
// pev->euser1 points at pEntity. Note it only ever looks at the base
// "ntf_trail" classname -- the 2..5 variants are NOT cleaned up here, which
// matches the binary exactly (there is a single strcmp against one literal).
// ---------------------------------------------------------------------------
void NeoTFKillTrail(edict_t *pEntity)
{
	CBaseEntity *pCTrail;
	pCTrail = NULL;
	while(pCTrail = UTIL_FindEntityByClassname(pCTrail, "ntf_trail"))
	{
		if(pCTrail->pev->euser1 == pEntity)
			pCTrail->pev->flags |= FL_KILLME;
	}
}

// ---------------------------------------------------------------------------
// NeoTFKillSkullTrail @ 0010c854
//
// Read from binary. Identical to NeoTFKillTrail but for the "ntf_skulltrail"
// classname that NeoTFBioCannonInfect attaches to its victim.
// ---------------------------------------------------------------------------
void NeoTFKillSkullTrail(edict_t *pEntity)
{
	CBaseEntity *pCTrail;
	pCTrail = NULL;
	while(pCTrail = UTIL_FindEntityByClassname(pCTrail, "ntf_skulltrail"))
	{
		if(pCTrail->pev->euser1 == pEntity)
			pCTrail->pev->flags |= FL_KILLME;
	}
}

// ---------------------------------------------------------------------------
// NeoTFAddSkullTrail @ 0010c7e0
//
// Read from binary: three stack Vectors are memset to zero and handed to
// NeoTFAddTHelixTrailToEntity with radius 32, glow false, skull true and
// speed 1.0. The zero colours are deliberate -- hgibs.mdl is drawn with
// kRenderTransColor at renderamt 128, so the strand colour is black and only
// the model shows.
// ---------------------------------------------------------------------------
void NeoTFAddSkullTrail(edict_t *pEntity)
{
	Vector vecA, vecB, vecC;
	vecA = g_vecZero;
	vecB = g_vecZero;
	vecC = g_vecZero;
	NeoTFAddTHelixTrailToEntity(pEntity, vecA, vecB, vecC, 32, false, 1, 1.0);
}

// ---------------------------------------------------------------------------
// NeoTFSuperTrail @ 000b1488
//
// Read from binary (this one decompiled cleanly, unlike the six builders).
// Spawns a free-floating "ntf_supertrail" beacon and hangs a T-helix on it.
// bWhite picks a plain 128/128/128 triple, otherwise the three strands are
// pure red, green and blue. bFollow makes the beacon track its owner rather
// than sit where it was dropped.
//
// The admin "trailme" command is the only caller.
// ---------------------------------------------------------------------------
void NeoTFSuperTrail(edict_t *pEntity, int iRadius, bool bGlow, bool bWhite, bool bFollow)
{
	edict_t *pTrail;

	pTrail = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pTrail);
	pTrail->v.origin = pEntity->v.origin;
	pTrail->v.gravity = 0.1;
	pTrail->v.classname = MAKE_STRING("ntf_supertrail");
	pTrail->v.movetype = MOVETYPE_NOCLIP;
	pTrail->v.v_angle = pEntity->v.v_angle;
	pTrail->v.angles = pEntity->v.angles;
	UTIL_MakeVectors(pEntity->v.v_angle);
	pTrail->v.owner = pEntity;
	pTrail->v.euser1 = pEntity;
	pTrail->v.team = pEntity->v.team;
	pTrail->v.iuser1 = 0;
	pTrail->v.iuser2 = 5;			// degrees of yaw added per think
	pTrail->v.iuser3 = 0;
	if(bFollow)
		pTrail->v.iuser3 = 1;
	pTrail->v.dmg = 0;
	pTrail->v.health = 1000000;
	pTrail->v.renderamt = 0;
	pTrail->v.solid = SOLID_NOT;
	pTrail->v.rendermode = kRenderTransColor;
	pTrail->v.renderfx = kRenderFxNone;
	SET_MODEL(pTrail, "models/nail.mdl");
	NEOFLAG(pTrail, 5);
	pTrail->v.nextthink = gpGlobals->time + 0.1;
	EMIT_SOUND_DYN2(pTrail, CHAN_ITEM, "items/itembk2.wav", 1.0, 0.8, 0, 100);

	if(bWhite)
		NeoTFAddTHelixTrailToEntity(pTrail, Vector(128, 128, 128), Vector(128, 128, 128),
		                            Vector(128, 128, 128), iRadius, bGlow, 0, 1.0);
	else
		NeoTFAddTHelixTrailToEntity(pTrail, Vector(255, 0, 0), Vector(0, 255, 0),
		                            Vector(0, 0, 255), iRadius, bGlow, 0, 1.0);
}

// ---------------------------------------------------------------------------
// NeoTFSuperTrailThink @ 000b170c
//
// Read from binary. Spins the beacon 5 degrees of yaw per think; when iuser3
// is set it also copies its owner's origin and velocity so the whole helix
// rides along with them. Tearing it down also kills the three "ntf_trail"
// strands, which are matched on euser1 == the beacon (mode 1).
// ---------------------------------------------------------------------------
bool NeoTFSuperTrailThink(edict_t *pEntity)
{
	edict_t *pOwner;
	bool bGone;
	int iYaw;

	if(pEntity->v.iuser3 == 1)
		pEntity->v.origin = pEntity->v.euser1->v.origin;

	pOwner = pEntity->v.owner;

	bGone = false;
	if(pEntity->v.iuser1)
		bGone = true;
	else if(!pOwner || !OFFSET(pOwner))
		bGone = true;
	else if(pOwner->free || pEntity->v.health <= 999990 || pOwner->v.deadflag)
		bGone = true;

	if(bGone)
	{
		UTIL_KillEntityByOwner(pEntity, 1, "ntf_trail");
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.angles.x = 0;
	pEntity->v.angles.z = 0;
	iYaw = pEntity->v.iuser2 + (int)pEntity->v.angles.y;
	if(iYaw > 360)
		iYaw -= 360;
	pEntity->v.angles.y = (float)iYaw;
	UTIL_MakeVectors(pEntity->v.angles);

	if(pEntity->v.iuser3 == 1)
		pEntity->v.velocity = pOwner->v.velocity;

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}
