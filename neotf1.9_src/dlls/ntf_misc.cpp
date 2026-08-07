// ===========================================================================
// ntf_misc.cpp -- the last 26 NeoTF 1.9.0 functions that had no definition
// anywhere in the tree.  All small leaf utilities: the TFC weapon-name table,
// the attached-weapon (decoy) entity, the CBeam-style points/ents beam
// initialisers, the round-over sweep, the laser-target-designator deploy, the
// edict_t* "2" variants of the UTIL_FindEntity* family, and four functions
// that the shipped binary compiles down to an empty body.
//
// Recovered from NeoTF_i486.so (the unstripped Linux build).
//
// Conventions (identical to ntf_think.cpp / ntf_vehicles.cpp):
//   * every `edict + N` in the pseudocode is `pev + (N - 128)`, so e.g.
//     edict+536 == pev->owner, edict+547 is the fourth byte of
//     pev->spawnflags (SF_NORESPAWN, 1<<30) and edict+551 the fourth byte of
//     pev->flags (FL_KILLME, 1<<30).
//   * float comparison polarity was taken from the x87 status-word mask in
//     the disassembly, NOT from Hex-Rays' rendering.  The VA of the mask site
//     is quoted wherever the operator is not obvious.
//   * per-entity state array fields are named against the structs in neotf.h.
//
// RETURN TYPES.  g++ 2.x does not mangle the return type, so every one below
// was read out of the epilogue.  A trailing `call` leaves its own result in
// eax and proves nothing; only a deliberate `mov eax,imm` / `xor eax,eax` /
// `mov al,imm` on the return path counts.
//
//   void   -- NeoTFRoundOver, NTF_AttachWeapon, NTF_DeployLTD, NTF_EjectBrass,
//             NTF_BeamPointsInit, NTF_BeamEntsInit, NTF_BeamSetStartEntity,
//             NTF_GetEyePosition, NeoTF_GiveNamedItem2, UTIL_ShowMenu,
//             NeoTFReturnView, NTF_DeployTransBeacon, NTF_RecordEmitSound.
//             None of these ever loads eax on the way out.  UTIL_ShowMenu
//             additionally already has a `void` prototype in dll.h:101 and
//             this definition matches it exactly.
//   int    -- NTF_PrivateBeamToPoint, UTIL_CheckSky, NeoTFVisibleEnemy
//             (all three do `xor eax,eax` / `mov eax,1`, the full-width form
//             g++ 2.x uses for int, not the `mov al,1` it uses for bool),
//             NTF_GetDecalIndex (`mov eax,0FFFFFFFFh`) and
//             NeoTFGetSGTeamFromBase (`xor eax,eax` on the null path).
//   bool   -- NTF_IsFlaginfo and NTF_RespawnPlayer: byte-sized `mov al,1` /
//             `mov al,0`, and neither is a think handler.
//   int    -- NTF_AttachWeaponThink.  It too is byte-sized (`mov al,1` at
//             00114086, `mov al,0` at 00113DE6), but it is a *Think handler,
//             so it follows the tree's NeoTFDispatchThink convention and is
//             declared int exactly as ntf_think.cpp declares NTF_AnimTestThink
//             (which is byte-sized in the binary too).
//   char * -- UTIL_GetTFCWeaponName: `mov eax,edi` at 0012CEB4, where edi is
//             the sprintf destination buffer.
//   edict_t * -- UTIL_FindEntityInSphere2 (returns ebx, the found edict) and
//             UTIL_FindEntityByClassname2 / Netname2 / Targetname2, which are
//             pure forwards to UTIL_FindEntityByString2 (edict_t * in
//             ntf_admin.h:478).
// ===========================================================================

#include "extdll.h"
#include "enginecallback.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "entity_state.h"
#include "decals.h"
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
// Things this TU needs that no header declares.
// ---------------------------------------------------------------------------

// Defined in util.cpp:896.  No header carries it.
extern int gmsgShowMenu;

// The round-over timestamp inside the 1116-byte .bss object the symbol table
// calls "MapStart" (0x00602490).  Defined in ntf_cmds.cpp; NeoTFRoundOver is
// the writer the comment there says had not landed yet.
extern float NTF_RoundOverStamp;

