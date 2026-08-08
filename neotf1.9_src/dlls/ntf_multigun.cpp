//
// ntf_multigun.cpp -- NeoTF 1.9.0 multigun subsystem.
//
// Ported from neotf1.9_bin/dlls/NeoTF_i486.so (ELF32, not stripped, GCC 2.95).
// Every function carries the virtual address it was read at.
//
// Conventions used while reading the Hex-Rays output:
//   * edict_t* + 128 == &edict->v, so a decompiled "a1 + 136" is v.origin.x
//     and "a1 + 788" is v.euser1.
//   * unk_6F0Cxx are indirect calls through g_engfuncs; the table base is
//     006F0B40, which pins unk_6F0C5C == pfnIndexOfEdict (ENTINDEX),
//     unk_6F0BF8 == pfnMessageBegin, unk_6F0BB4 == pfnEmitSound, etc.
//   * "(v & 0x45)" tests are x87 condition-code temporaries; they have been
//     folded back into ordinary float comparisons using the names Hex-Rays
//     itself assigned to the c0/c3 booleans.
//
// Anything that could not be read directly is marked INFERRED.
//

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
#include "ntf_multigun.h"

// The Metamod dispatch wrappers. Every entity this file creates is spawned
// through these, not the bare SDK DispatchSpawn/DispatchTouch -- the binary
// calls m_DispatchSpawn__FP7edict_s / m_DispatchTouch__FP7edict_sT0. They are
// declared in ntf_admin.h / ntf_monsters.h / ntf_specials.h, none of which this
// TU can include (they collide), so redeclare them here as those headers do.
extern void m_DispatchSpawn(edict_t *pEntity);
extern void m_DispatchTouch(edict_t *pEntity, edict_t *pOther);

// ---------------------------------------------------------------------------
// File-scope state.
//
// NeoTFMGType @ .data 0014d1a0 -- the 9 x 64 byte classname table, read
// verbatim out of the shipped .so.
// ---------------------------------------------------------------------------
char NeoTFMGType[MGTYPE_COUNT][64] =
{
    "ntf_multigun",
    "ntf_flamegun",
    "ntf_teslacoil",
    "ntf_grenlauncher",
    "ntf_rocklauncher",
    "ntf_lrlauncher",
    "ntf_crowbar",
    "ntf_displacer",
    "ntf_biocannon"
};

// 1.9 per-entity tables. These are the 1.9 strides; neotf.h still carries the
// 1.1 shapes under the names EntTimes/EntInfo, so these are kept separate
// until the main thread widens them. See ntf_multigun.h.
ntf_enttimes19_t  NTFEntTimes[NTF_MAX_ENTS];
ntf_entinfo19_t   NTFEntInfo[NTF_MAX_ENTS];
ntf_entinfo219_t  NTFEntInfo2[NTF_MAX_ENTS];
ntf_currammo19_t  NTFCurrAmmo[NTF_MAX_ENTS];

// .bss 006028b8 -- cached ntf_max_multiguns, written by NeoTFDispatchSpawn and
// NeoTFStartFrame, read only by NTF_EmpMGDmgFactor().
int NTF_MaxMultiguns = 0;

// ---------------------------------------------------------------------------
// Small shared helper. Both NeoTFMultigunBuild @ 000d0034 and
// NeoTFBioCannonThink @ 000d5928 carry this identical inlined team->colour
// switch; it is factored out here, behaviour unchanged.
// ---------------------------------------------------------------------------
static Vector NTF_MGTeamColor(int iTeam)
{
	switch(iTeam)
	{
	case 1:  return Vector(0, 0, 255);      // blue
	case 2:  return Vector(255, 0, 0);      // red
	case 3:  return Vector(255, 255, 0);    // yellow
	case 4:  return Vector(0, 255, 0);      // green
	default: return Vector(255, 255, 255);
	}
}

// ===========================================================================
// NeoTFIsMultigun @ 000d7ed4
// ===========================================================================
bool NeoTFIsMultigun(edict_t *pEntity)
{
	return FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_flamegun")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_teslacoil")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_grenlauncher")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_rocklauncher")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_lrlauncher")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_crowbar")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_displacer")
		|| FStrEq(STRING(pEntity->v.classname), "ntf_biocannon");
}

// ===========================================================================
// NeoTFHasMgInfection @ 000d7e8c
// ===========================================================================
bool NeoTFHasMgInfection(edict_t *pEntity)
{
	CBaseEntity *pCInfection = NULL;

	while((pCInfection = UTIL_FindEntityByClassname(pCInfection, "ntf_biocannon_infection")) != NULL)
	{
		if(pCInfection->pev->euser2 == pEntity) return TRUE;
	}
	return FALSE;
}

// ===========================================================================
// NTF_EmpMGDmgFactor @ 000d965c
//
// EMP grenades hurt a multigun more the more multiguns the server allows.
// The switch is on the cached ntf_max_multiguns value (.bss 006028b8).
// ===========================================================================
float NTF_EmpMGDmgFactor(void)
{
	float flResult = 1.0;

	switch(NTF_MaxMultiguns)
	{
	case 0:
	case 1:  flResult = 1.0; break;
	case 2:  flResult = 1.2; break;
	case 3:
	case 4:  flResult = 1.3; break;
	case 5:
	case 6:  flResult = 1.6; break;
	case 7:
	case 8:  flResult = 2.0; break;
	case 9:
	case 10: flResult = 2.8; break;
	default: break;
	}
	return flResult;
}

// ===========================================================================
// NeoTFPrintMGHealth @ 000d7170
//
// bConsole == true  -> chat/console lines, walks every MG type.
// bConsole == false -> one status bar line, stops after the first hit.
// Returns the number of multiguns found.
// ===========================================================================
int NeoTFPrintMGHealth(edict_t *pEntity, bool bConsole)
{
	CBaseEntity *pCMG = NULL;
	char *pszType = NeoTFMGType[0];
	int Count = 0;
	int Type = 0;
	char s[80];

	while(1)
	{
		pCMG = UTIL_FindEntityByClassname(pCMG, pszType);
		if(pCMG)
		{
			if(pCMG->pev->euser1 == pEntity)
			{
				if(Count <= 0)
				{
					sprintf(s, "Multigun health: %.f%%%% (%s)\n",
						NeoTFGetEntityHealthPercent(pCMG->pev->health, MULTIGUN_HEALTH), pszType);
					if(!bConsole)
					{
						NeoTFSendStatusBarText(pEntity, s, 0, 0);
						Count++;
						break;
					}
					ClientPrint(pEntity, HUD_PRINTTALK, s);
					Count++;
				}
				else
				{
					// (sic) 1.9 formats this line but never prints it.
					sprintf(s, "> Multigun #%d health: %.f%%%% (%s)\n", Count + 1,
						NeoTFGetEntityHealthPercent(pCMG->pev->health, MULTIGUN_HEALTH), pszType);
					Count++;
				}
			}
			if(bConsole || !Count) continue;
		}
		if(!bConsole && Count) break;
		if(++Type > 8) break;
		pszType = NeoTFMGType[Type];
	}
	return Count;
}

// ===========================================================================
// NeoTFKillMG @ 000d745c
// ===========================================================================
int NeoTFKillMG(edict_t *pPlayer, edict_t *pMultigun, char *pszExtra)
{
	edict_t *pBomb;

	pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	m_DispatchSpawn(pBomb);
	pBomb->v.origin = pMultigun->v.origin;
	pBomb->v.velocity = Vector(0, 0, 0);
	pBomb->v.dmg = 100;
	pBomb->v.owner = pPlayer;
	pBomb->v.effects |= EF_NODRAW;
	pBomb->v.nextthink = gpGlobals->time;
	pBomb->v.classname = MAKE_STRING("ntf_multigun_detonation");

	if(NTF_MGCOUNT(pPlayer) > 0) NTF_MGCOUNT(pPlayer)--;
	NeoTFTalkEntity(pPlayer, "> Your multigun was destroyed.\n");
	NTF_STATUSDIRTY(pPlayer) = 1;

	UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"ntf_destroyed_mg\" (type \"%s\")%s\n",
		STRING(pMultigun->v.euser1->v.netname),
		GETPLAYERUSERID(pMultigun->v.euser1),
		NTF_GetPlayerAuthId(pMultigun->v.euser1),
		NeoTFGetTeamName(pMultigun->v.euser1->v.team),
		STRING(pMultigun->v.classname),
		pszExtra);

	pMultigun->v.flags |= FL_KILLME;
	return 1;
}

// ===========================================================================
// NeoTFDetonateMG @ 000d72e4
//
// Blows up every multigun of one classname owned by pPlayer.
// ===========================================================================
void NeoTFDetonateMG(edict_t *pPlayer, char *pszClassname)
{
	CBaseEntity *pCMG = NULL;
	edict_t *pOrigOwner;
	char s[80];

	s[0] = 0;
	while((pCMG = UTIL_FindEntityByClassname(pCMG, pszClassname)) != NULL)
	{
		if(pCMG->pev->euser1 != pPlayer) continue;

		pOrigOwner = pCMG->pev->euser2;
		if(!FNullEnt(pOrigOwner) && !pOrigOwner->free)
		{
			if(NTF_MGCOUNT(pOrigOwner) > 0) NTF_MGCOUNT(pOrigOwner)--;
			ClientPrint(pOrigOwner, HUD_PRINTTALK, "> Your captured multigun was destroyed.\n");
			sprintf(s, " (orig_owner \"%s<%d><%s><%s>\")",
				STRING(pOrigOwner->v.netname),
				GETPLAYERUSERID(pOrigOwner),
				NTF_GetPlayerAuthId(pOrigOwner),
				NeoTFGetTeamName(pOrigOwner->v.team));
		}
		NeoTFKillMG(pPlayer, pCMG->pev->pContainingEntity, s);
	}
}

// ===========================================================================
// NeoTFMultigunDetspecial @ 000d08bc
//
// "detspecial": an engineer with more than one multigun and looking straight
// at one of his own detonates just that one; otherwise everything goes.
// ===========================================================================
void NeoTFMultigunDetspecial(edict_t *pEntity)
{
	int MaxMG;
	int MGCount;
	bool bDidOne = false;
	edict_t *pMG;
	int i;

	MaxMG = (int)NTF_SetCvarLimits("ntf_max_multiguns", 0, 10);
	MGCount = NTF_MGCOUNT(pEntity);

	if(!FStrEq(Cmd_Argv(0), "detspecial")) return;

	if(pEntity->v.playerclass == CLASS_ENGINEER && MaxMG > 1 && MGCount > 1)
	{
		pMG = NeoTFFindEntityForward(pEntity);
		if(pMG && NeoTFIsMultigun(pMG) && pMG->v.euser1 == pEntity)
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(0);                              // TE_BEAMPOINTS
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + pEntity->v.view_ofs.z);
				WRITE_COORD(pMG->v.origin.x);
				WRITE_COORD(pMG->v.origin.y);
				WRITE_COORD(pMG->v.origin.z + 32);
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(1);                              // start frame
				WRITE_BYTE(30);                             // framerate
				WRITE_BYTE(5);                              // life
				WRITE_BYTE(20);                             // width
				WRITE_BYTE(96);                             // noise
				WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255);
				WRITE_BYTE(128);                            // brightness
				WRITE_BYTE(150);                            // speed
			MESSAGE_END();

			NeoTFKillMG(pEntity, pMG, " (via Selected detonation)");
			bDidOne = true;
		}
	}

	if(!bDidOne)
	{
		for(i = 8; i >= 0; i--)
			NeoTFDetonateMG(pEntity, NeoTFMGType[8 - i]);
	}
}

