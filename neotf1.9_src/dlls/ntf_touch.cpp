//=============================================================================
// ntf_touch.cpp -- NeoTF 1.9.0 entity touch dispatcher and the touch handlers
//                  that only it calls.
//
// Recovered from the unstripped Linux build (NeoTF_i486.so):
//
//   NeoTFDispatchTouch   @ 000f3af4   (0x2b48 bytes)
//   NeoTFLadderTouch     @ 000c2694   (0x0aa1 bytes)
//   NTF_RestockTouch     @ 000e2c2c   (0x081b bytes)
//   NTF_HWPowerupTouch   @ 000cf94c   (0x0420 bytes)
//   NTF_PyroGascanTouch  @ 000da494   (0x023a bytes)
//   NTF_IsUsingSpeedball @ 00116ce4   (0x0053 bytes)
//
// The 1.1 NeoTFDispatchTouch in neotf.cpp is a completely different function --
// 1.9 rewrote it from four classname tests into a ~58-entry classname ladder.
//
// Every float comparison below was read out of the x87 status-word mask in the
// disassembly, not out of Hex-Rays:
//     and ah,45h / dec ah / cmp ah,40h / jnb   ==  "<="
//     and ah,45h / (no dec) / and ah,5 / jnz   ==  ">="
//     and ah,44h / xor ah,40h / jz             ==  "=="
//     and ah,44h / xor ah,40h / jnz            ==  "!="
//
// entvars_t offsets are edict-relative in the listing: pev_offset = N - 128.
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
#include "ntf_admin.h"
#include "ntf_anim.h"
#include "ntf_monsters.h"
#include "ntf_multigun.h"
#include "ntf_specials.h"
#include "ntf_trails.h"

// ---------------------------------------------------------------------------
// Helpers that live in other translation units but have no header entry.
// ---------------------------------------------------------------------------
extern int   UTIL_GetArmorClass(edict_t *pEntity);                   // 0012d15c (neotf.cpp)
extern void  NeoTFDisplayRemoteAmmo(edict_t *pEntity, int iAmmo);    // 0008da64

// 1.9's UTIL_HudMessage is UTIL_HudMessage(edict_t *, const hudtextparms_t &,
// const char *, int); this tree only carries the SDK's three-argument
// CBaseEntity form, so the trailing int (0 at 000e33cf) is dropped exactly the
// way ntf_admin.cpp / neotf.cpp already do it.

// ---------------------------------------------------------------------------
// Defined below, in binary order of first use.
// ---------------------------------------------------------------------------
bool NTF_IsUsingSpeedball(edict_t *pEntity);
void NTF_PyroGascanTouch(edict_t *pEntity, edict_t *pOther);
void NTF_HWPowerupTouch(edict_t *pEntity, edict_t *pOther);
bool NTF_RestockTouch(edict_t *pEntity, edict_t *pOther);
void NeoTFLadderTouch(edict_t *pEntity, edict_t *pOther);


//=============================================================================
// NTF_IsUsingSpeedball @ 00116ce4
//
// "Is this player the owner of the map's ntf_speedball goal item?"  Walks every
// entity whose netname is "ntf_speedball" and compares its pev->owner.
//
// Return type: the two exits are `mov al,1` @ 00116d00 and `mov al,0` @
// 00116d2e, so this really is a bool, not a void that leaks eax.
//=============================================================================
bool NTF_IsUsingSpeedball(edict_t *pEntity)
{
	if (NeoTFIsPlayer(pEntity))
	{
		CBaseEntity *pFound = NULL;

		// 00116d12: UTIL_FindEntityByString(CBaseEntity *, "netname", "ntf_speedball")
		while ((pFound = UTIL_FindEntityByString(pFound, "netname", "ntf_speedball")) != NULL)
		{
			// 00116d0a: cmp [eax+198h], ebx -- pev+408 == pev->owner
			if (pFound->pev->owner == pEntity)
				return true;
		}
	}

	return false;
}


//=============================================================================
// NTF_PyroGascanTouch @ 000da494
//
// Two unrelated jobs on the same entity:
//   * the pyro walking back over his own dropped gascan picks it up again;
//   * a tf_flamethrower_burst from a pyro ignites a primed (iuser2 == 1) can.
//
// Return type: the single exit at 000da6c3 is `mov al,0`, i.e. a constant
// false.  No caller ever looks at it, so it is modelled as void per the port
// spec; nothing on any path can make it non-zero.
//=============================================================================
void NTF_PyroGascanTouch(edict_t *pEntity, edict_t *pOther)
{
	if (!FStrEq(STRING(pEntity->v.classname), "ntf_gascan"))
		return;

	if (NeoTFIsPlayer(pOther))
	{
		// ---------------------------------------------------------- retrieve
		// 000da4e9: euser1 is the can's owner, owner==NULL means "not carried"
		if (pEntity->v.euser1 != pOther || pEntity->v.owner)
			return;

		// 000da508: and ah,45h / dec ah / cmp ah,40h / jnb  ->  "<="
		if (pEntity->v.fuser3 > gpGlobals->time)
			return;

		if (pEntity->v.iuser2 > 1)
			return;

		// 000da533: NOTE -- the binary really does pass the GASCAN here, not
		// the player (push ebx == arg_0).  Reproduced verbatim; "fixing" it to
		// pOther would change behaviour.
		NTF_AdjustPlayerCellAmmo(pEntity, 50);

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pEntity->v.euser1);
			WRITE_STRING("d_flames");
		MESSAGE_END();

		if (EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp > 0)
			EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp--;

		NeoTFLogCommand(pEntity->v.euser1, (char *)"ntf_retrieved_gascan");
		NeoTFTalkEntity(pEntity->v.euser1, (char *)"> You retrieved your Powerup.\n");

		pEntity->v.iuser2 = 0;
		pEntity->v.flags |= FL_KILLME;			// 000da5e8: or byte [ebx+227h],40h
		return;
	}

	// ------------------------------------------------------------- ignition
	if (!FStrEq(STRING(pOther->v.classname), "tf_flamethrower_burst"))
		return;

	if (!pOther->v.owner)
		return;

	if (pOther->v.owner->v.playerclass != CLASS_PYRO)
		return;

	if (pEntity->v.iuser2 != 1)
		return;

	pEntity->v.iuser1 = 0;
	pEntity->v.iuser2 = 2;
	pEntity->v.fuser2 = gpGlobals->time + 0.5;

	EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/flmfire2.wav", 1.0, ATTN_NORM, 0, PITCH_NORM);

	// 000da6bc: ungated SERVER_PRINT -- 1.9.0 shipped this debug line live.
	SERVER_PRINT(UTIL_VarArgs("DEBUG: GASCAN#%d: FT Ignition.\n", ENTINDEX(pEntity)));
}