// Defined in neotf.cpp (@000c782c / @000c7900); declared in no header.
extern void NTF_BeamSetEndEntity(edict_t *pBeam, int iEndEnt);
extern void NTF_RelinkBeam(edict_t *pBeam);

// Forward declarations for the two functions in this file that call each
// other, and for the think handler.
void NTF_BeamSetStartEntity(edict_t *pBeam, int iStartEnt);
int  NTF_AttachWeaponThink(edict_t *pEntity);

// The three classnames every CBeam-derived helper in 1.9 accepts.
static bool NTF_IsBeamClass(edict_t *pBeam)
{
	// The binary reaches this through VARS(pBeam)->classname, which
	// dereferences NULL when pBeam is NULL (000c7c0c/000c7e04/000c7768).
	// Guarded here; the shipped code would simply crash.
	if(!pBeam) return false;
	const char *cn = STRING(pBeam->v.classname);
	return FStrEq(cn, "beam") || FStrEq(cn, "env_beam") || FStrEq(cn, "env_laser");
}

//=============================================================================
//  UTIL_GetTFCWeaponName @ 0012cb9c  (UTIL_GetTFCWeaponName__Fi)
//
//  Maps a TFC weapon id 1..23 onto its tf_weapon_* classname.  The binary
//  materialises twenty-three 80-byte stack buffers, strcpy's the literals in,
//  then sprintf's the selected one into a 192-byte buffer and returns a
//  pointer to THAT STACK BUFFER (mov eax,edi @0012CEB4).  Returning a pointer
//  to a dead frame is undefined behaviour, so the destination is a function
//  static here; every other observable is identical.
//
//  The range test at 0012CE85 is `lea eax,[ebx-1]; cmp eax,16h; ja` -- an
//  unsigned compare, so 0 and anything negative also take the error arm.
//=============================================================================
char *UTIL_GetTFCWeaponName(int iWeapon)
{
	char        szNames[23][80];
	static char szResult[192];
	const char *pszSrc;

	strcpy(szNames[0],  "unknown1");
	strcpy(szNames[1],  "unknown2");
	strcpy(szNames[2],  "tf_weapon_medikit");
	strcpy(szNames[3],  "tf_weapon_spanner");
	strcpy(szNames[4],  "tf_weapon_axe");
	strcpy(szNames[5],  "tf_weapon_sniperrifle");
	strcpy(szNames[6],  "tf_weapon_autorifle");
	strcpy(szNames[7],  "tf_weapon_shotgun");
	strcpy(szNames[8],  "tf_weapon_supershotgun");
	strcpy(szNames[9],  "tf_weapon_nailgun");
	strcpy(szNames[10], "tf_weapon_supernailgun");
	strcpy(szNames[11], "tf_weapon_gl");
	strcpy(szNames[12], "tf_weapon_flamethrower");
	strcpy(szNames[13], "tf_weapon_rpg");
	strcpy(szNames[14], "tf_weapon_ic");
	strcpy(szNames[15], "unknown16");
	strcpy(szNames[16], "tf_weapon_ac");
	strcpy(szNames[17], "unknown18");
	strcpy(szNames[18], "unknown19");
	strcpy(szNames[19], "tf_weapon_tranq");
	strcpy(szNames[20], "tf_weapon_railgun");
	strcpy(szNames[21], "tf_weapon_pl");
	strcpy(szNames[22], "tf_weapon_knife");

	szResult[0] = 0;

	if((unsigned int)(iWeapon - 1) > 0x16)
		pszSrc = "ERROR: bad weapon index in UTIL_GetTFCWeaponName()";
	else
		pszSrc = szNames[iWeapon - 1];

	// The binary passes the name itself as the sprintf format string
	// (0012CEAF).  None of the strings contains a '%', so this is a plain
	// copy; reproduced as written.
	sprintf(szResult, pszSrc);
	return szResult;
}

//=============================================================================
//  NTF_GetDecalIndex @ 00113a44  (NTF_GetDecalIndex__Fi)
//
//  DECAL_INDEX() of the decal_e-ordered name table.  The binary walks the
//  whole 42-entry table (0..0x29) and only registers on the matching index --
//  it does not break out -- so the loop is reproduced literally.  1.9 carries
//  its own flat `char *Decal_Names[42]` at 0014d6c0; its contents are
//  byte-identical to the tree's gDecals[].name, so gDecals is used here.
//=============================================================================
int NTF_GetDecalIndex(int iDecal)
{
	int          iResult;
	unsigned int i;

	if(iDecal < 0)
		return -1;

	iResult = -1;
	for(i = 0; i <= 0x29; ++i)
	{
		if(i == (unsigned int)iDecal)
			iResult = DECAL_INDEX(gDecals[i].name);
	}
	return iResult;
}