// ===========================================================================
// NeoTFMultigunBuild @ 000d0034
//
// "buildspecial" / "_special2". 1.9 costs cells (ntf_mg_armor) rather than
// 1.1's flat 50 armour, allows up to ntf_max_multiguns of them, and refuses
// to build with another live player inside 72 units.
// ===========================================================================
void NeoTFMultigunBuild(edict_t *pEntity)
{
	int MaxMG;
	int Cost;
	TraceResult tr;
	CBaseEntity *pCPlayer;
	bool Blocked;
	edict_t *pMultigun;
	char s[92];

	MaxMG = (int)NTF_SetCvarLimits("ntf_max_multiguns", 0, 10);

	if((FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "_special2"))
		&& !pEntity->v.deadflag
		&& NTF_MGCOUNT(pEntity) < MaxMG)
	{
		if(NeoTFNoBuild(pEntity)) return;

		s[0] = 0;
		Blocked = false;
		pCPlayer = NULL;
		while((pCPlayer = UTIL_FindEntityByClassname(pCPlayer, "player")) != NULL)
		{
			bool bClose = false;
			if((pCPlayer->pev->origin - pEntity->v.origin).Length() < 72
				&& IsAlive(pCPlayer->pev->pContainingEntity))
				bClose = (ENTINDEX(pCPlayer->pev->pContainingEntity) != ENTINDEX(pEntity));
			if(bClose) Blocked = true;
			if(Blocked)
			{
				sprintf(s, "> ERROR: Another Player in build Range...cancelling Build.\n");
				NeoTFNoSpamTalkEntity(pEntity, s);
				return;
			}
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		UTIL_TraceLine(pEntity->v.origin,
			pEntity->v.origin + Vector(gpGlobals->v_forward.x * 64, gpGlobals->v_forward.y * 64, 0),
			dont_ignore_monsters, pEntity, &tr);
		if(tr.flFraction != 1.0) return;
		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64))) return;

		Cost = (int)NTF_SetCvarLimits("ntf_mg_armor", 5, 200);
		if(NTF_CELLS(pEntity) < Cost)
		{
			sprintf(s, "> You need %d Cells to build this.\n", Cost);
			NeoTFNoSpamTalkEntity(pEntity, s);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_mg");
		NTF_AdjustPlayerCellAmmo(pEntity, -Cost);

		pMultigun = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pMultigun);
		pMultigun->v.origin = tr.vecEndPos;
		pMultigun->v.angles = pEntity->v.v_angle;
		pMultigun->v.angles.x = 0;
		pMultigun->v.angles.z = 0;
		pMultigun->v.angles.y += 180;                       // face the player
		if(pMultigun->v.angles.y >= 360) pMultigun->v.angles.z -= 360;  // (sic, 1.1 bug kept in 1.9)
		UTIL_MakeVectors(pEntity->v.v_angle);
		pMultigun->v.velocity = Vector(0, 0, 0);
		pMultigun->v.takedamage = DAMAGE_YES;
		pMultigun->v.max_health = NTF_MG_BASEHEALTH;
		pMultigun->v.health = NTF_MG_BASEHEALTH;
		pMultigun->v.fuser4 = NTF_MG_BASEHEALTH;            // last announced health
		pMultigun->v.euser1 = pEntity;                      // owner
		pMultigun->v.euser2 = NULL;                         // original owner (capture)
		pMultigun->v.euser3 = NULL;                         // model addon
		pMultigun->v.iuser2 = 0;                            // required playerclass
		pMultigun->v.deadflag = 0;
		pMultigun->v.movetype = MOVETYPE_TOSS;
		pMultigun->v.solid = SOLID_BBOX;
		pMultigun->v.team = pEntity->v.team;
		NeoTFSetEntKeyValue(pMultigun, "team_no", UTIL_dtos1(pEntity->v.team));
		SET_MODEL(pMultigun, "models/sentry.mdl");
		NEOFLAG(pMultigun, 13);
		UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 64));
		pMultigun->v.classname = MAKE_STRING("ntf_multigun");
		pMultigun->v.nextthink = gpGlobals->time;
		NTFEntTimes[ENTINDEX(pMultigun)].f[NTFT_MGGIB] = gpGlobals->time;

		pMultigun->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		pMultigun->v.rendermode = kRenderTransAdd;
		pMultigun->v.renderamt = 128;
		pMultigun->v.renderfx = kRenderFxGlowShell;
		pMultigun->v.rendercolor = NTF_MGTeamColor(pEntity->v.team);

		NTF_MGCOUNT(pEntity)++;
		NTF_STATUSDIRTY(pEntity) = 1;
		EMIT_SOUND_DYN2(pMultigun, CHAN_ITEM, "weapons/building.wav", 1.0, 0.8, 0, PITCH_NORM);
		return;
	}

	if(FStrEq(Cmd_Argv(0), "buildspecial") || FStrEq(Cmd_Argv(0), "_special2"))
	{
		if(NTF_MGCOUNT(pEntity) >= MaxMG && !pEntity->v.deadflag)
		{
			// Report the health of what we already have. If nothing came back
			// the multigun must have been captured, so say so (rate limited).
			int Found = NeoTFPrintMGHealth(pEntity, TRUE);
			NeoTFPrintMGHealth(pEntity, FALSE);
			if(!Found && (int)CVAR_GET_FLOAT("ntf_capture_mg"))
			{
				if(NTFEntTimes[ENTINDEX(pEntity)].f[NTFT_MGNAG] < gpGlobals->time)
				{
					ClientPrint(pEntity, HUD_PRINTTALK, "> You already have a multigun, and it's been captured.\n");
					ClientPrint(pEntity, HUD_PRINTTALK, "> It must be destroyed before you can build another!\n");
					NTFEntTimes[ENTINDEX(pEntity)].f[NTFT_MGNAG] = gpGlobals->time + 1.0;
				}
			}
		}
	}
}

// ===========================================================================
// NeoTFMultigunThink @ 000d0b50
//
// Shared tail think for every multigun variant: environment damage, EMP
// grenades, the +use dismantle, damage reporting and destruction.
// ===========================================================================
bool NeoTFMultigunThink(edict_t *pEntity)
{
	CBaseEntity *pCEmp;
	CBaseEntity *pCFound;
	CBaseEntity *pCTouch;
	edict_t *pBomb;
	int Dist;
	bool bOrigOwnerGone;
	char s[80];

	// Stuck in the world, or standing in a no-build area: bleed health.
	if(UTIL_PointContents(VecBModelOrigin(pEntity)) == CONTENTS_SOLID
		|| NeoTFNoBuildAreas(pEntity, 64))
		pEntity->v.health -= 75;

	// ---- EMP grenades ----------------------------------------------------
	pCFound = NULL;
	Dist = 0x2000;
	pCEmp = NULL;
	while((pCEmp = UTIL_FindEntityByClassname(pCEmp, "tf_weapon_empgrenade")) != NULL)
	{
		bool bHit = false;
		int iff = NeoTFGetIFF(pCEmp->pev->owner, pEntity->v.euser1);
		if((float)Dist > (pCEmp->pev->origin - pEntity->v.origin).Length() && !pCEmp->pev->deadflag)
			bHit = (iff == 3);          // 3 == enemy
		if(bHit)
		{
			pCFound = pCEmp;
			Dist = (int)(pCEmp->pev->origin - pEntity->v.origin).Length();
		}
	}

	if(pCFound && Dist < 96)
	{
		if(pEntity->v.health - NTF_EmpMGDmgFactor() * 150.0 >= NTF_MG_DEADHEALTH)
		{
			pEntity->v.health -= NTF_EmpMGDmgFactor() * 150.0;
		}
		else
		{
			// The EMP finishes it off: go inert and cook off a big grenade.
			pEntity->v.health = NTF_MG_DEADHEALTH + 1.0;
			pEntity->v.deadflag = 1;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_SPRITE);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 256);
				WRITE_SHORT(precached_models[PMDL_BLAST]);
				WRITE_BYTE(75);
				WRITE_BYTE(255);
			MESSAGE_END();

			pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBomb);
			pBomb->v.origin = pEntity->v.origin;
			pBomb->v.velocity = Vector(0, 0, 0);
			pBomb->v.dmg = 330;
			pBomb->v.owner = pCFound->pev->owner;
			pBomb->v.effects |= EF_NODRAW;
			pBomb->v.nextthink = gpGlobals->time;
			pBomb->v.classname = MAKE_STRING("empgrenade");
		}

		if(!pCFound->pev->deadflag)
		{
			pCFound->pev->deadflag = 2;
			pCFound->pev->velocity = g_vecZero;
			pCFound->pev->dmgtime = gpGlobals->time;
		}
	}

	// ---- standing on it dismantles it ------------------------------------
	if(pEntity->v.flags & FL_ONGROUND)
	{
		pCTouch = NULL;
		while((pCTouch = UTIL_FindEntityInSphere(pCTouch, pEntity->v.origin, 15.0)) != NULL)
		{
			if(!FStrEq(STRING(pCTouch->pev->classname), "player")) continue;
			if(!IsAlive(pCTouch->pev->pContainingEntity)) continue;
			if(FStrEq(NeoTFGetTeamName(pCTouch->pev->team), "SPECTATOR")
				&& pCTouch->pev->movetype == MOVETYPE_NOCLIP
				&& !pCTouch->pev->solid) continue;

			if(!(pCTouch->pev->flags & FL_ONGROUND) || (pCTouch->pev->button & IN_JUMP))
			{
				pCTouch->pev->velocity.z -= 256;
			}
			else
			{
				EMIT_SOUND_DYN2(pEntity, CHAN_ITEM, "weapons/building.wav", 0, 0, SND_STOP, PITCH_NORM);
				if(pEntity->v.euser2)
				{
					// A captured multigun cannot be walked off, only worn down.
					pEntity->v.health -= 20;
				}
				else
				{
					if(NTF_MGCOUNT(pEntity->v.euser1) > 0) NTF_MGCOUNT(pEntity->v.euser1)--;
					if(!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
					{
						NTF_STATUSDIRTY(pEntity->v.euser1) = 1;
						ClientPrint(pEntity->v.euser1, HUD_PRINTTALK, "> Your multigun has malfunctioned...dismantling it.\n");
						NeoTFLogTriggerCommand(pEntity->v.euser1, "ntf_dismantled_multigun", pEntity->v.euser1);
					}
					pEntity->v.flags |= FL_KILLME;
				}
			}
		}
	}

	// ---- still valid? ----------------------------------------------------
	s[0] = 0;
	bOrigOwnerGone = false;
	if(!FNullEnt(pEntity->v.euser2) && GETPLAYERUSERID(pEntity->v.euser2) == -1)
		bOrigOwnerGone = true;

	if(!FNullEnt(pEntity->v.euser1)
		&& !pEntity->v.euser1->free
		&& pEntity->v.health >= NTF_MG_DEADHEALTH
		&& pEntity->v.team == pEntity->v.euser1->v.team
		&& (pEntity->v.euser1->v.playerclass == CLASS_ENGINEER || pEntity->v.iuser2)
		&& (!pEntity->v.iuser2 || pEntity->v.iuser2 == pEntity->v.euser1->v.playerclass)
		&& !bOrigOwnerGone)
	{
		if(pEntity->v.fuser4 != pEntity->v.health)
		{
			if(!pEntity->v.deadflag)
			{
				sprintf(s, "Multigun DAMAGED!  Health: %.f%%%%\n",
					NeoTFGetEntityHealthPercent(pEntity->v.health, MULTIGUN_HEALTH));
				ClientPrint(pEntity->v.euser1, HUD_PRINTNOTIFY, s);
			}
			pEntity->v.fuser4 = pEntity->v.health;
			if(NTFEntTimes[ENTINDEX(pEntity)].f[NTFT_MGGIB] < gpGlobals->time)
			{
				UTIL_ComputerGibs(pEntity->v.origin, 352.0, 3, 5.0);
				NTFEntTimes[ENTINDEX(pEntity)].f[NTFT_MGGIB] = gpGlobals->time + 2.0;
			}
			NTF_STATUSDIRTY(pEntity->v.euser1) = 1;
		}
		pEntity->v.nextthink = RANDOM_FLOAT(0.1, 0.3) + gpGlobals->time;
		return 1;
	}

	// ---- destroy ---------------------------------------------------------
	if(NTF_MGCOUNT(pEntity->v.euser1) > 0) NTF_MGCOUNT(pEntity->v.euser1)--;

	if(!FNullEnt(pEntity->v.euser2))
	{
		edict_t *pOrig = pEntity->v.euser2;
		if(!pOrig->free)
		{
			if(NTF_MGCOUNT(pOrig) > 0) NTF_MGCOUNT(pOrig)--;
			ClientPrint(pOrig, HUD_PRINTTALK, "> Your captured multigun was destroyed.\n");
		}
		sprintf(s, " (orig_owner \"%s<%d><%s><%s>\")",
			STRING(pOrig->v.netname),
			GETPLAYERUSERID(pOrig),
			NTF_GetPlayerAuthId(pOrig),
			NeoTFGetTeamName(pOrig->v.team));
	}

	UTIL_LogPrintf("World triggered \"ntf_destroyed_mg\" against \"%s<%d><%s><%s>\" (type \"%s\")%s\n",
		STRING(pEntity->v.euser1->v.netname),
		GETPLAYERUSERID(pEntity->v.euser1),
		NTF_GetPlayerAuthId(pEntity->v.euser1),
		NeoTFGetTeamName(pEntity->v.euser1->v.team),
		STRING(pEntity->v.classname),
		s);

	if(!pEntity->v.deadflag)
	{
		pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBomb);
		pBomb->v.origin = pEntity->v.origin;
		pBomb->v.velocity = Vector(0, 0, 0);
		pBomb->v.dmg = 100;
		pBomb->v.owner = pEntity->v.euser1;
		pBomb->v.effects |= EF_NODRAW;
		pBomb->v.nextthink = gpGlobals->time;
		pBomb->v.classname = MAKE_STRING("ntf_multigun_detonation");
	}

	if(!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
	{
		NeoTFTalkEntity(pEntity->v.euser1, "> Your multigun was destroyed.\n");
		NTF_STATUSDIRTY(pEntity->v.euser1) = 1;
	}

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFUpgradeMG @ 000d7624
//
// One code path for both "my class upgrades my own inert multigun" and
// "enemy class captures it" -- NeoTFGetIFF() decides which. ntf_capture_mg
// gates the enemy case.
// ===========================================================================
void NeoTFUpgradeMG(edict_t *pPlayer, edict_t *pMultigun, char *pszClassname, char *pszNiceName){
	bool bCapture;
	char szFmt[256];
	char szMine[128];
	char szTheirs[128];
	int i;

	if(!NeoTFGetIFF(pPlayer, pMultigun->v.euser1)) return;
	bCapture = (NeoTFGetIFF(pPlayer, pMultigun->v.euser1) == 3);
	if(!(int)CVAR_GET_FLOAT("ntf_capture_mg") && bCapture) return;

	NTF_STATUSDIRTY(pMultigun->v.euser1) = 1;

	if(bCapture)
		strcpy(szFmt, "\"%s<%d><%s><%s>\" triggered \"ntf_captured_mg\" against \"%s<%d><%s><%s>\" (type \"%s\")\n");
	else
		strcpy(szFmt, "\"%s<%d><%s><%s>\" triggered \"ntf_upgraded_mg\" against \"%s<%d><%s><%s>\" (type \"%s\")\n");

	UTIL_LogPrintf(szFmt,
		STRING(pPlayer->v.netname), GETPLAYERUSERID(pPlayer),
		NTF_GetPlayerAuthId(pPlayer), NeoTFGetTeamName(pPlayer->v.team),
		STRING(pMultigun->v.euser1->v.netname), GETPLAYERUSERID(pMultigun->v.euser1),
		NTF_GetPlayerAuthId(pMultigun->v.euser1), NeoTFGetTeamName(pMultigun->v.euser1->v.team),
		pszClassname);

	if(bCapture)
	{
		// Tell the whole server about a capture.
		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			edict_t *pPlr = INDEXENT(i);
			if(pPlr && pPlr->v.netname)
			{
				szFmt[0] = 0;
				sprintf(szFmt, "%s CAPTURED %s's MultiGun!\n",
					STRING(pPlayer->v.netname),
					STRING(pMultigun->v.euser1->v.netname));
				ClientPrint(pPlr, HUD_PRINTNOTIFY, szFmt);
			}
		}
	}

	pMultigun->v.classname = MAKE_STRING(pszClassname);
	pMultigun->v.fuser1 = gpGlobals->time;
	EMIT_SOUND_DYN2(pMultigun, CHAN_ITEM, "weapons/building.wav", 1.0, 0.8, 0, PITCH_NORM);
	pMultigun->v.nextthink = gpGlobals->time;
	pMultigun->v.renderamt = 255;
	pMultigun->v.rendermode = kRenderNormal;
	pMultigun->v.renderfx = kRenderFxNone;

	if(FStrEq(pszClassname, "ntf_teslacoil"))
	{
		pMultigun->v.fuser2 = 0;
		if(Features & FEAT_CUSTOMMODELS)
		{
			SET_MODEL(pMultigun, "models/neotf/neo_tesla.mdl");
			UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 64));
		}
	}
	else if(FStrEq(pszClassname, "ntf_displacer"))
	{
		pMultigun->v.fuser2 = 0;
		UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 64));
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_DISPLACER);
	}
	else if(FStrEq(pszClassname, "ntf_flamegun"))
	{
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_FLAMEGUN);
	}
	else if(FStrEq(pszClassname, "ntf_crowbar"))
	{
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_CROWBAR);
	}
	else if(FStrEq(pszClassname, "ntf_lrlauncher"))
	{
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_LRLAUNCH);
	}
	else if(FStrEq(pszClassname, "ntf_grenlauncher"))
	{
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_GRENLAUNCH);
	}
	else if(FStrEq(pszClassname, "ntf_biocannon"))
	{
		if(FNullEnt(pMultigun->v.euser3)) NeoTFMGModelAddon(pMultigun, MGTYPE_BIOCANNON);
	}
	else if(FStrEq(pszClassname, "ntf_rocklauncher"))
	{
		pMultigun->v.iuser1 = 0;
		if(Features & FEAT_CUSTOMMODELS)
		{
			SET_MODEL(pMultigun, "models/neotf/neo_rocklaunch.mdl");
			pMultigun->v.skin = 1;
			NTF_SetController(pMultigun, 1, 0);
			UTIL_SetSize(VARS(pMultigun), Vector(-16, -16, 0), Vector(16, 16, 32));
		}
	}

	if(bCapture)
	{
		sprintf(szMine, "> You CAPTURED the enemy's multigun and made it a %s!\n", pszNiceName);
		sprintf(szTheirs, "> Your inert multigun was CAPTURED by the enemy!\n");
	}
	else
	{
		sprintf(szMine, "> You upgraded the multigun to a %s.\n", pszNiceName);
		sprintf(szTheirs, "> Your multigun was upgraded to a %s.\n", pszNiceName);
	}
	ClientPrint(pPlayer, HUD_PRINTTALK, szMine);
	ClientPrint(pMultigun->v.euser1, HUD_PRINTTALK, szTheirs);

	if(bCapture)
	{
		pMultigun->v.euser2 = pMultigun->v.euser1;      // remember the original owner
		pMultigun->v.euser1 = pPlayer;
		pMultigun->v.team = pPlayer->v.team;
		NeoTFSetEntKeyValue(pMultigun, "team_no", UTIL_dtos1(pPlayer->v.team));
		pMultigun->v.colormap = NTF_GetTeamColormap(pPlayer->v.team);
		pMultigun->v.iuser2 = pPlayer->v.playerclass;   // now locked to the capturer's class
		pMultigun->v.nextthink = gpGlobals->time + 0.5;
		if((Features & FEAT_UNDISGUISE) && UTIL_IsDisguisedSpy(pPlayer, -1))
			NeoTFUndisguiseSpy(pPlayer);
	}
	else
	{
		pMultigun->v.iuser2 = 0;
	}
}