//=============================================================================
// NTF_HWPowerupTouch @ 000cf94c
//
// The HW guy's dropped powerup battery.  Its owner walking back into it after
// the fuser3 grace period reclaims it; anybody friendly (IFF 1 or 2) touching
// it instead becomes the carrier -- the battery goes MOVETYPE_FOLLOW on them
// and gets a team-coloured glow shell for two minutes.
//
// Return type: no path sets eax deliberately, so this is void and the caller
// discards the leftover (000f62a5 does not test eax).
//=============================================================================
void NTF_HWPowerupTouch(edict_t *pEntity, edict_t *pOther)
{
	int iIFF = NeoTFGetIFF(pEntity, pOther);

	// 000cf968: dec eax / cmp eax,1 / ja  ->  IFF must be 1 or 2
	if ((unsigned int)(iIFF - 1) > 1)
		return;

	if (!FStrEq(STRING(pEntity->v.classname), "ntf_hw_powerup"))
		return;

	// ------------------------------------------------------- owner reclaims
	if (pEntity->v.euser1 == pOther && !pEntity->v.owner)
	{
		infotfgoal_t itg;

		// 000cf9cc: and ah,45h / dec ah / cmp ah,40h / jnb  ->  "<="
		if (pEntity->v.fuser3 > gpGlobals->time)
			return;

		NTF_Init_ITG(&itg);
		itg.wait            = 30.0;			// +0x104
		itg.ammo_cells      = 50;			// +0x230
		itg.goal_activation = 0;			// +0x1454
		itg.goal_effects    = 1;			// +0x1458
		itg.goal_result     = 1;			// +0x145c
		strcpy(itg.noise, "items/gunpickup2.wav");
		NTF_SetUseITG(pEntity->v.euser1, itg, true);

		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pEntity->v.euser1);
			WRITE_STRING("item_battery");
		MESSAGE_END();

		if (EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp > 0)
			EntInfo2[ENTINDEX(pEntity->v.euser1)].UsedPowerUp--;

		NeoTFLogCommand(pEntity->v.euser1, (char *)"ntf_retrieved_powerup");
		NeoTFTalkEntity(pEntity->v.euser1, (char *)"> You retrieved your Powerup.\n");

		pEntity->v.flags |= FL_KILLME;		// 000cfb03: or byte [eax+227h],40h
		return;
	}

	// -------------------------------------------------------- someone takes it
	if (pEntity->v.euser2)					// already carried
		return;
	if (pEntity->v.owner)
		return;
	if (UTIL_FindEntityByOwner(pOther, 2, (char *)"ntf_hw_powerup"))
		return;

	pEntity->v.euser2      = pOther;
	pEntity->v.aiment      = pOther;
	pEntity->v.movetype    = MOVETYPE_FOLLOW;
	pEntity->v.solid       = SOLID_NOT;
	pEntity->v.renderamt   = 255.0;
	pEntity->v.iuser1      = pOther->v.playerclass;
	pEntity->v.rendermode  = kRenderNormal;
	pEntity->v.renderfx    = kRenderFxGlowShell;

	// 000cfb97: the glow colour comes from the BATTERY's team, not the toucher's
	switch (pEntity->v.team)
	{
	case 1:  pEntity->v.rendercolor = Vector(  0,   0, 255); break;
	case 2:  pEntity->v.rendercolor = Vector(255,   0,   0); break;
	case 3:  pEntity->v.rendercolor = Vector(255, 255,   0); break;
	case 4:  pEntity->v.rendercolor = Vector(  0, 255,   0); break;
	default: pEntity->v.rendercolor = Vector(255, 255, 255); break;
	}

	pEntity->v.fuser1 = gpGlobals->time + 120.0;

	NeoTFLogTriggerCommand(pEntity->v.euser1, (char *)"ntf_give_powerup", pOther);
	NeoTFTalkEntity(pOther, (char *)"> You picked up a Powerup.\n");

	{
		char szName[32];
		char szMsg[228];

		strncpy(szName, STRING(pOther->v.netname), 31);
		szName[31] = 0;						// 000cfcf8
		szMsg[0]   = 0;
		sprintf(szMsg, "> %s picked up your powerup\n", szName);
		NeoTFTalkEntity(pEntity->v.euser1, szMsg);
	}

	MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pOther);
		WRITE_STRING("item_battery");
	MESSAGE_END();
}