//=============================================================================
//  UTIL_ShowMenu @ 0012a2f4  (UTIL_ShowMenu__FP7edict_siibPc)
//
//  Prototype already in dll.h:101 -- matched exactly.  Note the binary calls
//  the plugin's OWN pfnMessageBegin/pfnWrite* wrappers in engine.cpp (so the
//  message lands in the dev-mode message log), not g_engfuncs directly.
//=============================================================================
void UTIL_ShowMenu(edict_t *pEdict, int slots, int displaytime, bool needmore, char *pText)
{
	if(!gmsgShowMenu)
		gmsgShowMenu = REG_USER_MSG("ShowMenu", -1);

	pfnMessageBegin(MSG_ONE, gmsgShowMenu, NULL, pEdict);
	pfnWriteShort(slots);
	pfnWriteChar(displaytime);
	pfnWriteByte(needmore);
	pfnWriteString(pText);
	pfnMessageEnd();
}

//=============================================================================
//  UTIL_FindEntityByClassname2 / Targetname2 / Netname2
//      @ 00129cb0 / 00129cd0 / 00129cf0
//
//  The edict_t* forms of the CBaseEntity helpers -- pure forwards.
//=============================================================================
edict_t *UTIL_FindEntityByClassname2(edict_t *pentStart, const char *szName)
{
	return UTIL_FindEntityByString2(pentStart, "classname", szName);
}

edict_t *UTIL_FindEntityByTargetname2(edict_t *pentStart, const char *szName)
{
	return UTIL_FindEntityByString2(pentStart, "targetname", szName);
}

edict_t *UTIL_FindEntityByNetname2(edict_t *pentStart, const char *szName)
{
	return UTIL_FindEntityByString2(pentStart, "netname", szName);
}

//=============================================================================
//  UTIL_FindEntityInSphere2 @ 00129c08
//      (UTIL_FindEntityInSphere2__FP7edict_sRC6Vectorf)
//
//  FIND_ENTITY_IN_SPHERE plus the tree's usual "NULL or offset 0 means no
//  entity" filter (the !p || !OFFSET(p) pair at 00129c32/00129c3a).
//=============================================================================
edict_t *UTIL_FindEntityInSphere2(edict_t *pentStart, const Vector &vecCenter, float flRadius)
{
	edict_t *pEnt = (*g_engfuncs.pfnFindEntityInSphere)(pentStart, vecCenter, flRadius);

	if(FNullEnt(pEnt))
		return NULL;

	return pEnt;
}

//=============================================================================
//  UTIL_CheckSky @ 0012e3f4  (UTIL_CheckSky__FP7edict_sRC6Vector)
//
//  Traces 9999 units along gpGlobals->v_up from vecSrc and reports whether the
//  impact point is in sky brush.  The vectors come from the entity's v_angle
//  when it is a player and from its angles otherwise; with no entity at all
//  the binary makes vectors from g_vecZero.
//=============================================================================
int UTIL_CheckSky(edict_t *pEntity, const Vector &vecSrc)
{
	Vector      vecStart;
	Vector      vecEnd;
	TraceResult tr;

	if(pEntity)
	{
		if(FStrEq(STRING(pEntity->v.classname), "player"))
			UTIL_MakeVectors(pEntity->v.v_angle);
		else
			UTIL_MakeVectors(pEntity->v.angles);
	}
	else
	{
		UTIL_MakeVectors(g_vecZero);
	}

	vecStart = vecSrc;
	vecEnd   = vecStart + gpGlobals->v_up * 9999.0;

	UTIL_TraceLine(vecStart, vecEnd, ignore_monsters, pEntity, &tr);

	return (UTIL_PointContents(tr.vecEndPos) == CONTENTS_SKY) ? 1 : 0;
}