// ===========================================================================
// NeoTFMGModelAddon @ 000d805c
//
// Spawns the little "ntf_multigun_addon" prop that rides on an upgraded
// multigun: the gauss barrel on a displacer, the spinning skull on a
// biocannon, and the invisible effect emitters for flamegun/crowbar/grenlaunch.
// ===========================================================================
void NeoTFMGModelAddon(edict_t *pMultigun, int iType)
{
	edict_t *pAddon;
	bool bInvisible = false;
	float flXOfs = 0.0;
	float flZOfs = 36.0;

	pAddon = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pAddon);

	if(iType == MGTYPE_DISPLACER)
	{
		flXOfs = -6.0;
		flZOfs = 24.0;
		SET_MODEL(pAddon, "models/w_gauss.mdl");
	}
	else if(iType == MGTYPE_FLAMEGUN || iType == MGTYPE_CROWBAR)
	{
		bInvisible = true;
	}
	else if(iType == MGTYPE_LRLAUNCH)
	{
		flXOfs = 0.0;
		flZOfs = 56.0;
		bInvisible = true;
	}
	else if(iType == MGTYPE_GRENLAUNCH)
	{
		bInvisible = true;
	}
	else if(iType == MGTYPE_BIOCANNON)
	{
		SET_MODEL(pAddon, "models/hgibs.mdl");
		pAddon->v.renderamt = 155;
		pAddon->v.rendermode = kRenderTransColor;
		flXOfs = 0.0;
		flZOfs = 56.0;
	}
	else
	{
		SET_MODEL(pAddon, "models/nail.mdl");
	}

	pAddon->v.origin = pMultigun->v.origin + Vector(flXOfs, 0, flZOfs);
	pAddon->v.owner = NULL;
	pAddon->v.solid = SOLID_NOT;
	pAddon->v.angles = Vector(-90, 0, 0);
	pAddon->v.velocity = Vector(0, 0, 0);
	pAddon->v.movetype = MOVETYPE_NOCLIP;
	pMultigun->v.euser3 = pAddon;
	pAddon->v.euser1 = pMultigun;
	pAddon->v.fuser1 = gpGlobals->time;
	pAddon->v.fuser2 = gpGlobals->time;
	pAddon->v.vuser1 = pAddon->v.origin;
	pAddon->v.iuser1 = 0;
	pAddon->v.iuser2 = 0;
	pAddon->v.iuser3 = iType;
	pAddon->v.vuser2 = pMultigun->v.origin;
	pAddon->v.vuser3 = Vector(flXOfs, 0, flZOfs);
	pAddon->v.takedamage = DAMAGE_NO;
	pAddon->v.health = NTF_MG_BASEHEALTH;
	pAddon->v.team = pMultigun->v.team;
	pAddon->v.classname = MAKE_STRING("ntf_multigun_addon");
	pAddon->v.nextthink = gpGlobals->time;

	if(bInvisible)
	{
		pAddon->v.renderamt = 0;
		pAddon->v.rendermode = kRenderTransColor;
		pAddon->v.renderfx = kRenderFxNone;
	}
}

// ===========================================================================
// NeoTFMGModelAddonThink @ 000d8394
//
// Hex-Rays gave this a __usercall prototype with a spurious edi argument; the
// real signature is (edict_t *pEntity) and the edi value is just a local
// holding a model index.
// ===========================================================================
bool NeoTFMGModelAddonThink(edict_t *pEntity)
{
	edict_t *pMG = pEntity->v.euser1;
	Vector vecWant;
	int iSpr;

	// vuser2 tracks where the multigun was last frame.
	if((pMG->v.origin - pEntity->v.vuser2).Length() > 1.0)
		pEntity->v.vuser2 = pMG->v.origin;

	if(FNullEnt(pEntity->v.euser1)
		|| pEntity->v.euser1->free
		|| pEntity->v.health <= NTF_MG_ADDONHEALTH
		|| pMG->v.health <= NTF_MG_DEADHEALTH)
	{
		NeoTFKillTrail(pEntity);
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if(pEntity->v.iuser3 == MGTYPE_DISPLACER)
	{
		// The gauss barrel simply mirrors the multigun's render state.
		pEntity->v.renderamt = pMG->v.renderamt;
		pEntity->v.rendermode = pMG->v.rendermode;
		pEntity->v.renderfx = pMG->v.renderfx;
		pEntity->v.rendercolor = pMG->v.rendercolor;
		vecWant = pMG->v.origin + pEntity->v.vuser3;
		if((pEntity->v.origin - vecWant).Length() > 1.0)
			UTIL_SetOrigin(VARS(pEntity), vecWant);
	}
	else if(pEntity->v.iuser3 == MGTYPE_FLAMEGUN)
	{
		pEntity->v.origin.x = pMG->v.origin.x + RANDOM_LONG(-12, 12);
		pEntity->v.origin.y = pMG->v.origin.y + RANDOM_LONG(-12, 12);
		pEntity->v.origin.z = pMG->v.origin.z + 40;
		if(pEntity->v.fuser2 < gpGlobals->time)
		{
			// (sic) 1.9 really does call PRECACHE_MODEL from a think.
			iSpr = PRECACHE_MODEL("sprites/fthrow.spr");
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_EXPLOSION);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_SHORT(iSpr);
				WRITE_BYTE(RANDOM_LONG(4, 8));
				WRITE_BYTE(20);
				WRITE_BYTE(15);
			MESSAGE_END();
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/flmfire2.wav", 1.0, 0.8, 0, PITCH_NORM);
			pEntity->v.fuser2 = gpGlobals->time + 3.0;
		}
	}
	else if(pEntity->v.iuser3 == MGTYPE_CROWBAR)
	{
		if(pEntity->v.fuser2 < gpGlobals->time)
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_MODEL);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 24);
				WRITE_COORD(RANDOM_LONG(-400, 400));
				WRITE_COORD(RANDOM_LONG(-400, 400));
				WRITE_COORD(RANDOM_LONG(10, 400));
				WRITE_ANGLE(RANDOM_LONG(-120, 120));
				WRITE_SHORT(precached_models[PMDL_WCROWBAR]);
				WRITE_BYTE(1);          // bounce sound: metal
				WRITE_BYTE(60);         // life
			MESSAGE_END();
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/cbar_miss1.wav", 1.0, 0.8, 0, PITCH_NORM);
			pEntity->v.fuser2 = gpGlobals->time + 3.0;
		}
	}
	else if(pEntity->v.iuser3 == MGTYPE_LRLAUNCH)
	{
		int iYaw;
		pEntity->v.angles.x = 0;
		pEntity->v.angles.z = 0;
		iYaw = (int)pEntity->v.angles.y + 10;
		if(iYaw > 360) iYaw = (int)pEntity->v.angles.y - 350;
		pEntity->v.angles.y = (float)iYaw;

		// fuser2 is pushed to time+5 by NeoTFLRLaunchThink when it fires, so
		// the idle helix is only shown between shots.
		if(pEntity->v.fuser2 < gpGlobals->time)
		{
			if(!UTIL_FindEntityByOwner(pEntity, 1, "ntf_trail"))
				NeoTFAddDHelixTrailToEntity(pEntity,
					Vector(127, 64, 0), Vector(127, 64, 0), Vector(127, 64, 0), 16, FALSE, 2.0);
			pEntity->v.fuser2 = gpGlobals->time + 0.1;
		}
		else
		{
			NeoTFKillTrail(pEntity);
		}

		vecWant = pEntity->v.euser1->v.origin + pEntity->v.vuser3;
		if((pEntity->v.origin - vecWant).Length() > 1.0)
			UTIL_SetOrigin(VARS(pEntity), vecWant);
	}
	else if(pEntity->v.iuser3 == MGTYPE_GRENLAUNCH)
	{
		Vector vecDir;
		int iCount;
		int iModel = 0;
		bool bSquawk;

		pEntity->v.origin.x = pMG->v.origin.x + RANDOM_LONG(-12, 12);
		pEntity->v.origin.y = pMG->v.origin.y + RANDOM_LONG(-12, 12);
		pEntity->v.origin.z = pMG->v.origin.z + 40;
		vecDir = (pEntity->v.origin - pMG->v.origin).Normalize() * 250;

		if(pEntity->v.fuser2 < gpGlobals->time)
		{
			iCount = RANDOM_LONG(1, 3);
			bSquawk = false;
			switch(RANDOM_LONG(0, 3))
			{
			case 0: iModel = PRECACHE_MODEL("models/pipebomb.mdl"); break;
			case 1: iModel = PRECACHE_MODEL("models/bomblet.mdl"); break;
			case 2: iModel = PRECACHE_MODEL("models/w_grenade.mdl"); break;
			case 3:
				if(Features2 & FEAT2_SNARKS)
				{
					iModel = PRECACHE_MODEL("models/w_squeak.mdl");
					iCount = 4;
					bSquawk = true;
				}
				else
				{
					iModel = PRECACHE_MODEL("models/mirv_grenade.mdl");
				}
				break;
			}

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(108);        // TE_BREAKMODEL
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(8); WRITE_COORD(8); WRITE_COORD(8);
				WRITE_COORD(vecDir.x); WRITE_COORD(vecDir.y); WRITE_COORD(vecDir.z);
				WRITE_BYTE(10);         // randomization
				WRITE_SHORT(iModel);
				WRITE_BYTE(iCount);
				WRITE_BYTE(20);         // life
				WRITE_BYTE(0);          // flags
			MESSAGE_END();

			if(bSquawk)
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "squeek/sqk_deploy1.wav", 1.0, 0.8, 0, PITCH_NORM);
			else if(RANDOM_LONG(0, 1))
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/glauncher2.wav", 1.0, 0.8, 0, PITCH_NORM);
			else
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/glauncher.wav", 1.0, 0.8, 0, PITCH_NORM);

			pEntity->v.fuser2 = gpGlobals->time + 5.0;
		}
	}
	else if(pEntity->v.iuser3 == MGTYPE_BIOCANNON)
	{
		int iYaw;
		int iBob;
		bool bMoved;

		iYaw = (int)pEntity->v.angles.y + 10;
		if(iYaw > 360) iYaw = (int)pEntity->v.angles.y - 350;
		pEntity->v.angles.y = (float)iYaw;

		// iuser2 counts 0..23 to bob the skull up then down, resetting at 24.
		iBob = pEntity->v.iuser2;
		if(iBob > 11)
		{
			if((unsigned int)(iBob - 12) > 11)
			{
				if(iBob == 24)
				{
					pEntity->v.iuser2 = 0;
					pEntity->v.origin = pEntity->v.vuser2 + pEntity->v.vuser3;
				}
			}
			else
			{
				pEntity->v.origin.z -= 1;
				pEntity->v.iuser2 = iBob + 1;
			}
		}
		else
		{
			pEntity->v.origin.z += 1;
			pEntity->v.iuser2 = iBob + 1;
		}

		bMoved = false;
		if(pMG->v.origin.x != pEntity->v.origin.x)
		{
			pEntity->v.origin.x = pMG->v.origin.x;
			bMoved = true;
		}
		if(pMG->v.origin.y != pEntity->v.origin.y)
		{
			pEntity->v.origin.y = pMG->v.origin.y;
			UTIL_SetOrigin(VARS(pEntity), pEntity->v.origin);
		}
		else if(bMoved)
		{
			UTIL_SetOrigin(VARS(pEntity), pEntity->v.origin);
		}

		// fuser2 is pushed forward by NeoTFBioCannonThink when a skull is
		// launched: hide the model while it is "in flight".
		if(pEntity->v.fuser2 >= gpGlobals->time)
		{
			pEntity->v.renderamt = 0;
			pEntity->v.rendermode = kRenderTransColor;
			pEntity->v.renderfx = kRenderFxNone;
		}
		else
		{
			if(pEntity->v.renderamt != 155) pEntity->v.renderamt = 155;
			if(pEntity->v.renderfx) pEntity->v.renderfx = kRenderFxNone;
			pEntity->v.fuser2 = gpGlobals->time + 0.1;
		}
	}

	pEntity->v.nextthink = gpGlobals->time + 0.1;
	return 1;
}