//=============================================================================
// NTF_RestockTouch @ 000e2c2c
//
// The ntf_restock pickup.  Per-class it refills exactly one NeoTF consumable,
// gated by (a) the entity's pev->weapons bitmask acting as a per-restock class
// filter, (b) the matching Features bit and (c) that consumable actually being
// spent.  pev->fuser1 is the respawn delay.
//
// Return type: the exit at 000e343a is `xor eax,eax / mov al,[ebp+var_59]`,
// and NeoTFDispatchTouch @ 000f6574 tests the result -- so this is a bool.
// TRUE means "nothing happened, let the engine run the real touch"; it is
// cleared to FALSE only once the restock effect actually fires.
//=============================================================================
bool NTF_RestockTouch(edict_t *pEntity, edict_t *pOther)
{
	int  iIndex;
	int  iWeapons;
	bool bAllowed;
	bool bRestocked = false;			// var_5a
	bool bDoEffect  = false;			// the LABEL_68/LABEL_69 join
	bool bRet       = true;				// var_59

	if (!NeoTFIsPlayer(pOther)
	    || pOther->v.deadflag
	    || !pOther->v.playerclass
	    || !pOther->v.team
	    || (pEntity->v.effects & EF_NODRAW))
		return true;

	iIndex = ENTINDEX(pOther);

	// 000e2c8f: an unteamed restock serves everybody
	if (pEntity->v.team)
		bAllowed = ((unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) <= 1);
	else
		bAllowed = true;

	if (!bAllowed)
		return true;

	switch (pOther->v.playerclass)
	{
	// ------------------------------------------------- scout: teledisks, ring
	case CLASS_SCOUT:
		iWeapons = pEntity->v.weapons;
		if ((!iWeapons || (iWeapons & 1))
		    && (Features & FEAT_TELEDISK)
		    && EntInfo[iIndex].UsedTeleDisks)
		{
			int iDisks = EntInfo[iIndex].UsedTeleDisks;

			if (iDisks == 1 && !UTIL_FindEntityByOwner(pOther, 0, (char *)"ntf_teleporter"))
			{
				bRestocked = true;
				EntInfo[iIndex].UsedTeleDisks--;
			}
			else if (iDisks == 2)
			{
				if (UTIL_FindEntityByOwner(pOther, 0, (char *)"ntf_teleporter"))
					EntInfo[iIndex].UsedTeleDisks--;
				else
					EntInfo[iIndex].UsedTeleDisks = 0;
				bRestocked = true;
			}

			if (bRestocked)
			{
				if (!UTIL_FindEntityByOwner(pOther, 0, (char *)"ntf_teleporter"))
					EntInfo[iIndex].UsedTeleCharges = 0;
				NTF_UpdateTeleAmmo(pOther, 0.0);
			}
		}

		iWeapons = pEntity->v.weapons;
		if ((iWeapons && !(iWeapons & 2))
		    || !(Features & FEAT_SHADOWRING)
		    || !EntInfo2[iIndex].UsedShadowRing
		    || NeoTFHasInvisPowerUp(pOther))
		{
			bDoEffect = bRestocked;
		}
		else
		{
			// 000e2f5b: jumps straight into the effect body, so the shadow
			// ring restock always plays it even if bRestocked is still false.
			EntInfo2[iIndex].UsedShadowRing = 0;
			bDoEffect = true;
		}
		break;

	// ---------------------------------------------------- sniper: flashgrens
	case CLASS_SNIPER:
		iWeapons = pEntity->v.weapons;
		if ((iWeapons && !(iWeapons & 4))
		    || !(Features & FEAT_FLASHGREN)
		    || !EntInfo[iIndex].UsedFlashGren)
		{
			bDoEffect = bRestocked;
			break;
		}

		{
			int iAmmo = (int)NTF_SetCvarLimits("ntf_flashgren_ammo", 0.0, 4.0);

			if (iAmmo <= 0)
			{
				bDoEffect = bRestocked;
				break;
			}

			// CurrAmmo[][33] is the live secondary count, [37] its backup --
			// same pair NeoTFFlashGren and the HW powerup use.
			CurrAmmo[iIndex][37] = CurrAmmo[iIndex][33];
			CurrAmmo[iIndex][33] = iAmmo;
			EntInfo[iIndex].UsedFlashGren = 0;
			// EntBool byte 13 -- neotf.h has no recovered name for it.
			EntBool[iIndex].unk_13 = 0;
			bDoEffect = true;
		}
		break;

	// ------------------------------------------------------ soldier: remotes
	case CLASS_SOLDIER:
		iWeapons = pEntity->v.weapons;
		if ((iWeapons && !(iWeapons & 8))
		    || !(Features & FEAT_EXCLUSIVE)
		    || !EntInfo[iIndex].UsedRemotes)
		{
			bDoEffect = bRestocked;
			break;
		}

		{
			int bOldRemotes = (int)CVAR_GET_FLOAT("ntf_old_remotes");

			// 000e304a: called purely to clamp the cvar; result discarded.
			NTF_SetCvarLimits("ntf_max_remotes", 1.0, 255.0);

			if (bOldRemotes)
			{
				if (UTIL_GetEntityByOwner(pOther, 0, (char *)"ntf_remote"))
				{
					bDoEffect = bRestocked;
					break;
				}
			}
			else if (UTIL_FindEntityByOwner(pOther, 0, (char *)"ntf_reconremote"))
			{
				bDoEffect = bRestocked;
				break;
			}

			EntInfo[iIndex].UsedRemotes = 0;
			NeoTFDisplayRemoteAmmo(pOther, 0);
			bRestocked = true;
			bDoEffect  = bRestocked;
		}
		break;

	// --------------------------------------------------- demoman: saberdiscs
	case CLASS_DEMOMAN:
		iWeapons = pEntity->v.weapons;
		if (iWeapons && !(iWeapons & 0x10))
		{
			bDoEffect = bRestocked;
			break;
		}
		if (!(Features2 & FEAT2_SABERDISC))
		{
			bDoEffect = bRestocked;
			break;
		}
		if (!EntInfo2[iIndex].UsedSaberDisc)
		{
			bDoEffect = bRestocked;
			break;
		}

		EntInfo2[iIndex].UsedSaberDisc = 0;
		bRestocked = true;

		if (!(Features & FEAT_STATUSBAR))
		{
			bDoEffect = bRestocked;
			break;
		}

		{
			int iMax = (int)NTF_SetCvarLimits("ntf_saberdisc_charge", 5.0, 30.0);

			NeoTFSendStatusBarText(pOther,
			                       (char *)"5%p5\n6, you have: %i6%\n SaberDisc throws left\n",
			                       2, -1);
			NeoTFSendStatusValue(pOther, ENTINDEX(pOther), iMax, 0);
		}
		bDoEffect = bRestocked;
		break;

	// ---------------------------------------------------------- medic: snarks
	case CLASS_MEDIC:
		iWeapons = pEntity->v.weapons;
		if (iWeapons && !(iWeapons & 0x20))
		{
			bDoEffect = bRestocked;
			break;
		}
		if (!(Features2 & FEAT2_SNARKS))
		{
			bDoEffect = bRestocked;
			break;
		}
		if (!EntInfo2[iIndex].UsedSnarks)
		{
			bDoEffect = bRestocked;
			break;
		}

		EntInfo2[iIndex].UsedSnarks = 0;
		bRestocked = true;

		if (!(Features & FEAT_STATUSBAR))
		{
			bDoEffect = bRestocked;
			break;
		}

		{
			int iMax = (int)NTF_SetCvarLimits("ntf_max_snarks", 1.0, 10.0);

			NeoTFSendStatusBarText(pOther,
			                       (char *)"5%p5\n6, you have: %i6%\n Snarks left\n",
			                       2, -1);
			NeoTFSendStatusValue(pOther, ENTINDEX(pOther), iMax, 0);
		}
		bDoEffect = bRestocked;
		break;

	// ------------------------------------------------------ pyro: freezethrower
	case CLASS_PYRO:
		iWeapons = pEntity->v.weapons;
		if ((!iWeapons || (iWeapons & 0x40)) && (Features & FEAT_FREEZETHROWER))
		{
			if (EntInfo[iIndex].UsedFreezeThrower)
			{
				EntInfo[iIndex].UsedFreezeThrower = 0;
				bRestocked = true;

				if (Features & FEAT_STATUSBAR)
				{
					char szText[128];
					int  iMax = (int)NTF_SetCvarLimits("ntf_max_cryogen", 1.0, 255.0);

					// 000e334f: the counter was just zeroed above, so this
					// always prints the full cvar value.  Reproduced as-is.
					sprintf(szText, "[Freezethrower: ammo remaining: %d]\n",
					        iMax - EntInfo[iIndex].UsedFreezeThrower);
					NeoTFSendStatusBarText(pOther, szText, 0, -1);
				}
			}
		}
		bDoEffect = bRestocked;
		break;

	default:
		bDoEffect = bRestocked;
		break;
	}

	// ------------------------------------------------------------- LABEL_69
	if (bDoEffect)
	{
		hudtextparms_t tHud;

		tHud.x = -1;
		tHud.y = -1;
		tHud.effect = 0;
		tHud.r1 = 255; tHud.g1 = 255; tHud.b1 = 255; tHud.a1 = 50;
		tHud.r2 = 255; tHud.g2 = 255; tHud.b2 = 0;   tHud.a2 = 50;
		tHud.fadeinTime  = 2;
		tHud.fadeoutTime = 2;
		tHud.holdTime    = 5;
		tHud.fxTime      = 0;
		tHud.channel     = 1;

		// 1.9's UTIL_HudMessage takes a fourth int (0 here); this tree's SDK
		// copy is the three-argument form, so it is dropped.
		UTIL_HudMessage(CBaseEntity::Instance(pOther), tHud, "Restocking NeoTF Ammo");

		EMIT_SOUND_DYN2(pOther, CHAN_WEAPON, "items/gunpickup2.wav", 1.0, ATTN_NORM,
		                0, RANDOM_LONG(0, 3) + 98);

		bRet = false;
		pEntity->v.effects  |= EF_NODRAW;
		pEntity->v.nextthink = gpGlobals->time + pEntity->v.fuser1;
	}

	return bRet;
}