//=============================================================================
//  NTF_EjectBrass @ 000c7560  (NTF_EjectBrass__FRC6VectorT0fii)
//
//  Plain TE_MODEL shell ejection.  MSG_PVS around vecStart, no target edict.
//  The life byte is a hard 25 (2.5 s).
//=============================================================================
void NTF_EjectBrass(const Vector &vecStart, const Vector &vecVelocity,
                    float flRotation, int iModel, int iSoundType)
{
	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecStart);
		WRITE_BYTE(TE_MODEL);
		WRITE_COORD(vecStart.x);
		WRITE_COORD(vecStart.y);
		WRITE_COORD(vecStart.z);
		WRITE_COORD(vecVelocity.x);
		WRITE_COORD(vecVelocity.y);
		WRITE_COORD(vecVelocity.z);
		WRITE_ANGLE(flRotation);
		WRITE_SHORT(iModel);
		WRITE_BYTE(iSoundType);
		WRITE_BYTE(25);				// life in 0.1s
	MESSAGE_END();
}

//=============================================================================
//  NTF_BeamSetStartEntity @ 000c7758  (NTF_BeamSetStartEntity__FP7edict_si)
//
//  The edict form of CBeam::SetStartEntity.  The `<< 12` on the preserved
//  attachment nibble is Valve's own bug in effects.h and it is present in the
//  binary too (shl edx,0Ch @000c7806), so it is reproduced verbatim -- exactly
//  as the already-ported NTF_BeamSetEndEntity in neotf.cpp does.
//=============================================================================
void NTF_BeamSetStartEntity(edict_t *pBeam, int iStartEnt)
{
	if(!NTF_IsBeamClass(pBeam))
		return;

	pBeam->v.sequence = ((pBeam->v.sequence & 0xF000) << 12) | (iStartEnt & 0xFFF);
	pBeam->v.owner    = INDEXENT(iStartEnt);
}

//=============================================================================
//  NTF_BeamPointsInit @ 000c7bf8
//      (NTF_BeamPointsInit__FP7edict_sRC6VectorT1)
//
//  CBeam::PointsInit -- SetType(BEAM_POINTS==0), start/end positions, zero
//  both attachment nibbles, relink.
//=============================================================================
void NTF_BeamPointsInit(edict_t *pBeam, const Vector &vecStart, const Vector &vecEnd)
{
	if(!NTF_IsBeamClass(pBeam))
		return;

	pBeam->v.rendermode &= 0xF0;			// SetType(BEAM_POINTS)
	pBeam->v.origin      = vecStart;
	pBeam->v.angles      = vecEnd;
	pBeam->v.sequence   &= 0xFFF;			// SetStartAttachment(0)
	pBeam->v.skin       &= 0xFFF;			// SetEndAttachment(0)
	NTF_RelinkBeam(pBeam);
}

//=============================================================================
//  NTF_BeamEntsInit @ 000c7df8  (NTF_BeamEntsInit__FP7edict_sii)
//
//  CBeam::EntsInit -- SetType(BEAM_ENTS==2), both endpoints are entities.
//=============================================================================
void NTF_BeamEntsInit(edict_t *pBeam, int iStartEnt, int iEndEnt)
{
	if(!NTF_IsBeamClass(pBeam))
		return;

	pBeam->v.rendermode = (pBeam->v.rendermode & 0xF0) | 2;		// BEAM_ENTS
	NTF_BeamSetStartEntity(pBeam, iStartEnt);
	NTF_BeamSetEndEntity(pBeam, iEndEnt);
	pBeam->v.sequence &= 0xFFF;
	pBeam->v.skin     &= 0xFFF;
	NTF_RelinkBeam(pBeam);
}