// ===========================================================================
// NeoTFFlamegunThink @ 000d2358
// ===========================================================================
bool NeoTFFlamegunThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecDir;
	CBaseEntity *pCEnemy;
	edict_t *pBurst;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 1024, -1, TRUE);
		if(pCEnemy)
		{
			if(!FNullEnt(pEntity->v.euser3))
				pEntity->v.euser3->v.fuser2 = gpGlobals->time + 3.0;

			pBurst = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBurst);
			pBurst->v.classname = MAKE_STRING("ntf_flamegun_burst");
			pBurst->v.movetype = MOVETYPE_FLY;
			SET_MODEL(pBurst, "models/bomblet.mdl");

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pBurst->v.origin = vecSrc + vecDir * 32;
			pBurst->v.owner = pEntity;
			pBurst->v.euser1 = pEntity->v.euser1;
			pBurst->v.team = pEntity->v.team;
			pBurst->v.dmg = 75;
			pBurst->v.gravity = 0.1;

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pBurst->v.velocity = vecDir * 1936;
			pBurst->v.angles = UTIL_VecToAngles(pBurst->v.velocity);
			pBurst->v.effects &= EF_LIGHT;      // (sic) 1.9 masks rather than clears
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/flmfire2.wav", 1.0, 0.8, 0, PITCH_NORM);
			NEOFLAG(pBurst, 1);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pBurst));
				WRITE_SHORT(precached_models[PMDL_XSPARK4]);
				WRITE_BYTE(20);         // life
				WRITE_BYTE(10);         // width
				WRITE_BYTE(255); WRITE_BYTE(190); WRITE_BYTE(0);
				WRITE_BYTE(192);
			MESSAGE_END();

			if(pEntity->v.fuser2 < gpGlobals->time)
			{
				// (sic) MSG_PAS with a NULL origin, exactly as the binary does.
				MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, NULL, (edict_t *)NULL);
					WRITE_BYTE(TE_SPRITE);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z + 32);
					WRITE_SHORT(precached_models[PMDL_GWAVE1]);
					WRITE_BYTE(20);
					WRITE_BYTE(100);
				MESSAGE_END();
				pEntity->v.fuser2 = gpGlobals->time + 2.0;
			}
		}
		pEntity->v.fuser1 = gpGlobals->time + 0.3;
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFTeslaCoilThink @ 000d2954
//
// Charges over 1.5s (fuser2), glowing brighter as it goes, then discharges a
// triple lightning bolt plus a 200 damage blast at the target.
// ===========================================================================
bool NeoTFTeslaCoilThink(edict_t *pEntity)
{
	Vector vecSrc;
	CBaseEntity *pCEnemy;
	edict_t *pStrike;
	float flCharge;
	int i;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 768, -1, TRUE);

		if(!pCEnemy)
		{
			// Nothing in range: bleed the charge back off.
			flCharge = pEntity->v.fuser2;
			if(flCharge > 0)
			{
				pEntity->v.renderamt = 128;
				pEntity->v.renderfx = kRenderFxGlowShell;
				pEntity->v.rendercolor.x = flCharge * 128.0 / 1.5;
				pEntity->v.rendercolor.y = flCharge * 128.0 / 1.5;
				pEntity->v.rendercolor.z = flCharge * 255.0 / 1.5;
				pEntity->v.fuser2 = flCharge - 0.025;
			}
			else
			{
				pEntity->v.renderfx = kRenderFxNone;
			}
		}
		else if(pEntity->v.fuser2 < 1.5)
		{
			// Still charging.
			if(pEntity->v.fuser2 < 0.025)
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "ambience/particle_suck1.wav", 1.0, 0.8, 0, PITCH_NORM);
			flCharge = pEntity->v.fuser2;
			pEntity->v.renderamt = 128;
			pEntity->v.renderfx = kRenderFxGlowShell;
			pEntity->v.rendercolor.x = flCharge * 128.0 / 1.5;
			pEntity->v.rendercolor.y = flCharge * 128.0 / 1.5;
			pEntity->v.rendercolor.z = flCharge * 255.0 / 1.5;
			pEntity->v.fuser2 = flCharge + 0.1;
		}
		else
		{
			// Discharge.
			if(RANDOM_LONG(0, 5) <= 1)
			{
				if(RANDOM_LONG(0, 1) == 1)
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart10.wav", 1.0, 0.8, 0, PITCH_NORM);
				else
					EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart9.wav", 1.0, 0.8, 0, PITCH_NORM);
			}
			else
			{
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart11.wav", 1.0, 0.8, 0, PITCH_NORM);
			}

			pEntity->v.fuser2 = 0;
			pEntity->v.fuser1 = gpGlobals->time + 4.0;
			pEntity->v.renderfx = kRenderFxNone;

			// Three nested lightning bolts, increasing noise, cooling colour.
			for(i = 0; i < 3; i++)
			{
				static const int iNoise[3] = { 20, 30, 40 };
				static const int iRed[3]   = { 64, 64, 96 };
				static const int iGrn[3]   = { 128, 96, 64 };
				static const int iBlu[3]   = { 128, 96, 64 };

				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(0);                          // TE_BEAMPOINTS
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z + 48);
					WRITE_COORD(pCEnemy->pev->origin.x);
					WRITE_COORD(pCEnemy->pev->origin.y);
					WRITE_COORD(pCEnemy->pev->origin.z + 32);
					WRITE_SHORT(precached_models[PMDL_LGTNING]);
					WRITE_BYTE(1);                          // start frame
					WRITE_BYTE(10);                         // framerate
					WRITE_BYTE(5);                          // life
					WRITE_BYTE(iNoise[i]);                  // width
					WRITE_BYTE(64);                         // noise
					WRITE_BYTE(iRed[i]); WRITE_BYTE(iGrn[i]); WRITE_BYTE(iBlu[i]);
					WRITE_BYTE(255);                        // brightness
					WRITE_BYTE(100);                        // speed
				MESSAGE_END();
			}

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_DLIGHT);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 48);
				WRITE_BYTE(50);                             // radius
				WRITE_BYTE(64); WRITE_BYTE(64); WRITE_BYTE(255);
				WRITE_BYTE(5);                              // life
				WRITE_BYTE(1);                              // decay
			MESSAGE_END();

			pStrike = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pStrike);
			pStrike->v.origin = pCEnemy->pev->origin + Vector(0, 0, 32);
			pStrike->v.dmg = 200;
			pStrike->v.owner = pEntity->v.euser1;
			pStrike->v.team = pEntity->v.team;
			pStrike->v.classname = MAKE_STRING("ntf_teslacoil_strike");
			pStrike->v.effects |= EF_NODRAW;
			pStrike->v.nextthink = gpGlobals->time;
		}
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFCrowbarMGThink @ 000d16a0
//
// Throws a spinning crowbar at the nearest enemy twice a second.
// ===========================================================================
bool NeoTFCrowbarMGThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecDir;
	Vector vecAngles;
	CBaseEntity *pCEnemy;
	edict_t *pBar;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 1024, -1, TRUE);
		if(pCEnemy)
		{
			if(!FNullEnt(pEntity->v.euser3))
				pEntity->v.euser3->v.fuser2 = gpGlobals->time + 3.0;

			pBar = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBar);
			pBar->v.classname = MAKE_STRING("ntf_crowbar_shooter");
			pBar->v.movetype = MOVETYPE_FLY;
			SET_MODEL(pBar, "models/w_crowbar.mdl");

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pBar->v.origin = vecSrc + vecDir * 32;
			pBar->v.owner = pEntity;
			pBar->v.team = pEntity->v.team;
			pBar->v.euser1 = pEntity->v.euser1;
			pBar->v.dmg = 100;

			// Aim at the middle of the target, then pitch the model down 90.
			vecAngles = UTIL_VecToAngles(
				(pCEnemy->pev->origin + pCEnemy->pev->velocity * 0.5 - vecSrc).Normalize());
			pBar->v.angles = Vector(vecAngles.x - 90, vecAngles.y, vecAngles.z);
			UTIL_MakeVectors(pBar->v.angles);
			pBar->v.gravity = 0.1;

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pBar->v.velocity = vecDir * 2000;
			pBar->v.effects &= EF_LIGHT;        // (sic)
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/cbar_miss1.wav", 1.0, 0.8, 0, PITCH_NORM);
			NEOFLAG(pBar, 1);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pBar));
				WRITE_SHORT(precached_models[PMDL_FLARE6]);
				WRITE_BYTE(20);
				WRITE_BYTE(12);
				WRITE_BYTE(128); WRITE_BYTE(128); WRITE_BYTE(255);
				WRITE_BYTE(192);
			MESSAGE_END();

			if(pEntity->v.fuser2 < gpGlobals->time)
			{
				MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
					WRITE_BYTE(TE_EXPLOSION);
					WRITE_COORD(pEntity->v.origin.x);
					WRITE_COORD(pEntity->v.origin.y);
					WRITE_COORD(pEntity->v.origin.z + 48);
					WRITE_SHORT(precached_models[PMDL_FLARE6]);
					WRITE_BYTE(20);
					WRITE_BYTE(15);
					WRITE_BYTE(14);
				MESSAGE_END();
				pEntity->v.fuser2 = gpGlobals->time + 2.0;
			}
		}
		pEntity->v.fuser1 = gpGlobals->time + 0.5;
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFCrowbarTouch @ 000d1cf0
//
// The thrown crowbar hitting something. Called from NeoTFDispatchTouch when
// an "ntf_crowbar_shooter" touches anything that is not the crowbar MG itself.
// ===========================================================================
void NeoTFCrowbarTouch(edict_t *pEntity, edict_t *pOther)
{
	int OwnerIdx;
	int iff;
	bool bExplode = false;
	edict_t *pBomb;
	float flDamage;
	Vector vecDir;
	float flPush;

	OwnerIdx = ENTINDEX(pEntity->v.euser1);
	iff = NeoTFGetIFF(pEntity->v.euser1, pOther);

	if(pOther->v.takedamage == 0)
	{
		// Solid world geometry: stick the crowbar in it and clang.
		if(FStrEq(STRING(pOther->v.classname), "worldspawn"))
		{
			DROP_TO_FLOOR(pEntity);
			pEntity->v.renderamt = 0;
			pEntity->v.rendermode = kRenderTransColor;
			pEntity->v.renderfx = kRenderFxNone;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_MODEL);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z);
				WRITE_COORD(0); WRITE_COORD(0); WRITE_COORD(0);
				WRITE_ANGLE(RANDOM_LONG(-120, 120));
				WRITE_SHORT(precached_models[PMDL_WCROWBAR]);
				WRITE_BYTE(0);
				WRITE_BYTE(20);
			MESSAGE_END();

			switch(RANDOM_LONG(0, 5))
			{
			case 0: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "weapons/cbar_hit2.wav"); break;
			case 1: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "tentacle/te_strike1.wav"); break;
			case 2: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "tentacle/te_strike2.wav"); break;
			case 3: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "debris/metal2.wav"); break;
			case 4: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "debris/metal4.wav"); break;
			case 5: UTIL_SpeakSound(pEntity->v.origin, 320, 32, "debris/metal5.wav"); break;
			default: break;
			}
		}
	}
	else if(NeoTFIsPlayer(pOther))
	{
		if(!IsAlive(pOther)) return;
		if(iff == 1 && ENTINDEX(pOther) != OwnerIdx) return;    // own team, not the owner
		if(iff == 2) return;                                    // allied team

		// INFERRED: Hex-Rays reuses one x87 temp for both pOther->v.takedamage
		// and the value NeoTFGetPlayerDamage() leaves in st0. The only reading
		// that makes sense is that GetPlayerDamage returns the damage actually
		// dealt and the caller applies it; <= -1 means "no damage possible".
		flDamage = (float)NeoTFGetPlayerDamage(pOther, 100.0, FALSE, TRUE, TRUE);
		if(flDamage > -1.0)
		{
			if((int)flDamage >= 0)
			{
				pOther->v.health -= (int)flDamage;
				MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, ntfMsgIdDamage, NULL, pOther);
					WRITE_BYTE((int)pOther->v.armorvalue);
					WRITE_BYTE((int)pOther->v.health);
					WRITE_LONG(0);
					WRITE_COORD(pOther->v.origin.x);
					WRITE_COORD(pOther->v.origin.y);
					WRITE_COORD(pOther->v.origin.z);
				MESSAGE_END();
			}
		}
		else
		{
			bExplode = true;
		}

		// Knockback, scaled so that small targets get flung further.
		vecDir = (pOther->v.origin - (pEntity->v.absmin + pEntity->v.absmax) * 0.5).Normalize();
		flPush = 73728.0 / (pOther->v.size.x * pOther->v.size.y * pOther->v.size.z) * 100.0 * 5.0;
		if(flPush > 2000.0) flPush = 2000.0;
		pOther->v.velocity = pOther->v.velocity + vecDir * flPush;
	}
	else
	{
		bExplode = true;
	}

	if(bExplode)
	{
		pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
		m_DispatchSpawn(pBomb);
		if(pOther->v.takedamage != 0) m_DispatchTouch(pBomb, pOther);
		pBomb->v.dmg = 100;
		pBomb->v.origin = pOther->v.origin;
		pBomb->v.velocity = Vector(0, 0, 0);
		pBomb->v.owner = pEntity->v.euser1;
		pBomb->v.effects |= EF_NODRAW;
		pBomb->v.nextthink = gpGlobals->time;
		pBomb->v.classname = MAKE_STRING("ntf_crowbar_shooter");
	}

	pEntity->v.velocity = Vector(0, 0, 0);
	pEntity->v.owner = pEntity->v.owner->v.euser1;
	pEntity->v.flags |= FL_KILLME;
}