//=============================================================================
// NeoTFLadderTouch @ 000c2694
//
// The beam ladder (ntf_ladder).  Two independent halves:
//
//   * climbing -- a player with armour class 1..2 on a fully built (iuser2==3)
//     ladder that is not carrying a flag gets driven along pev->vuser1, which
//     is the ladder's unit direction.  Look up past 45 degrees + IN_USE climbs
//     at 108 u/s, look down past 45 degrees + IN_USE descends at -108, and
//     IN_FORWARD|IN_BACK together with IN_JUMP kicks off the ladder along
//     (v_up * 36 + velocity) at the player's maxspeed.  Anything else just
//     holds the player on at 10 u/s.
//
//   * zapping -- a hostile ladder (iuser2 > 1, iuser1 == 10) shocks whoever is
//     on it for 8 points every EntTimes[].LadderTouch1 seconds.
//
// Return type: no path sets eax deliberately (the epilogue returns whatever
// the last helper left), so this is void.
//=============================================================================
void NeoTFLadderTouch(edict_t *pEntity, edict_t *pOther)
{
	bool  bSpawnZap = false;			// var_a9
	bool  bFriendly;					// var_aa
	int   iArmorClass;

	// 000c26a9: computed before anything else, used only by the zap spawn
	bFriendly = ((unsigned int)(NeoTFGetIFF(pEntity->v.euser1, pOther) - 1) <= 1);

	iArmorClass = UTIL_GetArmorClass(pOther);

	if (iArmorClass && iArmorClass <= 2
	    && pEntity->v.iuser2 == 3
	    && !NeoTFIsFlagCarrier(pOther))
	{
		bool   bPlaySound = true;		// var_ab
		float  flSpeed    = 0.0;
		bool   bHaveSpeed = false;
		Vector vecDir     = pEntity->v.vuser1.Normalize();

		int iButtons = pOther->v.button;

		// 000c2786: fcom -45.0 / and ah,45h / dec ah / cmp ah,40h / jnb  ->  "<="
		if (pOther->v.v_angle.x <= -45.0 && (iButtons & IN_USE))
		{
			if (pOther->v.flags & FL_ONGROUND)
			{
				// 000c27ac: unstick before climbing
				pOther->v.flags &= ~FL_ONGROUND;
				pOther->v.origin.z += 2.0;
			}
			flSpeed    = 108.0;
			bHaveSpeed = true;
		}
		// 000c27d0: fcomp 45.0 / and ah,5 / jnz  ->  ">="
		else if (pOther->v.v_angle.x >= 45.0 && (iButtons & IN_USE))
		{
			flSpeed    = -108.0;
			bHaveSpeed = true;
		}
		else if ((iButtons & (IN_FORWARD | IN_BACK)) && (iButtons & IN_JUMP))
		{
			// 000c2840: yes, MakeVectors on the VELOCITY -- the result is
			// unused, only gpGlobals->v_up from the previous call survives.
			UTIL_MakeVectors(pOther->v.velocity);

			vecDir = (gpGlobals->v_up * 36.0 + pOther->v.velocity).Normalize();
			pOther->v.velocity = vecDir * pOther->v.maxspeed;
		}
		else
		{
			pOther->v.velocity = vecDir * 10.0;
			bPlaySound = false;
		}

		if (bHaveSpeed)
			pOther->v.velocity = vecDir * flSpeed;

		// ------------------------------------------------------- LABEL_24
		if (pOther->v.movetype == MOVETYPE_WALK)
			pOther->v.movetype = MOVETYPE_FLY;

		// 000c2997: fld gravity / fld1 / fucompp / and ah,44h / xor ah,40h  ->  "=="
		if (pOther->v.gravity == 1.0)
			pOther->v.gravity = 0;

		EntTimes[ENTINDEX(pOther)].LadderTouch3 = gpGlobals->time + 0.5;

		if (bPlaySound)
		{
			// 000c2a03: and ah,45h / dec ah / cmp ah,40h / jnb  ->  "<="
			if (EntTimes[ENTINDEX(pOther)].LadderTouch2 <= gpGlobals->time)
			{
				switch (RANDOM_LONG(0, 3))
				{
				case 0: EMIT_SOUND(pOther, CHAN_BODY, "player/pl_ladder1.wav", 1.0, ATTN_NORM); break;
				case 1: EMIT_SOUND(pOther, CHAN_BODY, "player/pl_ladder2.wav", 1.0, ATTN_NORM); break;
				case 2: EMIT_SOUND(pOther, CHAN_BODY, "player/pl_ladder3.wav", 1.0, ATTN_NORM); break;
				case 3: EMIT_SOUND(pOther, CHAN_BODY, "player/pl_ladder4.wav", 1.0, ATTN_NORM); break;
				}

				EntTimes[ENTINDEX(pOther)].LadderTouch2 = gpGlobals->time + 0.75;
			}
		}
	}

	// ---------------------------------------------------------- LABEL_42: zap
	if (pEntity->v.iuser2 > 1 && pEntity->v.iuser1 == 10)
	{
		// 000c2b34: LadderTouch1 is compared against the LADDER's fuser1, not
		// against gpGlobals->time.  "<=".
		if (EntTimes[ENTINDEX(pEntity)].LadderTouch1 <= pEntity->v.fuser1)
		{
			float flDamage = NeoTFGetPlayerDamage(pOther, 8.0, false, true, false);

			// 000c2b74: armour absorbs it entirely -- no beam, no health loss
			if (pOther->v.armorvalue == 0)
			{
				// 000c2b8f: -1 means "this player cannot be hurt right now",
				// which is what makes the ladder spawn a real zap entity.
				if (flDamage != -1.0)
				{
					int iDamage = (int)flDamage;

					if (iDamage >= 0)
					{
						pOther->v.health -= (float)iDamage;

						MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
							WRITE_BYTE(TE_BEAMPOINTS);
							WRITE_COORD(pEntity->v.origin.x);
							WRITE_COORD(pEntity->v.origin.y);
							WRITE_COORD(pEntity->v.origin.z + 12.0);
							WRITE_COORD(pOther->v.origin.x);
							WRITE_COORD(pOther->v.origin.y);
							WRITE_COORD(pOther->v.origin.z + 24.0);
							WRITE_SHORT(precached_models[PMDL_LGTNING]);
							WRITE_BYTE(1);
							WRITE_BYTE(10);
							WRITE_BYTE(5);
							WRITE_BYTE(10);
							WRITE_BYTE(96);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(128);
							WRITE_BYTE(96);
						MESSAGE_END();
					}
				}
				else
				{
					bSpawnZap = true;
				}
			}

			// 000c2d4e: the HUD damage flash goes out on every path
			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pOther);
				WRITE_BYTE((int)pOther->v.armorvalue);
				WRITE_BYTE((int)pOther->v.health);
				WRITE_LONG(DMG_SHOCK);
				WRITE_COORD(pOther->v.origin.x);
				WRITE_COORD(pOther->v.origin.y);
				WRITE_COORD(pOther->v.origin.z);
			MESSAGE_END();

			// 000c2e31: fldz / fadd time -- a literal "+ 0.0" in the source
			EntTimes[ENTINDEX(pEntity)].LadderTouch1 = gpGlobals->time + 0.0;

			if ((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 3)
			{
				char  szMsg[80];
				float flTest = CVAR_GET_FLOAT("ntf_test_value2");

				sprintf(szMsg, "DEBUG: in TOUCH setting NextLadderZap: time+%f.\n", (double)flTest);
				EntTimes[ENTINDEX(pEntity)].LadderTouch1 = flTest + gpGlobals->time;
				NeoTFTalkEntity(pEntity->v.euser1, szMsg);
			}
		}
	}

	// ------------------------------------------------ spawn the zap entity
	if (bSpawnZap)
	{
		// 000c2ef6: a TFC tf_gl_grenade is created and immediately reclassed.
		edict_t *pZap = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));

		// 000c2f0f: the binary does not null-check the new edict.  Guarded --
		// CREATE_NAMED_ENTITY returns NULL when the edict pool is exhausted.
		if (pZap)
		{
			m_DispatchSpawn(pZap);

			pZap->v.origin   = pOther->v.origin;
			pZap->v.solid    = SOLID_NOT;
			pZap->v.velocity = Vector(0, 0, 0);
			pZap->v.dmg      = 75.0;

			if (bFriendly)
				pZap->v.owner = pOther;
			else
				pZap->v.owner = pEntity->v.euser1;

			pZap->v.effects  |= EF_NODRAW;
			pZap->v.classname = MAKE_STRING("ntf_beamladder_zap");
			pZap->v.nextthink = gpGlobals->time;
		}

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMPOINTS);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + 12.0);
			WRITE_COORD(pOther->v.origin.x);
			WRITE_COORD(pOther->v.origin.y);
			WRITE_COORD(pOther->v.origin.z);
			WRITE_SHORT(precached_models[PMDL_LGTNING]);
			WRITE_BYTE(1);
			WRITE_BYTE(10);
			WRITE_BYTE(5);
			WRITE_BYTE(60);
			WRITE_BYTE(128);
			WRITE_BYTE(192);
			WRITE_BYTE(184);
			WRITE_BYTE(192);
			WRITE_BYTE(255);
			WRITE_BYTE(128);
		MESSAGE_END();
	}
}