//=============================================================================
//  NTF_PrivateBeamToPoint @ 0011700c
//      (NTF_PrivateBeamToPoint__FP7edict_siiiG6VectoriRC6Vector)
//
//  A TE_BEAMENTPOINT sent to one client only -- the "private" beam the radar
//  and the tracker use.  vecColor is a by-value Vector (g++ 2.x passes class
//  types by invisible reference, which is why it occupies one stack dword).
//
//  Reject conditions, in binary order: not a player (0011702A), dead
//  (0011702E, pev->deadflag), no playerclass (00117037) or no team (00117040).
//=============================================================================
int NTF_PrivateBeamToPoint(edict_t *pPlayer, int iSprite, int iLife, int iWidth,
                           Vector vecColor, int iBrightness, const Vector &vecEnd)
{
	if(!NeoTFIsPlayer(pPlayer))          return 0;
	if(pPlayer->v.deadflag)              return 0;
	if(!pPlayer->v.playerclass)          return 0;
	if(!pPlayer->v.team)                 return 0;

	MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, pPlayer);
		WRITE_BYTE(TE_BEAMENTPOINT);
		WRITE_SHORT(ENTINDEX(pPlayer));
		WRITE_COORD(vecEnd.x);
		WRITE_COORD(vecEnd.y);
		WRITE_COORD(vecEnd.z);
		WRITE_SHORT(iSprite);
		WRITE_BYTE(1);					// start frame
		WRITE_BYTE(10);					// frame rate
		WRITE_BYTE(iLife);
		WRITE_BYTE(iWidth);
		WRITE_BYTE(0);					// noise
		WRITE_BYTE((int)vecColor.x);
		WRITE_BYTE((int)vecColor.y);
		WRITE_BYTE((int)vecColor.z);
		WRITE_BYTE(iBrightness);
		WRITE_BYTE(2);					// scroll speed
	MESSAGE_END();

	return 1;
}

//=============================================================================
//  NTF_GetEyePosition @ 000c4be0
//      (NTF_GetEyePosition__FP7edict_sP6Vector)
//
//  studiohdr_t::eyeposition (offset 0x4C) of the entity's model, or the zero
//  vector plus a log line when the model pointer is unavailable.
//=============================================================================
void NTF_GetEyePosition(edict_t *pEntity, Vector *pvecEye)
{
	studiohdr_t *pstudiohdr = (studiohdr_t *)GET_MODEL_PTR(pEntity);

	if(!pstudiohdr)
	{
		UTIL_LogPrintf("[NEOTF] NTF_GetEyePosition() Can't get pstudiohdr ptr!\n");
		*pvecEye = g_vecZero;
		return;
	}

	pvecEye->x = pstudiohdr->eyeposition[0];
	pvecEye->y = pstudiohdr->eyeposition[1];
	pvecEye->z = pstudiohdr->eyeposition[2];
}

//=============================================================================
//  NeoTF_GiveNamedItem2 @ 000b0cfc
//      (NeoTF_GiveNamedItem2__FP7edict_sPCcRC6Vector)
//
//  The edict form: spawn a named item at an explicit origin.  NOTE that the
//  first parameter is never touched by the shipped code -- arg_0 is loaded
//  nowhere in the function -- so the item is not actually given to anyone, it
//  is just dropped in the world.  Reproduced as-is.
//=============================================================================
void NeoTF_GiveNamedItem2(edict_t *pEntity, const char *pszName, const Vector &vecOrigin)
{
	edict_t *pItem = CREATE_NAMED_ENTITY(MAKE_STRING(pszName));

	if(!pItem)
		return;

	pItem->v.origin      = vecOrigin;
	pItem->v.spawnflags |= SF_NORESPAWN;		// 1<<30, byte 3 of edict+547
	m_DispatchSpawn(pItem);
	NEOFLAG(pItem, 3);
}

//=============================================================================
//  NTF_AttachWeapon @ 00113bb4  (NTF_AttachWeapon__FP7edict_sPc)
//
//  Creates the "ntf_attach_weapon" info_target that rides a player (or a
//  decoy) as a visible weapon model: MOVETYPE_FOLLOW + SOLID_NOT, aiment and
//  owner both pointing at the carrier, and health/max_health parked at
//  1000000 as the sentinel NTF_AttachWeaponThink tests.
//=============================================================================
void NTF_AttachWeapon(edict_t *pEntity, char *pszModel)
{
	edict_t *pWeapon = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	Vector   vecAim;

	// 00113bdf: the binary does not test the result before writing to it.
	if(!pWeapon)
		return;

	pWeapon->v.origin = pEntity->v.origin;
	m_DispatchSpawn(pWeapon);
	NEOFLAG(pWeapon, 5);
	pWeapon->v.spawnflags |= SF_NORESPAWN;

	SET_MODEL(pWeapon, pszModel);
	UTIL_SetSize(VARS(pWeapon), g_vecZero, g_vecZero);
	UTIL_SetOrigin(VARS(pWeapon), pWeapon->v.origin);

	pWeapon->v.solid    = SOLID_NOT;
	pWeapon->v.movetype = MOVETYPE_FOLLOW;
	pWeapon->v.aiment   = pEntity;
	pWeapon->v.owner    = pEntity;

	UTIL_MakeVectors(pEntity->v.v_angle);
	pWeapon->v.angles   = pEntity->v.angles;
	pWeapon->v.angles.x = 0;
	pWeapon->v.angles.z = 0;

	vecAim = UTIL_VecToAngles(gpGlobals->v_forward);
	NTF_SetBlending(pWeapon, 0, vecAim.x);

	pWeapon->v.max_health = 1000000.0;
	pWeapon->v.health     = 1000000.0;
	pWeapon->v.velocity   = pEntity->v.velocity;
	pWeapon->v.avelocity  = g_vecZero;
	pWeapon->v.classname  = MAKE_STRING("ntf_attach_weapon");
	pWeapon->v.nextthink  = gpGlobals->time + 0.1;
}