// ===========================================================================
// NeoTFGrenLaunchThink @ 000d31e4
//
// Lobs an "ntf_gl_grenade" at the nearest enemy every 2s. The arc is chosen
// by scaling sv_gravity with a multiplier picked from the horizontal range.
// ===========================================================================
bool NeoTFGrenLaunchThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecAimOfs;
	Vector vecAim;
	Vector vecDir;
	CBaseEntity *pCEnemy;
	edict_t *pGren;
	float flGrav;
	float flMult;
	float flFlat;
	float flVert;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 1536, -1, TRUE);
		if(pCEnemy)
		{
			if(!FNullEnt(pEntity->v.euser3))
				pEntity->v.euser3->v.fuser2 = gpGlobals->time + 5.0;

			flGrav = CVAR_GET_FLOAT("sv_gravity") / 800.0;
			if(flGrav <= 0) flGrav = 0.01;

			// Ducking targets are aimed lower.
			vecAimOfs = Vector(0, 0, 40);
			if(pCEnemy->pev->flags & FL_DUCKING) vecAimOfs = Vector(0, 0, 24);

			flFlat = sqrt((pCEnemy->pev->origin.x - pEntity->v.origin.x)
			            * (pCEnemy->pev->origin.x - pEntity->v.origin.x)
			            + (pCEnemy->pev->origin.y - pEntity->v.origin.y)
			            * (pCEnemy->pev->origin.y - pEntity->v.origin.y));
			flVert = pCEnemy->pev->origin.z - (pEntity->v.origin.z + 48);

			vecAim = pCEnemy->pev->origin + pCEnemy->pev->size * 0.5 + vecAimOfs;
			vecDir = (vecAim - vecSrc).Normalize();

			// Reconstructed from the nest of x87 compares at 000d31e4+0xd0:
			// a monotonic ladder, flatter arcs for longer shots.
			if(flFlat > 1024)      flMult = 0.2;
			else if(flFlat > 768)  flMult = 0.4;
			else if(flFlat > 384)  flMult = 0.5;
			else if(flFlat > 192)  flMult = 2.0;
			else
			{
				int dz = (int)flVert;
				if(dz < 0) dz = -dz;
				if(dz > 127) flMult = (flVert > 0) ? 1.0 : 4.0;
				else         flMult = 5.0;
			}

			pGren = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pGren);
			pGren->v.classname = MAKE_STRING("ntf_gl_grenade");
			SET_MODEL(pGren, "models/mirv_grenade.mdl");
			pGren->v.movetype = MOVETYPE_BOUNCE;
			pGren->v.origin = vecSrc;
			pGren->v.owner = pEntity;
			pGren->v.euser1 = pEntity->v.euser1;
			pGren->v.dmg = 100;
			pGren->v.team = pEntity->v.team;
			pGren->v.iuser2 = 0;
			pGren->v.gravity = flMult * flGrav;
			pGren->v.velocity = vecDir * 1500 + pEntity->v.velocity;
			pGren->v.angles = UTIL_VecToAngles(pGren->v.velocity);
			pGren->v.angles.x = 0;
			pGren->v.angles.z = 0;
			UTIL_MakeVectors(pGren->v.angles);
			pGren->v.avelocity = Vector(0, 0, 0);
			NEOFLAG(pGren, 1);

			if(RANDOM_LONG(0, 1))
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/glauncher2.wav", 1.0, 0.8, 0, PITCH_NORM);
			else
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/glauncher.wav", 1.0, 0.8, 0, PITCH_NORM);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pGren));
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(10);
				WRITE_BYTE(5);
				WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255);
				WRITE_BYTE(64);
			MESSAGE_END();

			pEntity->v.fuser1 = gpGlobals->time + 2.0;
		}
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFGrenlaunchBombs @ 000d3908
//
// The MIRV split: an "ntf_gl_grenade" from a grenade launcher throws two
// bomblets forward along its flight path when it lands.
// ===========================================================================
void NeoTFGrenlaunchBombs(edict_t *pEntity)
{
	float flSpeed;
	Vector vecDir;
	Vector vecBase;
	Vector vecRand;
	edict_t *pB1;
	edict_t *pB2;

	flSpeed = pEntity->v.velocity.Length();
	if(flSpeed > 1000) flSpeed = 1000;

	vecDir = (pEntity->v.origin - pEntity->v.owner->v.origin).Normalize();
	vecBase = vecDir * flSpeed + pEntity->v.velocity;

	// ---- bomblet 1 -------------------------------------------------------
	pB1 = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	m_DispatchSpawn(pB1);
	pB1->v.classname = MAKE_STRING("ntf_gl_grenade");
	SET_MODEL(pB1, "models/bomblet.mdl");
	pB1->v.gravity = 0.5;
	pB1->v.movetype = MOVETYPE_BOUNCE;
	pB1->v.solid = SOLID_NOT;
	pB1->v.origin = pEntity->v.origin + Vector(0, 0, 8);
	UTIL_SetSize(VARS(pB1), Vector(0, 0, 0), Vector(0, 0, 0));
	pB1->v.v_angle = pEntity->v.v_angle;
	pB1->v.angles = pEntity->v.v_angle;
	UTIL_MakeVectors(pEntity->v.velocity);      // (sic) makes vectors from a velocity
	UTIL_MakeVectors(pB1->v.angles);
	vecRand = Vector(RANDOM_LONG(-128, 128), RANDOM_LONG(-128, 128), RANDOM_LONG(64, 128));
	pB1->v.velocity = vecBase + vecRand * RANDOM_LONG(0, 2);
	pB1->v.avelocity = Vector(0, 0, 0);
	pB1->v.owner = pEntity->v.euser1;
	pB1->v.euser1 = pEntity->v.euser1;
	pB1->v.team = pEntity->v.team;
	pB1->v.dmg = 100;
	pB1->v.iuser2 = 1;
	pB1->v.effects &= EF_LIGHT;                 // (sic)
	NEOFLAG(pB1, 1);
	pB1->v.nextthink = RANDOM_FLOAT(1.0, 3.0) + gpGlobals->time;

	// ---- bomblet 2 -------------------------------------------------------
	pB2 = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	m_DispatchSpawn(pB2);
	pB2->v.classname = MAKE_STRING("ntf_gl_grenade");
	SET_MODEL(pB2, "models/bomblet.mdl");
	pB2->v.gravity = 0.5;
	pB2->v.movetype = MOVETYPE_BOUNCE;
	pB2->v.solid = SOLID_NOT;
	pB2->v.origin = pEntity->v.origin + Vector(0, 0, 16);
	UTIL_SetSize(VARS(pB2), Vector(0, 0, 0), Vector(0, 0, 0));
	pB2->v.v_angle = pEntity->v.v_angle;
	pB2->v.angles = pEntity->v.v_angle;
	UTIL_MakeVectors(pEntity->v.velocity);      // (sic)
	UTIL_MakeVectors(pB2->v.angles);
	vecRand = Vector(RANDOM_LONG(-128, 128), RANDOM_LONG(-128, 128), RANDOM_LONG(64, 128));
	pB2->v.velocity = vecBase + vecRand * RANDOM_LONG(1, 5);
	pB2->v.avelocity = Vector(0, 0, 0);
	// (sic) 1.9 re-assigns team/owner/euser1 on bomblet 1 here instead of
	// bomblet 2, so bomblet 2 never gets an owner or a team.
	pB1->v.team = pEntity->v.team;
	pB1->v.owner = pEntity->v.euser1;
	pB1->v.euser1 = pEntity->v.euser1;
	pB2->v.dmg = 100;
	pB2->v.iuser2 = 1;
	pB2->v.effects &= EF_LIGHT;                 // (sic)
	NEOFLAG(pB2, 1);
	pB2->v.nextthink = RANDOM_FLOAT(1.0, 3.0) + gpGlobals->time;
}