//=============================================================================
// NeoTFDispatchTouch @ 000f3af4
//
// Metamod's DispatchTouch hook.  One flat classname ladder, in the order the
// binary tests them.  A non-zero return tells dll.cpp to SUPERSEDE the game's
// own DispatchTouch for this pair.
//
// The whole body is wrapped in "not disabled by ntf_disabled"; everything else
// is a sequence of independent if-blocks with no early exit unless noted.
//=============================================================================
int NeoTFDispatchTouch(edict_t *pEntity, edict_t *pOther)
{
	// 000f3b0f: the binary computes `pEntity ? &pEntity->v : NULL` and then
	// dereferences it unconditionally, so a NULL edict faults.  Guarded.
	if (!pEntity || !pOther)
		return 0;

	if (Features & FEAT_DISABLED)
		return 0;

	// ------------------------------------- medic upgrading a dispenser  (0x2000)
	if ((Features & FEAT_MEDDISP)
	    && FStrEq(STRING(pEntity->v.classname), "building_dispenser")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && pOther->v.playerclass == CLASS_MEDIC)
	{
		NeoTFMedDispBuild(pOther, pEntity);
	}

	// ---------------------------------- engineer upgrading a SAM launcher  (F2 2)
	if (Features2 & FEAT2_SAMLAUNCHER)
	{
		if (FStrEq(STRING(pEntity->v.classname), "ntf_samlauncher")
		    && !(int)CVAR_GET_FLOAT("ntf_old_remotes")
		    && !pEntity->v.iuser2
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_ENGINEER)
		{
			NeoTFUpgradeSAM(pOther, pEntity);
		}
	}

	// ------------------------------------------- multigun upgrades  (0x400)
	if (Features & FEAT_MULTIGUN)
	{
		if (CVAR_GET_FLOAT("ntf_feature_displacer")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_SCOUT)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_displacer", (char *)"Displacer MG");

		if (CVAR_GET_FLOAT("ntf_feature_crowbarmg")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_HWGUY)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_crowbar", (char *)"Crowbar MG");

		if (CVAR_GET_FLOAT("ntf_feature_flamegun")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_PYRO)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_flamegun", (char *)"Flamegun");

		if (CVAR_GET_FLOAT("ntf_feature_teslacoil")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_SPY)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_teslacoil", (char *)"Tesla Coil");

		if (CVAR_GET_FLOAT("ntf_feature_grenlaunch")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_DEMOMAN)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_grenlauncher", (char *)"Grenade Launcher");

		if (CVAR_GET_FLOAT("ntf_feature_rocklaunch")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_SOLDIER)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_rocklauncher", (char *)"Rocket Launcher");

		if (CVAR_GET_FLOAT("ntf_feature_lrlaunch")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_SNIPER)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_lrlauncher",
			               (char *)"Laser-guided Rocket Launcher");

		if (CVAR_GET_FLOAT("ntf_feature_biocannon")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_MEDIC)
			NeoTFUpgradeMG(pOther, pEntity, (char *)"ntf_biocannon", (char *)"Bio Cannon");

		// 000f4290: the biocannon's flying skull infects whoever it hits
		if (CVAR_GET_FLOAT("ntf_feature_biocannon")
		    && FStrEq(STRING(pEntity->v.classname), "ntf_biocannon_skull")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && !NeoTFHasMgInfection(pOther))
		{
			// 000f4302: euser1 is dereferenced with no null test.  Guarded.
			edict_t *pOwner = pEntity->v.euser1;

			if (!FNullEnt(pOwner) && pOther->v.team != pOwner->v.team)
				NeoTFBioCannonInfect(pOwner, pOther);
		}

		if (FStrEq(STRING(pEntity->v.classname), "ntf_multigun")
		    && FStrEq(STRING(pOther->v.classname), "player")
		    && pOther->v.playerclass == CLASS_ENGINEER)
			NTF_EngieDismantleEnemyMG(pEntity, pOther);
	}

	// ----------------------------------------------------------- snarks  (F2 0x200)
	if (Features2 & FEAT2_SNARKS)
	{
		if (FStrEq(STRING(pEntity->v.classname), "ntf_squeak")
		    && !FStrEq(STRING(pOther->v.classname), "worldspawn"))
		{
			// snark vs snark: eat the touch entirely
			if (FStrEq(STRING(pOther->v.classname), "ntf_squeak"))
				return 1;

			// 000f43ab: "<=" against gpGlobals->time
			if (EntTimes[ENTINDEX(pEntity)].SnarkA <= gpGlobals->time)
				NeoTFSnarkBite(pEntity, pOther);
		}
	}

	// -------------------------------------------------------- saber disc  (F2 0x400)
	if (Features2 & FEAT2_SABERDISC)
	{
		if (FStrEq(STRING(pEntity->v.classname), "ntf_shuriken") && !FNullEnt(pOther))
			NeoTFSaberDiscTouch(pEntity, pOther);
	}

	// ------------------------------------------------------- flamegun burst
	if (FStrEq(STRING(pEntity->v.classname), "ntf_flamegun_burst")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_flamegun"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.owner     = pEntity->v.euser1;
		pEntity->v.nextthink = gpGlobals->time;

		// 000f44f8: only half the burns get a HUD flash
		if (NeoTFIsPlayer(pOther) && RANDOM_LONG(0, 1) == 1)
		{
			MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, ntfMsgIdDamage, NULL, pOther);
				WRITE_BYTE((int)pOther->v.armorvalue);
				WRITE_BYTE((int)pOther->v.health);
				WRITE_LONG(DMG_BURN);
				WRITE_COORD(0);
				WRITE_COORD(0);
				WRITE_COORD(0);
			MESSAGE_END();
		}
	}

	// --------------------------------------------------------- thrown crowbar
	if (FStrEq(STRING(pEntity->v.classname), "ntf_crowbar_shooter")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_crowbar"))
	{
		NeoTFCrowbarTouch(pEntity, pOther);
	}

	// --------------------------------------------------- flash / flare grenade
	// 000f4658: the binary truncates velocity.z to int (fldcw 0xc00) and then
	// takes an INTEGER abs, so the test is abs((int)v.z) > 32, not fabs().
	if (FStrEq(STRING(pEntity->v.classname), "ntf_flashgren"))
	{
		int iVel = (int)pEntity->v.velocity.z;

		if (iVel < 0)
			iVel = -iVel;

		if (iVel > 32)
		{
			switch (RANDOM_LONG(0, 2))
			{
			case 0: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit1.wav", 0.5, ATTN_NORM); break;
			case 1: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit2.wav", 0.5, ATTN_NORM); break;
			case 2: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit3.wav", 0.5, ATTN_NORM); break;
			}
		}
		return 1;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_flare_gren"))
	{
		int iVel = (int)pEntity->v.velocity.z;

		if (iVel < 0)
			iVel = -iVel;

		if (iVel > 32)
		{
			switch (RANDOM_LONG(0, 2))
			{
			case 0: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit1.wav", 0.5, ATTN_NORM); break;
			case 1: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit2.wav", 0.5, ATTN_NORM); break;
			case 2: EMIT_SOUND(pEntity, CHAN_VOICE, "weapons/grenade_hit3.wav", 0.5, ATTN_NORM); break;
			}
		}
		return 1;
	}

	// ------------------------------------------------------ airstrike missile
	if (FStrEq(STRING(pEntity->v.classname), "ntf_airstrike_missile")
	    && pEntity->v.movetype != MOVETYPE_NOCLIP)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ------------------------------------------------- grenade-launcher grenade
	if (FStrEq(STRING(pEntity->v.classname), "ntf_gl_grenade")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_grenlauncher"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
		pEntity->v.owner     = pEntity->v.euser1;	// restore the real owner

		if (!pEntity->v.iuser2 && !NeoTFIsPlayer(pOther))
			NeoTFGrenlaunchBombs(pEntity);
	}

	// ----------------------------------------------------------- MG rocket
	if (FStrEq(STRING(pEntity->v.classname), "ntf_rocket")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_rocklauncher"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.owner     = pEntity->v.euser1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	// -------------------------------------------------------------- ladder
	if (FStrEq(STRING(pEntity->v.classname), "ntf_ladder")
	    && pOther != pEntity->v.owner
	    && NeoTFIsPlayer(pOther)
	    && !pOther->v.deadflag)
	{
		NeoTFLadderTouch(pEntity, pOther);
	}

	// -------------------------------------------------------------- air pod
	if (FStrEq(STRING(pEntity->v.classname), "ntf_airpod") && pOther != pEntity->v.owner)
		NeoTFAirPodTouch(pEntity, pOther);

	// ------------------------------------------------------- beamladder zap
	if (FStrEq(STRING(pEntity->v.classname), "ntf_beamladder_zap")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_ladder"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ----------------------------------------- guided rockets hitting the world
	if (FStrEq(STRING(pEntity->v.classname), "ntf_mg_laserrocket")
	    && FStrEq(STRING(pOther->v.classname), "worldspawn"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.fuser1    = gpGlobals->time - 1.0;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_laserrocket")
	    && FStrEq(STRING(pOther->v.classname), "worldspawn"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.fuser1    = gpGlobals->time - 1.0;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_hellfire_missile")
	    && FStrEq(STRING(pOther->v.classname), "worldspawn"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.fuser1    = gpGlobals->time - 1.0;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_mortar_missile")
	    && FStrEq(STRING(pOther->v.classname), "worldspawn"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.fuser1    = gpGlobals->time - 1.0;
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ----------------------------------------------------------- turret RPG
	if (FStrEq(STRING(pEntity->v.classname), "ntf_turret_rpg") && pOther != pEntity->v.owner)
	{
		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
			pEntity->v.owner = pEntity->v.euser1;

		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ------------------------------------------------------- banshee blaster
	if (FStrEq(STRING(pEntity->v.classname), "ntf_banshee_blaster")
	    && pOther != pEntity->v.owner)
	{
		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
			pEntity->v.owner = pEntity->v.euser1;

		if (FStrEq(STRING(pOther->v.classname), "worldspawn")
		    || pOther->v.solid == SOLID_BSP
		    || pOther->v.movetype == MOVETYPE_PUSHSTEP)
		{
			UTIL_ParticleEffect(VecBModelOrigin(pEntity),
			                    -pEntity->v.velocity.Normalize(), 84, 10);
		}

		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// -------------------------------------------------------- hgrunt "rocket"
	if (FStrEq(STRING(pEntity->v.classname), "ntf_hgrunt") && pOther != pEntity->v.owner)
	{
		if (!FNullEnt(pEntity->v.euser1) && !pEntity->v.euser1->free)
			pEntity->v.owner = pEntity->v.euser1;

		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ------------------------------------- hgrunt monster acquiring a target
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_hgrunt")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && IsAlive(pOther)
	    && !pEntity->v.enemy
	    && (!pEntity->v.team || NeoTFGetIFF(pEntity, pOther) == 3))
	{
		pEntity->v.enemy = pOther;
	}

	// ---------------------------------------------------------- recon remote
	if (FStrEq(STRING(pEntity->v.classname), "ntf_reconremote") && pOther != pEntity->v.owner)
	{
		if (FStrEq(STRING(pOther->v.classname), "player"))
		{
			// 000f518b: MakeVectors on the velocity again -- unused result.
			UTIL_MakeVectors(pOther->v.velocity);

			pOther->v.velocity = pOther->v.velocity.Normalize() * -pOther->v.maxspeed;

			if (pEntity->v.solid == SOLID_BBOX)
				pEntity->v.solid = SOLID_NOT;

			pEntity->v.fuser3 = gpGlobals->time + 0.1;
		}
		else if (pEntity->v.solid != SOLID_BBOX)
		{
			pEntity->v.solid = SOLID_BBOX;
		}
	}

	// ---------------------------------------------------------- old remotes
	if (FStrEq(STRING(pEntity->v.classname), "ntf_remote") && pOther != pEntity->v.owner)
	{
		if (!FStrEq(STRING(pOther->v.classname), "ntf_reconremote")
		    || pOther->v.owner != pEntity->v.owner)
		{
			pEntity->v.velocity  = Vector(0, 0, 0);
			pEntity->v.iuser1    = 1;
			pEntity->v.nextthink = gpGlobals->time;
		}
	}

	// ------------------- the "stop dead and think now" family (iuser1 = 1)
	if (FStrEq(STRING(pEntity->v.classname), "ntf_apachebomb") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_apachenuke") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_jetpack") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "massive_anal_enlargement")
	    && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_elvis") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_teleporter") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_invis_powerup") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_invulnerable") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_hoverboard") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ---------------------- projectiles that must not touch their own launcher
	if (FStrEq(STRING(pEntity->v.classname), "ntf_bouncepad_detonation")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_bouncepad"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_cryo_blast")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_freezethrower"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_displacer_teleport")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_displacer"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.owner     = pEntity->v.euser1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_biocannon_plague")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_biocannon_infection"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.owner     = pEntity->v.euser1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_biocannon_skull")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_biocannon"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.owner     = pEntity->v.euser1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ------------------------------------------------------------ SAM missile
	if (FStrEq(STRING(pEntity->v.classname), "ntf_sam_missile")
	    && pOther->v.team != pEntity->v.team
	    && FStrEq(STRING(pOther->v.classname), "ntf_reconremote"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.fuser1    = gpGlobals->time - 1.0;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_sam_detonation") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_admincam") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.iuser1    = 1;
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_snark") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_saberdisc") && pOther != pEntity->v.owner)
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	if (FStrEq(STRING(pEntity->v.classname), "ntf_tripmine")
	    && !FStrEq(STRING(pOther->v.classname), "ntf_monster_tripmine"))
	{
		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// --------------------------------------- teleporters refusing flag carriers
	if (FStrEq(STRING(pEntity->v.classname), "trigger_teleport")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FNeoFlagged(pEntity, 3)
	    && NeoTFIsFlagCarrier(pOther))
	{
		return 1;
	}

	// -------------------------------- team-locked ntf_teleport_pair teleporters
	if (FStrEq(STRING(pEntity->v.classname), "trigger_teleport")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FStrEq(STRING(pEntity->v.netname), "ntf_teleport_pair")
	    && FNeoFlagged(pEntity, 3)
	    && pEntity->v.team
	    && (unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) > 1)
	{
		return 1;
	}

	// ------------------------------------------------------------- speedball
	if (FStrEq(STRING(pEntity->v.classname), "item_tfgoal")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FStrEq(STRING(pEntity->v.netname), "ntf_speedball")
	    && FNeoFlagged(pEntity, 3)
	    && (NTF_IsUsingSpeedball(pOther) || NeoTFIsPlayerBot(pOther)))
	{
		return 1;
	}

	// ------------------------------------------------------------- air tank
	if (FStrEq(STRING(pEntity->v.classname), "info_tfgoal")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FStrEq(STRING(pEntity->v.netname), "ntf_item_airtank")
	    && FNeoFlagged(pEntity, 3)
	    && (!pEntity->v.team || (unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) <= 1))
	{
		// pev+508 / pev+516: air_finished on the player, radsuit_finished on
		// the goal entity (reused as the tank's duration).
		pOther->v.air_finished = gpGlobals->time + pEntity->v.radsuit_finished;
	}

	// -------------------------------------------------------------- antidote
	if (FStrEq(STRING(pEntity->v.classname), "info_tfgoal")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FStrEq(STRING(pEntity->v.netname), "ntf_item_antidote")
	    && FNeoFlagged(pEntity, 3))
	{
		bool bAllowed;

		if (pEntity->v.team)
			bAllowed = ((unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) <= 1);
		else
			bAllowed = true;

		if (!bAllowed)
			return 1;
		if (pEntity->v.effects & EF_NODRAW)		// 000f61c0: byte test, sign bit
			return 1;
		if (!IsAlive(pOther))
			return 1;
		if (NeoTFIsInvulnerable(pOther))
			return 1;
		if (!pOther->v.playerclass || pOther->v.playerclass == CLASS_MEDIC)
			return 1;
		if (!NTF_IsInfected(pOther) && !NeoTFHasMgInfection(pOther))
			return 1;

		// 000f6233: 1.9.0 ships the debug line and NOTHING else -- the cure
		// itself was never written.  Execution falls through to the next test.
		SERVER_PRINT("DEBUG: NTF_ITEM_ANTIDOTE, In Touch: Giving Cure.\n");
	}

	// ------------------------------------------------------- HW guy powerup
	if (FStrEq(STRING(pEntity->v.classname), "ntf_hw_powerup")
	    && FStrEq(STRING(pOther->v.classname), "player"))
	{
		NTF_HWPowerupTouch(pEntity, pOther);
	}

	// ---------------------------------------------------------- pyro gascan
	if (FStrEq(STRING(pEntity->v.classname), "ntf_gascan"))
		NTF_PyroGascanTouch(pEntity, pOther);

	// ------------------------------------------------------------- tentacle
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_tentacle") && !FNullEnt(pOther))
		CTentacle_HitTouch(pEntity, pOther);

	// ----------------------------------------------------------- tank shell
	if (FStrEq(STRING(pEntity->v.classname), "ntf_tank_shell") && pOther != pEntity->v.owner)
	{
		edict_t *pOwner = pEntity->v.euser1;

		if (!FNullEnt(pOwner) && !pOwner->free
		    && FStrEq(STRING(pOwner->v.classname), "player"))
		{
			pEntity->v.owner = pEntity->v.euser1;
		}

		pEntity->v.velocity  = Vector(0, 0, 0);
		pEntity->v.nextthink = gpGlobals->time;
	}

	// ---------------------------------------------------------------- tank
	if (FStrEq(STRING(pEntity->v.classname), "ntf_monster_tank")
	    && !FStrEq(STRING(pOther->v.classname), "worldspawn"))
	{
		// 000f6487: the binary does `return (unsigned char)NTF_TankTouch(...)`.
		// NTF_TankTouch is declared bool in the 1.9 sources but never sets eax
		// on any path -- it falls off the end -- so the byte returned there is
		// whatever its last callee left behind.  ntf_monsters.h declares it
		// void, which is the honest shape; the UB is not reproduced and the
		// "not handled" answer is returned instead.
		NTF_TankTouch(pEntity, pOther);
		return 0;
	}

	// ------------------------------------------------------- map weapon pickup
	if (FStrEq(STRING(pEntity->v.classname), "ntf_item_weapon")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && NTF_MapWeaponTouch(pEntity, pOther))
	{
		return 1;
	}

	// ------------------------------------------------------------- restock
	if (FStrEq(STRING(pEntity->v.classname), "ntf_restock")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && NTF_RestockTouch(pEntity, pOther))
	{
		return 1;
	}

	// ----------------------------------------------------------- weapon box
	if (FStrEq(STRING(pEntity->v.classname), "info_tfgoal")
	    && FStrEq(STRING(pOther->v.classname), "player")
	    && FStrEq(STRING(pEntity->v.netname), "ntf_item_weaponbox")
	    && FNeoFlagged(pEntity, 3)
	    && NTF_WeaponBoxTouch(pEntity, pOther))
	{
		return 1;
	}

	return 0;
}