//=============================================================================
//  NTF_AttachWeaponThink @ 00113d8c  (NTF_AttachWeaponThink__FP7edict_s)
//
//  Keeps the attached weapon lined up with its carrier.  Self-destructs when
//  the carrier is gone, freed, or when the 1000000 health sentinel has been
//  cleared.
//
//  Float polarity, read from the masks:
//    00113DDA  fld 999990 / fcomp pev->health / and ah,5  / jnz -> keep alive
//              only while 999990 < health, i.e. kill when health <= 999990.
//    00113E41  fcomp 0.875 / and ah,45h / jnz -> the decoy jitter arm runs
//              only when RANDOM_FLOAT(0,1) > 0.875.
//    00113F26  fld1 / fcompp / and ah,45h / cmp ah,1 / jz -> loop again while
//              1.0 < x*x+y*y, i.e. the usual "reject outside the unit disc".
//=============================================================================
int NTF_AttachWeaponThink(edict_t *pEntity)
{
	edict_t *pOwner = pEntity->v.owner;
	bool     bGone  = false;
	Vector   vecAim;

	if(FNullEnt(pOwner))				// !owner || !OFFSET(owner)
		bGone = true;

	if(bGone || pOwner->free || !(999990.0 < pEntity->v.health))
	{
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if(FStrEq(STRING(pOwner->v.netname), "decoy_pushable")
	   && RANDOM_FLOAT(0, 1.0) > 0.875)
	{
		Vector vecRight;
		Vector vecUp;
		float  flSpread = 0.17365f;		// sin(10 degrees)
		float  x, y;

		UTIL_MakeVectors(pOwner->v.angles);
		vecRight = gpGlobals->v_right;
		vecUp    = gpGlobals->v_up;

		do
		{
			x = RANDOM_FLOAT(-0.5, 0.5) + RANDOM_FLOAT(-0.5, 0.5);
			y = RANDOM_FLOAT(-0.5, 0.5) + RANDOM_FLOAT(-0.5, 0.5);
		}
		while(x * x + y * y > 1.0);

		pOwner->v.angles = pOwner->v.angles
		                 + vecRight * (x * flSpread)
		                 + vecUp    * (y * flSpread);
	}

	UTIL_MakeVectors(pOwner->v.v_angle);
	pEntity->v.angles   = pOwner->v.angles;
	pEntity->v.angles.x = 0;
	pEntity->v.angles.z = 0;

	vecAim = UTIL_VecToAngles(gpGlobals->v_forward);
	NTF_SetBlending(pEntity, 0, vecAim.x);

	pEntity->v.nextthink = gpGlobals->time + RANDOM_FLOAT(0.1, 0.3);
	return 1;
}

//=============================================================================
//  NTF_IsFlaginfo @ 001145bc  (NTF_IsFlaginfo__FPc)
//
//  Recognises the localiser tokens TFC maps use for flag / goal status text,
//  so the HUD scanner can skip them.
//=============================================================================
bool NTF_IsFlaginfo(char *pszText)
{
	if(FStrEq(pszText, "#Item_missing"))            return true;
	if(UTIL_IsSubstring(pszText, "#cz_",       true)) return true;
	if(UTIL_IsSubstring(pszText, "#2fort_",    true)) return true;
	if(UTIL_IsSubstring(pszText, "#well_",     true)) return true;
	if(UTIL_IsSubstring(pszText, "#hunted_",   true)) return true;
	if(UTIL_IsSubstring(pszText, "#rock_",     true)) return true;
	if(UTIL_IsSubstring(pszText, "#football_", true)) return true;
	if(UTIL_IsSubstring(pszText, "#dustbowl_", true)) return true;
	if(UTIL_IsSubstring(pszText, "#dblmint_",  true)) return true;
	if(UTIL_IsSubstring(pszText, "#warpath_",  true)) return true;
	if(UTIL_IsSubstring(pszText, "#war_",      true)) return true;
	if(UTIL_IsSubstring(pszText, "#italy_",    true)) return true;
	return false;
}

//=============================================================================
//  NTF_DeployLTD @ 00114e94  (NTF_DeployLTD__FP7edict_s)
//
//  Laser target designator.  Only fires when the player's current weapon
//  (EntInfo2[].CurWeapon) is 14 or 15 -- the binary tests
//  `(unsigned)(CurWeapon - 14) > 1` at 00114ebf.
//=============================================================================
void NTF_DeployLTD(edict_t *pEntity)
{
	edict_t *pSpot;
	int      idx = ENTINDEX(pEntity);

	if((unsigned int)(EntInfo2[idx].CurWeapon - 14) > 1)
	{
		UTIL_LogPrintf("DEBUG LTD: In DEPLOY, Skipping Create.\n");
		return;
	}

	pSpot = CREATE_NAMED_ENTITY(MAKE_STRING("laser_spot"));

	// 00114ee4: the binary does not test the result before writing to it.
	if(!pSpot)
		return;

	m_DispatchSpawn(pSpot);

	pSpot->v.owner       = NULL;
	pSpot->v.euser1      = pEntity;
	pSpot->v.angles      = g_vecZero;
	pSpot->v.origin      = pEntity->v.origin;
	pSpot->v.health      = 1000000.0;
	pSpot->v.takedamage  = 0;
	pSpot->v.playerclass = pEntity->v.playerclass;
	pSpot->v.iuser1      = 0;
	pSpot->v.iuser2      = 0;

	UTIL_SetSize(VARS(pSpot), Vector(0, 0, 0), Vector(0, 0, 0));

	pSpot->v.flags &= ~FL_NOTARGET;		// and byte [ebx+224h],7Fh @00114fc5
	NEOFLAG(pSpot, 5);

	pSpot->v.classname = MAKE_STRING("ntf_laser_spot");
	pSpot->v.nextthink = gpGlobals->time + 0.1;

	UTIL_LogPrintf("DEBUG LTD: In DEPLOY, Creating Laser Spot.\n");
}

//=============================================================================
//  NeoTFGetSGTeamFromBase @ 0011238c  (NeoTFGetSGTeamFromBase__FP7edict_s)
//=============================================================================
int NeoTFGetSGTeamFromBase(edict_t *pEntity)
{
	edict_t *pSG = UTIL_GetSentryGunFromBase(pEntity);

	if(!pSG)
		return 0;

	return NeoTFGetSGTeam(pSG);
}

//=============================================================================
//  NeoTFVisibleEnemy @ 0008dba0  (NeoTFVisibleEnemy__FP7edict_sff)
//
//  "Is there an enemy within flRange inside flDot of my facing?"  With a NULL
//  edict the binary falls back to the world edict (pfnPEntityOfEntOffset(0)).
//  The looker's own origin is read as `*(dword*)pvPrivateData + 8`: under the
//  old g++ 2.x layout CBaseEntity's vptr sits after the data members, so word
//  0 of the object is `entvars_t *pev` and +8 is pev->origin.
//=============================================================================
int NeoTFVisibleEnemy(edict_t *pEntity, float flRange, float flDot)
{
	edict_t     *pLook = pEntity;
	CBaseEntity *pCEnt = NULL;

	if(!pLook)
		pLook = (*g_engfuncs.pfnPEntityOfEntOffset)(0);		// world

	if(pLook)
		pCEnt = (CBaseEntity *)pLook->pvPrivateData;

	// 0008DBE2 dereferences pCEnt unconditionally; guarded here.
	if(!pCEnt || !pCEnt->pev)
		return 0;

	return (GetClosestEnemy(pCEnt, pCEnt->pev->origin, flRange, flDot, true) != NULL) ? 1 : 0;
}

//=============================================================================
//  NTF_RespawnPlayer @ 00116d38  (NTF_RespawnPlayer__FP7edict_s)
//
//  Fires a synthetic info_tfgoal "use" at the player whose only effect is
//  goal_result 41 -- 1.9's respawn result code.
//=============================================================================
bool NTF_RespawnPlayer(edict_t *pEntity)
{
	infotfgoal_t itg;

	if(!NeoTFIsPlayer(pEntity))
		return false;

	NTF_Init_ITG(&itg);
	itg.wait            = 30.0;			// +0x104
	itg.goal_activation = 0;			// +0x1454
	itg.goal_effects    = 1;			// +0x1458
	itg.goal_result     = 41;			// +0x145c
	NTF_SetUseITG(pEntity, itg, true);
	return true;
}

//=============================================================================
//  NeoTFRoundOver @ 0010f214  (NeoTFRoundOver__Fv)
//
//  Stamps the round-over time (read back by NeoTFJetpack) and sweeps every
//  buildable classname off the map.  The last arm picks the remote flavour
//  from the ntf_old_remotes cvar.
//=============================================================================
void NeoTFRoundOver(void)
{
	int iOldRemotes = (int)CVAR_GET_FLOAT("ntf_old_remotes");

	NTF_RoundOverStamp = gpGlobals->time;			// 0x00602490

	if(Features & FEAT_DEVMODE)
		UTIL_LogPrintf("[NEOTF] Round is over - destroying buildables...\n");

	NeoTFDestroyBuildable("ntf_multigun");
	NeoTFDestroyBuildable("ntf_teslacoil");
	NeoTFDestroyBuildable("ntf_lrlauncher");
	NeoTFDestroyBuildable("ntf_rocklauncher");
	NeoTFDestroyBuildable("ntf_grenlauncher");
	NeoTFDestroyBuildable("ntf_crowbar");
	NeoTFDestroyBuildable("ntf_flamegun");
	NeoTFDestroyBuildable("ntf_displacer");
	NeoTFDestroyBuildable("ntf_biocannon");
	NeoTFDestroyBuildable("ntf_biocannon_infection");
	NeoTFDestroyBuildable("ntf_mine");
	NeoTFDestroyBuildable("ntf_sensormine");
	NeoTFDestroyBuildable("ntf_teleporter");
	NeoTFDestroyBuildable("ntf_shield");
	NeoTFDestroyBuildable("ntf_amlauncher");
	NeoTFDestroyBuildable("ntf_freezethrower");
	NeoTFDestroyBuildable("ntf_invis_powerup");
	NeoTFDestroyBuildable("ntf_bouncepad");
	NeoTFDestroyBuildable("ntf_samlauncher");
	NeoTFDestroyBuildable("ntf_hoverboard");
	NeoTFDestroyBuildable("ntf_mortar");
	NeoTFDestroyBuildable("ntf_mortarmarker");
	NeoTFDestroyBuildable("ntf_squeak");
	NeoTFDestroyBuildable("ntf_shuriken");
	NeoTFDestroyBuildable("ntf_ladder");
	NeoTFDestroyBuildable("ntf_airpod");
	NeoTFDestroyBuildable("ntf_monster_tripmine");
	NeoTFDestroyBuildable("ntf_hw_powerup");

	if(iOldRemotes)
		NeoTFDestroyBuildable("ntf_remote");
	else
		NeoTFDestroyBuildable("ntf_reconremote");
}

//=============================================================================
//  Three functions the shipped 1.9 build compiles to an empty body.  They are
//  `push ebp / mov ebp,esp / mov esp,ebp / pop ebp / ret` and nothing else --
//  seven bytes each, no eax touched, so all three are void.  They are still
//  live call sites (NTF_RecordEmitSound is called from pfnEmitSound), so they
//  have to exist; 1.9 evidently gutted the bodies rather than the callers.
//=============================================================================

// NeoTFReturnView @ 001065a4 (NeoTFReturnView__FP7edict_s)
void NeoTFReturnView(edict_t *pEntity)
{
}

// NTF_DeployTransBeacon @ 000e3448 (NTF_DeployTransBeacon__FP7edict_s)
void NTF_DeployTransBeacon(edict_t *pEntity)
{
}

// NTF_RecordEmitSound @ 00116190 (NTF_RecordEmitSound__FP7edict_siPCc)
void NTF_RecordEmitSound(edict_t *pEntity, int iChannel, const char *pszSample)
{
}