// ===========================================================================
// NeoTFRockLaunchThink @ 000d4078
//
// Three-round burst of "ntf_rocket". With ntf_feature_custommodels the
// launcher uses neo_rocklaunch.mdl, aims with a bone controller, cycles its
// skin per shot and offsets each rocket sideways to the fired barrel.
// ===========================================================================
bool NeoTFRockLaunchThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecOfs;
	Vector vecDir;
	Vector vecAngles;
	CBaseEntity *pCEnemy;
	edict_t *pRocket;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		if(Features & FEAT_CUSTOMMODELS)
		{
			vecSrc = pEntity->v.origin + Vector(0, 0, 20);
			if(!pEntity->v.iuser1 && pEntity->v.skin == 4) pEntity->v.skin = 1;
		}
		else
		{
			vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		}

		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 1536, -1, TRUE);
		if(pCEnemy)
		{
			if(Features & FEAT_CUSTOMMODELS)
			{
				if(pEntity->v.skin <= 3) pEntity->v.skin++;

				vecAngles = UTIL_VecToAngles(pCEnemy->pev->origin - vecSrc);
				if(vecAngles.y > 360) vecAngles.y -= 360;
				if(vecAngles.y < 0)   vecAngles.y += 360;
				if(vecAngles.x < -180) vecAngles.x += 360;
				if(vecAngles.x > 180)  vecAngles.x -= 360;
				if(vecAngles.x > 60)       vecAngles.x = 60;
				else if(vecAngles.x < -15) vecAngles.x = -15;

				NTF_SetController(pEntity, 1, -vecAngles.x);
				pEntity->v.controller[0] =
					(byte)(int)((vecAngles.y - pEntity->v.angles.y) * 255.0 / 360.0);
			}

			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/sgun1.wav", 1.0, 0.8, 0, PITCH_NORM);
			pRocket = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pRocket);
			pRocket->v.classname = MAKE_STRING("ntf_rocket");
			UTIL_MakeVectors(pEntity->v.angles);

			vecDir = (pCEnemy->pev->origin + pCEnemy->pev->velocity * 0.375 - vecSrc).Normalize();

			// INFERRED: Hex-Rays renders this test as "Features << 20"; the
			// surrounding branches all test FEAT_CUSTOMMODELS (0x100000) and
			// the barrel offset only makes sense with the neo model.
			if(Features & FEAT_CUSTOMMODELS)
				vecOfs = gpGlobals->v_right * (float)(pEntity->v.iuser1 - 1) * 8.0;
			else
				vecOfs = g_vecZero;

			pRocket->v.origin = vecSrc + vecOfs + vecDir * 32;
			pRocket->v.owner = pEntity;
			pRocket->v.euser1 = pEntity->v.euser1;
			pRocket->v.dmg = 75;
			pRocket->v.team = pEntity->v.team;
			pRocket->v.velocity = vecDir * 1560;
			pRocket->v.angles = UTIL_VecToAngles(pRocket->v.velocity);
			UTIL_MakeVectors(pRocket->v.angles);
			pRocket->v.angles.z = 0;
			pRocket->v.effects &= EF_LIGHT;     // (sic)
			SET_MODEL(pRocket, "models/rpgrocket.mdl");
			pRocket->v.gravity = 0.1;
			pRocket->v.movetype = MOVETYPE_FLY;
			pRocket->v.avelocity = Vector(0, 0, 0);
			NEOFLAG(pRocket, 1);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pRocket));
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(10);
				WRITE_BYTE(2);
				WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255);
				WRITE_BYTE(128);
			MESSAGE_END();

			pEntity->v.iuser1++;
			if(pEntity->v.iuser1 > 2)
			{
				pEntity->v.iuser1 = 0;
				pEntity->v.fuser1 = gpGlobals->time + 3.0;      // reload
			}
			else
			{
				pEntity->v.fuser1 = gpGlobals->time + 0.4;      // burst
			}
		}
		else if((Features & FEAT_CUSTOMMODELS) && pEntity->v.skin != 1)
		{
			pEntity->v.skin = 1;
		}
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFLRLaunchThink @ 000d6e04
//
// Fires a laser-guided rocket ("ntf_mg_laserrocket") straight up every 5s;
// the rocket's own think steers it onto the target stashed in its euser1.
// ===========================================================================
bool NeoTFLRLaunchThink(edict_t *pEntity)
{
	Vector vecSrc;
	CBaseEntity *pCEnemy;
	edict_t *pRocket;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 4096, -1, TRUE);
		if(pCEnemy)
		{
			if(!FNullEnt(pEntity->v.euser3))
				pEntity->v.euser3->v.fuser2 = gpGlobals->time + 5.0;

			EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "weapons/sgun1.wav", 1.0, 0.8, 0, PITCH_NORM);

			pRocket = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			pRocket->v.origin = vecSrc;
			pRocket->v.owner = pEntity->v.owner;
			m_DispatchSpawn(pRocket);
			pRocket->v.angles = Vector(90, 0, 0);
			pRocket->v.velocity = pEntity->v.velocity + Vector(0, 0, 256);
			pRocket->v.team = pEntity->v.team;
			pRocket->v.euser1 = pCEnemy->pev->pContainingEntity;    // guidance target
			pRocket->v.owner = pEntity->v.euser1;
			pRocket->v.classname = MAKE_STRING("ntf_mg_laserrocket");
			SET_MODEL(pRocket, "models/rpgrocket.mdl");
			pRocket->v.movetype = MOVETYPE_BOUNCEMISSILE;
			pRocket->v.nextthink = gpGlobals->time;
			pRocket->v.effects |= EF_LIGHT;
			pRocket->v.fuser1 = gpGlobals->time + 15.0;             // self destruct
			pRocket->v.dmg = 150;
			NEOFLAG(pRocket, 1);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pRocket));
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(40);
				WRITE_BYTE(4);
				WRITE_BYTE(255); WRITE_BYTE(127); WRITE_BYTE(0);
				WRITE_BYTE(192);
			MESSAGE_END();

			pEntity->v.fuser1 = gpGlobals->time + 5.0;
		}
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFDisplacerThink @ 000d47b8
//
// Charges for 1.5s spraying random tracer beams, then latches onto the
// nearest enemy with an "ntf_displacer_zap" that shakes them apart.
// ===========================================================================
bool NeoTFDisplacerThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecRand;
	Vector vecEnd;
	TraceResult tr;
	CBaseEntity *pCEnemy;
	edict_t *pVictim;
	edict_t *pZap;
	float flCharge;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 860, -1, TRUE);

		if(!pCEnemy
			|| UTIL_FindEntityByOwner(pCEnemy->pev->pContainingEntity, 2, "ntf_displacer_zap"))
		{
			// Nothing to grab (or it is already held): bleed the charge off.
			flCharge = pEntity->v.fuser2;
			if(flCharge > 0)
			{
				pEntity->v.renderamt = 128;
				pEntity->v.renderfx = kRenderFxGlowShell;
				pEntity->v.rendercolor.x = flCharge * 128.0 / 1.5;
				pEntity->v.rendercolor.y = flCharge * 128.0 / 1.5;
				pEntity->v.rendercolor.z = flCharge * 255.0 / 1.5;
				pEntity->v.fuser2 = flCharge - 0.025;
			}
			else
			{
				pEntity->v.renderfx = kRenderFxNone;
			}
		}
		else if(pEntity->v.fuser2 < 1.5)
		{
			// Charging: spit a random tracer beam out into the world.
			vecRand = Vector(RANDOM_LONG(-5000, 5000), RANDOM_LONG(-5000, 5000), RANDOM_LONG(-5000, 5000));
			MAKE_VECTORS(vecRand);
			vecEnd = pEntity->v.origin + gpGlobals->v_forward * 8192;
			TRACE_LINE(pEntity->v.origin, vecEnd, ignore_monsters, pEntity, &tr);

			MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pEntity->v.origin);
				WRITE_BYTE(0);                          // TE_BEAMPOINTS
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 48);
				WRITE_COORD(tr.vecEndPos.x);
				WRITE_COORD(tr.vecEndPos.y);
				WRITE_COORD(tr.vecEndPos.z);
				WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
				WRITE_BYTE(0);                          // start frame
				WRITE_BYTE(0);                          // framerate
				WRITE_BYTE(RANDOM_LONG(10, 20));        // life
				WRITE_BYTE(RANDOM_LONG(16, 60));        // width
				WRITE_BYTE(RANDOM_LONG(0, 20));         // noise
				WRITE_BYTE(RANDOM_LONG(0, 255));
				WRITE_BYTE(RANDOM_LONG(0, 255));
				WRITE_BYTE(RANDOM_LONG(0, 255));
				WRITE_BYTE(255);
				WRITE_BYTE(20);
			MESSAGE_END();

			if(pEntity->v.fuser2 < 0.025)
				EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "ambience/particle_suck1.wav", 1.0, 0.8, 0, PITCH_NORM);

			flCharge = pEntity->v.fuser2;
			pEntity->v.renderamt = 128;
			pEntity->v.renderfx = kRenderFxGlowShell;
			pEntity->v.rendercolor.x = flCharge * 128.0 / 1.5;
			pEntity->v.rendercolor.y = flCharge * 128.0 / 1.5;
			pEntity->v.rendercolor.z = flCharge * 255.0 / 1.5;
			pEntity->v.fuser2 = flCharge + 0.1;
		}
		else
		{
			// Fire.
			switch(RANDOM_LONG(0, 2))
			{
			case 0: EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart9.wav",  1.0, 0.8, 0, PITCH_NORM); break;
			case 1: EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart10.wav", 1.0, 0.8, 0, PITCH_NORM); break;
			case 2: EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "debris/beamstart11.wav", 1.0, 0.8, 0, PITCH_NORM); break;
			default: break;
			}

			pVictim = pCEnemy->pev->pContainingEntity;

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(0);                          // TE_BEAMPOINTS
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 48);
				WRITE_COORD(pVictim->v.origin.x);
				WRITE_COORD(pVictim->v.origin.y);
				WRITE_COORD(pVictim->v.origin.z + 16);
				WRITE_SHORT(precached_models[PMDL_LGTNING]);
				WRITE_BYTE(1);
				WRITE_BYTE(0);
				WRITE_BYTE(5);
				WRITE_BYTE(60);
				WRITE_BYTE(96);
				WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255);
				WRITE_BYTE(255);
				WRITE_BYTE(150);
			MESSAGE_END();

			pEntity->v.fuser2 = 0;
			pEntity->v.fuser1 = gpGlobals->time + 5.0;
			pEntity->v.renderfx = kRenderFxNone;

			pZap = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
			m_DispatchSpawn(pZap);
			if(pVictim->v.flags & FL_DUCKING)
			{
				pZap->v.origin = pVictim->v.origin + Vector(0, 0, 18);
				pZap->v.vuser1 = pVictim->v.origin + Vector(0, 0, 18);
			}
			else
			{
				pZap->v.origin = pVictim->v.origin;
				pZap->v.vuser1 = pVictim->v.origin;
			}
			pZap->v.iuser1 = 0;
			pZap->v.velocity = Vector(0, 0, 0);
			pZap->v.team = pEntity->v.team;
			pZap->v.takedamage = DAMAGE_NO;
			pZap->v.health = NTF_MG_BASEHEALTH;
			pZap->v.euser1 = pEntity->v.euser1;
			pZap->v.euser2 = pVictim;
			pZap->v.movetype = MOVETYPE_NOCLIP;
			pZap->v.solid = SOLID_NOT;
			pZap->v.effects &= EF_LIGHT;        // (sic)
			pZap->v.classname = MAKE_STRING("ntf_displacer_zap");
			NEOFLAG(pZap, 21);

			EMIT_SOUND_DYN2(pVictim, CHAN_VOICE,  "player/breathe2.wav",   1.0, 0.8, 0, PITCH_NORM);
			EMIT_SOUND_DYN2(pVictim, CHAN_STREAM, "player/heartbeat1.wav", 1.0, 0.8, 0, PITCH_NORM);
			UTIL_ScreenFade(CBaseEntity::Instance(pVictim), Vector(255, 0, 0), 6, 2, 60, 0);
			pZap->v.nextthink = gpGlobals->time;

			// Grabbing something right on top of us hurts.
			if((pZap->v.origin - vecSrc).Length() < 64)
			{
				if(pEntity->v.health - 75 > NTF_MG_DEADHEALTH)
					pEntity->v.health -= 75;
				else
					pEntity->v.health = -1;
			}
		}
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFDisplacerTeleportThink @ 000d5220
//
// The "ntf_displacer_zap" that rides a grabbed player: six one second shakes
// that throw them around the capture point, then a teleport back plus a blast.
// euser1 = the displacer's owner, euser2 = the victim, vuser1 = grab point.
// ===========================================================================
bool NeoTFDisplacerTeleportThink(edict_t *pEntity)
{
	// 000d544a calls m_DispatchSpawn__FP7edict_s, the Metamod dispatch wrapper
	// (ntf_admin.cpp). ntf_multigun.h does not declare it and this file does not
	// include ntf_admin.h, so declare it here as the tree does elsewhere.
	extern void m_DispatchSpawn(edict_t *pEntity);

	edict_t *pVictim = pEntity->v.euser2;
	edict_t *pBomb;
	int zOfs = 36;
	bool bDone = false;

	if(pVictim->v.health < 1.0
		|| (pVictim->v.deadflag && !NeoTFIsFeignedSpy(pEntity->v.euser2)))
	{
		EMIT_SOUND_DYN2(pEntity->v.euser2, CHAN_STREAM, "player/heartbeat1.wav", 0, 0, SND_STOP, PITCH_NORM);
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	if(FNullEnt(pEntity->v.euser2) || pEntity->v.euser2->free) bDone = true;
	if(!bDone)
	{
		// 000d52ea: fld dword ptr flt_13F280 / fcomp health / and ah,5 / jz.
		// The slot is a 4-byte float -- read as f64 it aliases the next slot and
		// looks like a tiny fraction. Mask 0x05 with no cmp is ">=", so the jump
		// out is taken on (const >= health): the pass condition is health above
		// the constant, which is NTF_MG_ADDONHEALTH.
		if(FNullEnt(pEntity->v.euser1)
			|| pEntity->v.euser1->free
			|| pEntity->v.health <= NTF_MG_ADDONHEALTH
			|| pEntity->v.team != pEntity->v.euser1->v.team)
			bDone = true;
	}

	if(!bDone)
	{
		if(pEntity->v.iuser1 <= 5)
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(11);                 // TE_TELEPORT
				WRITE_COORD(pEntity->v.euser2->v.origin.x);
				WRITE_COORD(pEntity->v.euser2->v.origin.y);
				WRITE_COORD(pEntity->v.euser2->v.origin.z);
			MESSAGE_END();

			if(pEntity->v.euser2->v.armorvalue < 25)
				pEntity->v.euser2->v.armorvalue = 0;
			else
				pEntity->v.euser2->v.armorvalue -= 25;

			pEntity->v.iuser1++;
			pEntity->v.euser2->v.velocity = Vector(0, 0, 0);
			pEntity->v.euser2->v.origin = pEntity->v.vuser1
				+ Vector(RANDOM_LONG(-896, 896), RANDOM_LONG(-896, 896), RANDOM_LONG(-896, 896));

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(11);                 // TE_TELEPORT
				WRITE_COORD(pEntity->v.euser2->v.origin.x);
				WRITE_COORD(pEntity->v.euser2->v.origin.y);
				WRITE_COORD(pEntity->v.euser2->v.origin.z);
			MESSAGE_END();

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity->v.euser2);
				WRITE_BYTE((int)pEntity->v.euser2->v.armorvalue);
				WRITE_BYTE((int)pEntity->v.euser2->v.health);
				WRITE_LONG(DMG_SHOCK);
				WRITE_COORD(pEntity->v.euser2->v.origin.x);
				WRITE_COORD(pEntity->v.euser2->v.origin.y);
				WRITE_COORD(pEntity->v.euser2->v.origin.z);
			MESSAGE_END();
		}
		else
		{
			EMIT_SOUND_DYN2(pEntity->v.euser2, CHAN_STREAM, "player/heartbeat1.wav", 0, 0, SND_STOP, PITCH_NORM);
			pEntity->v.health = -1;
		}
		pEntity->v.nextthink = gpGlobals->time + 1.0;
		return 1;
	}

	// ---- put them back and detonate --------------------------------------
	EMIT_SOUND_DYN2(pEntity, CHAN_VOICE, "debris/beamstart9.wav", 1.0, 0.8, 0, PITCH_NORM);

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(122);                        // TE_PARTICLEBURST
		WRITE_COORD(pEntity->v.origin.x);
		WRITE_COORD(pEntity->v.origin.y);
		WRITE_COORD(pEntity->v.origin.z);
		WRITE_SHORT(107);
		WRITE_BYTE(255);
		WRITE_BYTE(10);
	MESSAGE_END();

	if(!FNullEnt(pEntity->v.euser2) && !pEntity->v.euser2->free)
		pEntity->v.euser2->v.origin = pEntity->v.vuser1;

	pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
	// 000d544a: Metamod wrapper, not DispatchSpawn.
	m_DispatchSpawn(pBomb);

	if(!FNullEnt(pEntity->v.euser1)
		&& !pEntity->v.euser1->free
		&& pEntity->v.euser1->v.team
		&& pEntity->v.euser1->v.playerclass)
		pBomb->v.owner = pEntity->v.euser1;
	else
		pBomb->v.owner = pEntity->v.euser2;

	pBomb->v.dmg = 75;
	pBomb->v.movetype = MOVETYPE_NOCLIP;
	pBomb->v.solid = SOLID_NOT;

	if(pEntity->v.euser2->v.flags & FL_DUCKING)        zOfs = 0;
	else if(NeoTFIsFeignedSpy(pEntity->v.euser2))      zOfs = -32;

	pBomb->v.origin = pEntity->v.vuser1 + Vector(0, 0, (float)zOfs);
	pBomb->v.velocity = Vector(0, 0, 0);
	pBomb->v.effects |= EF_NODRAW;
	pBomb->v.nextthink = gpGlobals->time + 0.25;
	pBomb->v.classname = MAKE_STRING("ntf_displacer_teleport");

	pEntity->v.flags |= FL_KILLME;
	return 0;
}

// ===========================================================================
// NeoTFBioCannonThink @ 000d5928
//
// Spits a team-coloured screaming skull ("ntf_biocannon_skull") twice a
// second; the skull's touch infects whoever it hits.
// ===========================================================================
bool NeoTFBioCannonThink(edict_t *pEntity)
{
	Vector vecSrc;
	Vector vecDir;
	CBaseEntity *pCEnemy;
	edict_t *pSkull;

	if(pEntity->v.fuser1 < gpGlobals->time)
	{
		vecSrc = pEntity->v.origin + Vector(0, 0, 48);
		pCEnemy = GetClosestEnemy(CBaseEntity::Instance(pEntity), vecSrc, 904, -1, TRUE);
		if(pCEnemy)
		{
			if(!FNullEnt(pEntity->v.euser3))
				pEntity->v.euser3->v.fuser2 = gpGlobals->time + 1.0;

			pSkull = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pSkull);
			pSkull->v.classname = MAKE_STRING("ntf_biocannon_skull");
			pSkull->v.movetype = MOVETYPE_FLY;
			SET_MODEL(pSkull, "models/hgibs.mdl");

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pSkull->v.origin = vecSrc + vecDir * 32;
			pSkull->v.team = pEntity->v.team;
			pSkull->v.owner = pEntity;
			pSkull->v.euser1 = pEntity->v.euser1;
			pSkull->v.dmg = 25;
			pSkull->v.gravity = 0.1;

			vecDir = (pCEnemy->pev->origin - vecSrc).Normalize();
			pSkull->v.velocity = vecDir * 1400;
			pSkull->v.angles = UTIL_VecToAngles(pSkull->v.velocity);
			UTIL_MakeVectors(pSkull->v.angles);
			pSkull->v.avelocity = Vector(0, (float)RANDOM_LONG(-90, 90), 0);
			pSkull->v.effects &= EF_LIGHT;      // (sic)
			EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "scientist/scream7.wav", 1.0, 0.8, 0, PITCH_NORM);
			NEOFLAG(pSkull, 1);

			pSkull->v.renderamt = 255;
			pSkull->v.rendermode = kRenderNormal;
			pSkull->v.renderfx = kRenderFxGlowShell;
			pSkull->v.rendercolor = NTF_MGTeamColor(pEntity->v.team);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMFOLLOW);
				WRITE_SHORT(ENTINDEX(pSkull));
				WRITE_SHORT(precached_models[PMDL_LGTNING]);
				WRITE_BYTE(20);
				WRITE_BYTE(10);
				WRITE_BYTE(128); WRITE_BYTE(0); WRITE_BYTE(128);
				WRITE_BYTE(128);
			MESSAGE_END();

			// (sic) MSG_PAS with a NULL origin, exactly as the binary does.
			MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, NULL, (edict_t *)NULL);
				WRITE_BYTE(TE_SPRITE);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 32);
				WRITE_SHORT(precached_models[PMDL_EXIT1]);
				WRITE_BYTE(15);
				WRITE_BYTE(50);
			MESSAGE_END();
		}
		pEntity->v.fuser1 = gpGlobals->time + 0.5;
	}

	NeoTFMultigunThink(pEntity);
	return 1;
}

// ===========================================================================
// NeoTFBioCannonInfect @ 000d6ae8
//
// Attaches an "ntf_biocannon_infection" to pVictim. euser1 = the biocannon's
// owner (who gets the frag), euser2 = the victim.
// ===========================================================================
void NeoTFBioCannonInfect(edict_t *pOwner, edict_t *pVictim)
{
	edict_t *pInf;

	if(!(IsAlive(pVictim) || (pVictim->v.health > 0 && NeoTFIsFeignedSpy(pVictim)))) return;
	if(NTFEntTimes[ENTINDEX(pVictim)].f[NTFT_INFECT] >= gpGlobals->time) return;

	pInf = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	DispatchSpawn(pInf);
	pInf->v.origin = pVictim->v.origin + Vector(0, 0, 40);
	pInf->v.angles = pOwner->v.v_angle;
	pInf->v.angles.x = 0;
	pInf->v.angles.z = 0;
	pInf->v.angles.y += 180;
	if(pInf->v.angles.y >= 360) pInf->v.angles.z -= 360;    // (sic, same bug as the MG)
	pInf->v.velocity = Vector(0, 0, 0);
	pInf->v.takedamage = DAMAGE_NO;
	pInf->v.health = NTF_MG_BASEHEALTH;
	pInf->v.owner = pOwner;
	pInf->v.euser1 = pOwner;
	pInf->v.euser2 = pVictim;
	pInf->v.iuser2 = 12;                    // tick counter, fires immediately
	pInf->v.movetype = MOVETYPE_NOCLIP;
	pInf->v.solid = SOLID_NOT;
	pInf->v.team = pOwner->v.team;
	pInf->v.effects &= EF_LIGHT;            // (sic)
	pInf->v.classname = MAKE_STRING("ntf_biocannon_infection");
	NEOFLAG(pInf, 21);
	pInf->v.nextthink = gpGlobals->time + 1.0;

	NeoTFExecClientCommand(pVictim, "speak fvox/_period._period._period.blood_toxins.seek_medic;");
	NeoTFAddSkullTrail(pVictim);
	NTFEntTimes[ENTINDEX(pVictim)].f[NTFT_INFECT] = 0;

	if(NTFEntTimes[ENTINDEX(pVictim)].f[NTFT_POISONICON] == 0.0)
	{
		NTFEntTimes[ENTINDEX(pVictim)].f[NTFT_POISONICON] = gpGlobals->time + 4.0;
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pVictim);
			WRITE_BYTE(1);
			WRITE_STRING("dmg_poison");
			WRITE_BYTE(255);
			WRITE_BYTE(0);
			WRITE_BYTE(255);
		MESSAGE_END();
	}
}

// ===========================================================================
// NeoTFBioCannonInfectThink @ 000d5ff0
//
// The plague: 8 damage every 13 thinks, spreading to any non-medic team mate
// inside 128 units, and a 50 damage burst when the victim finally drops.
// ===========================================================================
bool NeoTFBioCannonInfectThink(edict_t *pEntity)
{
	int zOfs = 36;
	int iBlood;
	edict_t *pVictim;
	edict_t *pBomb;
	CBaseEntity *pCNear;
	char s[128];

	// (sic) 1.9 really does call PRECACHE_MODEL from a think.
	iBlood = PRECACHE_MODEL("sprites/blood.spr");
	pVictim = pEntity->v.euser2;

	if(pVictim->v.health < 1.0
		|| (pVictim->v.deadflag && !NeoTFIsFeignedSpy(pEntity->v.euser2)))
	{
		NeoTFKillSkullTrail(pEntity->v.euser2);
		NTFEntTimes[ENTINDEX(pEntity->v.euser2)].f[NTFT_POISONICON] = 0;
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.origin = pVictim->v.origin;

	if(pEntity->v.iuser2 != 12)
	{
		pEntity->v.iuser2++;
	}
	else
	{
		if(pVictim->v.health < 9.0)
		{
			// Terminal.
			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pVictim);
				WRITE_BYTE(0);
				WRITE_STRING("dmg_poison");
				WRITE_BYTE(255); WRITE_BYTE(128); WRITE_BYTE(0);
			MESSAGE_END();

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(122);                // TE_PARTICLEBURST
				WRITE_COORD(pEntity->v.euser2->v.origin.x);
				WRITE_COORD(pEntity->v.euser2->v.origin.y);
				WRITE_COORD(pEntity->v.euser2->v.origin.z);
				WRITE_SHORT(136);
				WRITE_BYTE(255);
				WRITE_BYTE(10);
			MESSAGE_END();

			NeoTFKillSkullTrail(pEntity->v.euser2);
			NTFEntTimes[ENTINDEX(pEntity->v.euser2)].f[NTFT_POISONICON] = 0;

			pBomb = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pBomb);
			pBomb->v.dmg = 50;

			if(pEntity->v.euser2->v.flags & FL_DUCKING)     zOfs = 0;
			else if(NeoTFIsFeignedSpy(pEntity->v.euser2))  zOfs = -32;

			if(pEntity->v.euser2->v.armorvalue > 0) pEntity->v.euser2->v.armorvalue = 0;

			pBomb->v.origin = pEntity->v.euser2->v.origin + Vector(0, 0, (float)zOfs);
			pBomb->v.velocity = Vector(0, 0, 0);
			pEntity->v.euser2 = pEntity->v.euser1;      // (sic) rebinds before use below
			pBomb->v.owner = pEntity->v.euser2;
			pBomb->v.effects |= EF_NODRAW;
			pBomb->v.nextthink = gpGlobals->time;
			pBomb->v.classname = MAKE_STRING("ntf_biocannon_plague");
			pEntity->v.health = -1;
			pEntity->v.flags |= FL_KILLME;
			return 0;
		}

		pVictim->v.health -= 8;

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(115);                    // TE_BLOODSPRITE
			WRITE_COORD(pEntity->v.euser2->v.origin.x);
			WRITE_COORD(pEntity->v.euser2->v.origin.y);
			WRITE_COORD(pEntity->v.euser2->v.origin.z + 24);
			WRITE_SHORT(iBlood);
			WRITE_SHORT(iBlood);
			WRITE_BYTE(247);
			WRITE_BYTE(10);
		MESSAGE_END();

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity->v.euser2);
			WRITE_BYTE((int)pEntity->v.euser2->v.armorvalue);
			WRITE_BYTE((int)pEntity->v.euser2->v.health);
			WRITE_LONG(DMG_POISON);
			WRITE_COORD(pEntity->v.euser2->v.origin.x);
			WRITE_COORD(pEntity->v.euser2->v.origin.y);
			WRITE_COORD(pEntity->v.euser2->v.origin.z);
		MESSAGE_END();

		UTIL_EmitPlayerPainSound(pEntity->v.euser2);

		// Spread to team mates standing too close.
		if(ENTINDEX(pEntity->v.euser1) != ENTINDEX(pEntity->v.euser2)
			&& pEntity->v.euser2->v.playerclass != CLASS_MEDIC
			&& IsAlive(pEntity->v.euser2))
		{
			pCNear = NULL;
			while((pCNear = UTIL_FindEntityInSphere(pCNear, pEntity->v.origin, 128.0)) != NULL)
			{
				if(!FStrEq(STRING(pCNear->pev->classname), "player")) continue;
				if(!FVisible(pEntity->v.euser2->v.origin, pCNear->pev->pContainingEntity)) continue;
				if(NeoTFHasMgInfection(pCNear->pev->pContainingEntity)) continue;
				if(!IsAlive(pCNear->pev->pContainingEntity)) continue;
				if(pCNear->pev->deadflag) continue;
				if(ENTINDEX(pCNear->pev->pContainingEntity) == ENTINDEX(pEntity->v.euser2)) continue;
				if(pCNear->pev->playerclass == CLASS_MEDIC) continue;

				if(NTFEntTimes[ENTINDEX(pCNear->pev->pContainingEntity)].f[NTFT_INFECT] < gpGlobals->time
					&& pEntity->v.euser2->v.team == pCNear->pev->team)
				{
					NeoTFBioCannonInfect(pEntity->v.euser1, pCNear->pev->pContainingEntity);
					NeoTFLogTriggerCommand(pEntity->v.euser2, "Infected_teammate_with_Plague",
						pCNear->pev->pContainingEntity);
					ClientPrint(pEntity->v.euser2, HUD_PRINTTALK, " Idiot...You infected your team mate.\n");
					sprintf(s, "> Your idiot team mate %s has infected you\n",
						STRING(pEntity->v.euser2->v.netname));
					ClientPrint(pCNear->pev->pContainingEntity, HUD_PRINTTALK, s);
				}
			}
		}

		pEntity->v.iuser2 = 0;
	}

	UTIL_ScreenShake(pEntity->v.euser2->v.origin, 256.0, 1024.0, 0.25, 10.0);

	if(NTFEntTimes[ENTINDEX(pEntity->v.euser2)].f[NTFT_POISONICON] < gpGlobals->time)
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity->v.euser2);
			WRITE_BYTE(0);
			WRITE_STRING("dmg_poison");
			WRITE_BYTE(255); WRITE_BYTE(128); WRITE_BYTE(0);
		MESSAGE_END();
	}

	// A medic burns it out of himself.
	if(NTFEntTimes[ENTINDEX(pEntity->v.euser2)].f[NTFT_POISONICON] + 1.0 < gpGlobals->time
		&& pEntity->v.euser2->v.playerclass == CLASS_MEDIC)
		pEntity->v.health = -1;

	if(FNullEnt(pEntity->v.euser2)
		|| pEntity->v.euser2->free
		|| (pEntity->v.euser2->v.flags & FL_GODMODE)
		|| pEntity->v.euser2->v.takedamage == 0
		|| pEntity->v.euser1->free
		|| NeoTFIsInvulnerable(pEntity->v.euser2)
		|| pEntity->v.health <= NTF_MG_ADDONHEALTH
		|| pEntity->v.team != pEntity->v.euser1->v.team)
	{
		if(!FNullEnt(pEntity->v.euser2) && !pEntity->v.euser2->free)
		{
			NTFEntTimes[ENTINDEX(pEntity->v.euser2)].f[NTFT_POISONICON] = 0;
			if(IsAlive(pEntity->v.euser2))
			{
				NeoTFKillSkullTrail(pEntity->v.euser2);
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdStatusIcon, NULL, pEntity->v.euser2);
					WRITE_BYTE(0);
					WRITE_STRING("dmg_poison");
					WRITE_BYTE(255); WRITE_BYTE(128); WRITE_BYTE(0);
				MESSAGE_END();
			}
		}
		pEntity->v.flags |= FL_KILLME;
		return 0;
	}

	pEntity->v.nextthink = gpGlobals->time + 0.25;
	return 1;
}

// ===========================================================================
// NTF_EngieDismantleEnemyMG @ 000d9060
//
// An enemy engineer walking into an inert (never upgraded) multigun tears it
// down and pockets half the cells it cost.
// ===========================================================================
void NTF_EngieDismantleEnemyMG(edict_t *pMultigun, edict_t *pOther)
{
	int Cost;

	if(!NeoTFIsPlayer(pOther)) return;
	if(!IsAlive(pOther)) return;
	if(pOther->v.playerclass != CLASS_ENGINEER) return;
	if(NeoTFGetIFF(pOther, pMultigun->v.euser1) != 3) return;   // 3 == enemy

	Cost = (int)NTF_SetCvarLimits("ntf_mg_armor", 5, 200);
	NTF_AdjustPlayerCellAmmo(pOther, Cost / 2);

	UTIL_SpeakSound(VecBModelOrigin(pMultigun), 512, 32, "turret/tu_spindown");
	UTIL_ComputerGibs(VecBModelOrigin(pMultigun), 352.0, 3, 10.0);

	pMultigun->v.renderamt = 0;
	pMultigun->v.takedamage = DAMAGE_NO;
	pMultigun->v.rendermode = kRenderTransAdd;
	pMultigun->v.renderfx = kRenderFxNone;
	pMultigun->v.solid = SOLID_NOT;
	pMultigun->v.movetype = MOVETYPE_NONE;

	if(NTF_MGCOUNT(pMultigun->v.euser1) > 0)
	{
		NTF_MGCOUNT(pMultigun->v.euser1)--;
		NTF_STATUSDIRTY(pMultigun->v.euser1) = 1;
	}

	NeoTFTalkEntity(pOther, "> You dismantled this inert enemy MultiGun.\n");
	NeoTFTalkEntity(pMultigun->v.euser1, "> Your inert MultiGun was dismantled by the enemy.\n");
	NeoTFLogTriggerCommand(pOther, "Dismantled_inert_MultiGun", pMultigun->v.euser1);
	pMultigun->v.flags |= FL_KILLME;
}

// ===========================================================================
// NTF_ForceTouchMG @ 000d9260
//
// "touchmg <class>": suicide onto your own inert multigun so that a team mate
// of the given class gets credited with touching (and so upgrading) it.
// The multigun in question is the one recorded in EntInfo2[+72].
// ===========================================================================
int NTF_ForceTouchMG(edict_t *pEntity)
{
	edict_t *pMG;
	edict_t *pPlayer;
	float flClass;
	int Found;
	int i;
	bool bBad;

	if(!ComW("touchmg")) return 0;
	if(Cmd_Argc() != 2) return 0;
	if(!NeoTFIsPlayer(pEntity)) return 0;
	if(!pEntity->v.playerclass || !pEntity->v.team) return 0;

	pMG = INDEXENT(NTFEntInfo2[ENTINDEX(pEntity)].i[NTFI2_TOUCHMG]);

	bBad = false;
	if(pMG && pMG->free)                                       bBad = true;
	else if(FNullEnt(pMG))                                     bBad = true;
	else if(!FStrEq(STRING(pMG->v.classname), "ntf_multigun")) bBad = true;
	if(bBad)
	{
		pMG = NULL;
		NTFEntInfo2[ENTINDEX(pEntity)].i[NTFI2_TOUCHMG] = 0;
	}

	// BUG(1.9, fixed): none of the three "handled" tails below sets a return
	// value in the shipped binary -- 000d954d / 000d9567 / 000d957c all jump
	// straight to the bare epilogue at 000d9581 with no `mov eax, N`, so eax is
	// whatever the last callee happened to leave. Only the "not my command"
	// early-outs do `xor eax, eax`. NeoTFNoSpamTalkEntity is void (it never
	// touches eax), so Hex-Rays' `return NeoTFNoSpamTalkEntity(...)` is an
	// artefact of that missing return, not real code. Returning 1 = "handled"
	// is the obvious intent and matches every other command handler. Same class
	// of bug as UTIL_TossAngleFromSpeed / NeoTFDispatchUse / NeoTFLRLaunchBuild,
	// which are already present in pristine 1.1.
	if(!pMG)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Point at an INERT MultiGun first!\n");
		return 1;
	}

	// INFERRED: Hex-Rays loses the assignment because the clamped value comes
	// back in st0; NTF_SetInputLimits is the float twin of NTF_SetCvarLimits.
	flClass = NTF_SetInputLimits((float)atoi(Cmd_Argv(1)), 1, 8);

	Found = 0;
	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer) continue;
		if(!pPlayer->v.netname) continue;
		if(pPlayer->v.team != pEntity->v.team) continue;
		Found++;
		if(ENTINDEX(pEntity) != ENTINDEX(pPlayer)
			&& pPlayer->v.playerclass == (int)flClass
			&& IsAlive(pPlayer))
		{
			DispatchTouch(pMG, pPlayer);
			NeoTFLogTriggerCommand(pEntity, "Force_touch_inert_MultiGun", pPlayer);
			NeoTFKillThisPlayer(pEntity, 12);		// see BUG note above
			return 1;
		}
	}

	// The "nobody matched" tail is two-armed in the binary, on the team-mate
	// counter, not a repeat of the no-multigun message:
	//     000D9550  cmp [ebp+var_14], 1
	//     000D9554  jg  loc_D9570      -> "> No other Valid players of this class detected.\n"
	//                 fallthrough      -> "> You have no other players on your team.\n"
	// var_14 is Found, incremented at 000D94BF for every live team mate
	// INCLUDING the caller, so Found <= 1 means "only me on this team".
	if(Found > 1)
		NeoTFNoSpamTalkEntity(pEntity, "> No other Valid players of this class detected.\n");
	else
		NeoTFNoSpamTalkEntity(pEntity, "> You have no other players on your team.\n");
	return 1;										// see BUG note above
}

// ===========================================================================
// The multigun block of NeoTFDispatchTouch @ 000c8xxx, lines 225-386 of the
// decompiled function. Extracted verbatim into one call so that neotf.cpp only
// needs:
//     if(Features & FEAT_MULTIGUN) NTF_MultigunUpgradeTouch(pEntity, pOther);
// inside NeoTFDispatchTouch. Note that the eight MG-upgrade features have no
// FEAT_ bit in 1.9 -- the cvars are read here, at the point of use.
// ===========================================================================
void NTF_MultigunUpgradeTouch(edict_t *pEntity, edict_t *pOther)
{
	if(!(Features & FEAT_MULTIGUN)) return;

	if((int)CVAR_GET_FLOAT("ntf_feature_displacer")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_SCOUT)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_displacer", "Displacer MG");

	if((int)CVAR_GET_FLOAT("ntf_feature_crowbarmg")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_HWGUY)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_crowbar", "Crowbar MG");

	if((int)CVAR_GET_FLOAT("ntf_feature_flamegun")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_PYRO)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_flamegun", "Flamegun");

	if((int)CVAR_GET_FLOAT("ntf_feature_teslacoil")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_SPY)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_teslacoil", "Tesla Coil");

	if((int)CVAR_GET_FLOAT("ntf_feature_grenlaunch")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_DEMOMAN)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_grenlauncher", "Grenade Launcher");

	if((int)CVAR_GET_FLOAT("ntf_feature_rocklaunch")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_SOLDIER)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_rocklauncher", "Rocket Launcher");

	if((int)CVAR_GET_FLOAT("ntf_feature_lrlaunch")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_SNIPER)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_lrlauncher", "Laser-guided Rocket Launcher");

	if((int)CVAR_GET_FLOAT("ntf_feature_biocannon")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_MEDIC)
		NeoTFUpgradeMG(pOther, pEntity, "ntf_biocannon", "Bio Cannon");

	// A biocannon skull touching an enemy player infects them.
	if((int)CVAR_GET_FLOAT("ntf_feature_biocannon")
		&& FStrEq(STRING(pEntity->v.classname), "ntf_biocannon_skull")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& !NeoTFHasMgInfection(pOther))
	{
		if(pOther->v.team != pEntity->v.euser1->v.team)
			NeoTFBioCannonInfect(pEntity->v.euser1, pOther);
	}

	if(FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		&& FStrEq(STRING(pOther->v.classname), "player")
		&& pOther->v.playerclass == CLASS_ENGINEER)
		NTF_EngieDismantleEnemyMG(pEntity, pOther);
}
