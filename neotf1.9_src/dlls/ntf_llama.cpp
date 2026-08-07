//
// ntf_llama.cpp -- NeoTF 1.9.0 llama cage / torture, and the four deployables
//                  that had no other home (SAM launcher, beam ladder, mortar
//                  missile, recon remote).
//
// Ported from neotf1.9_bin/dlls/NeoTF_i486.so (ELF32, not stripped, GCC 2.95).
// Every function carries the virtual address it was read at, and every
// non-obvious branch carries the VA of the x87 compare it came from.
//
// Conventions used while reading the Hex-Rays output:
//   * edict_t* + 128 == &edict->v, so a decompiled "a1 + 136" is v.origin.x
//     and "a1 + 788" is v.euser1.  A double-deref "*(x + N)" is already a
//     pev offset.
//   * unk_6F0Cxx are indirect calls through g_engfuncs; the table base is
//     006F0B40, which pins unk_6F0C5C == pfnIndexOfEdict (ENTINDEX),
//     unk_6F0C58 == pfnEntOffsetOfPEntity (OFFSET), unk_6F0C54 ==
//     pfnPEntityOfEntOffset (ENT), unk_6F0BF8 == pfnMessageBegin,
//     unk_6F0BB4 == pfnEmitSound, unk_6F0C94 == pfnGetAttachment.
//   * float comparison polarity was taken from the x87 status-word mask in
//     the DISASSEMBLY, not from Hex-Rays' rendering:
//         and ah,45h + cmp ah,1  + je  == '<'
//         and ah,45h + cmp ah,40h+ je  == '=='
//         and ah,45h             + je  == '>'
//         and ah,05h             + je  == '>='
//         and ah,45h + dec ah + cmp ah,40h + jnb == NOT ('<' or '==')
//         and ah,44h + xor ah,40h+ jne == '!='
//   * every float literal was read out of .rodata by VA; the VAs are quoted.
//   * per-entity state array fields are named against the structs in neotf.h.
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
#include "ntf_admin.h"
#include "ntf_anim.h"
#include "ntf_monsters.h"
#include "ntf_multigun.h"
#include "ntf_specials.h"

// ---------------------------------------------------------------------------
// Helpers that live in translation units whose headers do not declare them.
// The mangled name in the 1.9 binary is quoted beside each one.
// ---------------------------------------------------------------------------
extern void NeoTFLlamaRestore(edict_t *pEntity, bool bKill);   // 00090e80 NeoTFLlamaRestore__FP7edict_sb
extern void NeoTFMakeCivilian(edict_t *pEntity);               // 00090dc4 NeoTFMakeCivilian__FP7edict_s
extern void NeoTFDisplayRemoteAmmo(edict_t *pEntity, int iAdd);// 0008da64 NeoTFDisplayRemoteAmmo__FP7edict_si

// ---------------------------------------------------------------------------
// TFC_Classes @ .data 0014D7C0 is a 5-field-per-class record
// { cmd, DisplayName, alias, maxArmour, maxHealth }.  The port's TFC_Classes[]
// in ntf_admin.cpp committed to a flat const char*[] and dropped the two
// trailing floats to NULL, so the mortar's armour reward cannot read them from
// there.  These are the maxArmour floats read straight out of .rodata at
// 0014D7CC + 20*classnumber, which is exactly what NeoTFMortarMissileDeploy
// indexes at 000B739x.
// ---------------------------------------------------------------------------
static const float g_flClassMaxArmour[12] =
{
      0.0f,   //  0 observer   0014D7CC
     50.0f,   //  1 scout      0014D7E0
     50.0f,   //  2 sniper     0014D7F4
    200.0f,   //  3 soldier    0014D808
    120.0f,   //  4 demoman    0014D81C
    100.0f,   //  5 medic      0014D830
    300.0f,   //  6 hwguy      0014D844
    150.0f,   //  7 pyro       0014D858
    100.0f,   //  8 spy        0014D86C
     50.0f,   //  9 engineer   0014D880
      0.0f,   // 10 randompc   0014D894
      0.0f    // 11 civilian   0014D8A8
};

// side @ .data 0014D168, initialised to 1.0.  NeoTFRemoteDeploy flips its sign
// on every aircraft missile so the pair alternate left/right off the fuselage.
// GCC renamed it "side_1093" because it is a file-static.
static float g_flRemoteSide = 1.0f;

// ---------------------------------------------------------------------------
// The binary spells "CBaseEntity::Instance(e)->pev->pContainingEntity" out in
// full at every llama ClientPrint site (0008E3C5, 0008E400, 0008E4F1,
// 0008E580, 0008FC30).  Instance() falls back to ENT(0) when the edict is
// NULL, but then dereferences pvPrivateData without checking it -- that is the
// crash the NULL test below guards.  GUARD ADDED, not in the binary.
// ---------------------------------------------------------------------------
static edict_t *NTF_LlamaTalkTarget(edict_t *pEdict)
{
	CBaseEntity *pEnt = CBaseEntity::Instance(pEdict);

	if(!pEnt || !pEnt->pev)
		return NULL;

	return ENT(pEnt->pev);
}


//=============================================================================
//  CAGE TORTURE
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFCageTorture1 @ 00090900
//
// Concussion torture.  ntf_cage_torture1 is clamped into 0..255 (the cvar is
// rewritten when it is out of range), sent as the Concuss message, and when it
// is non-zero a Damage message is faked on top so the victim's HUD flashes.
//-----------------------------------------------------------------------------
void NeoTFCageTorture1(edict_t *pEntity)
{
	float	flAmount;

	if(NeoTFClientDisconnected(pEntity))								// 0009090F
		return;
	if(!strcmp(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))			// 0009093A
		return;
	if(FNullEnt(pEntity))												// 00090954  pEntity == NULL || OFFSET(pEntity) == 0
		return;

	// 0009097C: the cvar is truncated to int, then converted back to float.
	flAmount = (float)(int)CVAR_GET_FLOAT("ntf_cage_torture1");

	if(flAmount > 255.0)												// 000909A6 fcomp 136D2C(255.0), and ah,45h, jnz -> '>'
	{
		CVAR_SET_FLOAT("ntf_cage_torture1", 255.0);
		flAmount = 255.0;
	}
	if(flAmount < 0.0)													// 000909D6 fldz/fcom, and ah,45h, jnz -> 0.0 > flAmount
	{
		CVAR_SET_FLOAT("ntf_cage_torture1", 0.0);
		flAmount = 0.0;
	}

	MESSAGE_BEGIN(MSG_ONE, ntfMsgIdConcuss, NULL, pEntity);				// 00090A13
	if(flAmount > 0.0)													// 00090A1A cmp ah,1 -> 0.0 < flAmount
		WRITE_BYTE((int)flAmount);
	else
		WRITE_BYTE(0);
	MESSAGE_END();

	if(flAmount > 0.0)													// 00090A68 cmp ah,1 -> 0.0 < flAmount
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity);			// 00090A89
		WRITE_BYTE((int)pEntity->v.armorvalue);							// 00090A8B  edict+23Ch
		WRITE_BYTE((int)pEntity->v.health);								// 00090ABB  edict+1E0h
		WRITE_LONG(512);
		WRITE_COORD(0);
		WRITE_COORD(0);
		WRITE_COORD(0);
		MESSAGE_END();
	}
}


//-----------------------------------------------------------------------------
// NeoTFCageTorture2 @ 00090B34
//
// FOV torture: a random fov between 0 and 170 is forced on the caged player
// while ntf_cage_torture2 is on, and fov 0 (restore) when it is off.
//-----------------------------------------------------------------------------
void NeoTFCageTorture2(edict_t *pEntity)
{
	char	szCmd[32];
	int		iFov;

	if(NeoTFClientDisconnected(pEntity))								// 00090B43
		return;
	if(!strcmp(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))			// 00090B6E
		return;
	if(FNullEnt(pEntity))												// 00090B88
		return;

	iFov = RANDOM_LONG(0, 170);											// 00090BAE

	if((int)CVAR_GET_FLOAT("ntf_cage_torture2"))						// 00090BBF
	{
		sprintf(szCmd, "fov %d;", iFov);
		NeoTFExecClientCommand(pEntity, szCmd);
	}
	else
	{
		NeoTFExecClientCommand(pEntity, "fov 0;");
	}
}


//-----------------------------------------------------------------------------
// NeoTFCageTorture3 @ 00090C1C
//
// Drops an invisible tf_gl_grenade renamed to "ntf_llamacage_parole" on the
// victim's head (36 units up, or right on top of him while he is ducking) with
// 10 damage.  NeoTFLLamaCageThink is what actually detonates it.
//-----------------------------------------------------------------------------
void NeoTFCageTorture3(edict_t *pEntity)
{
	edict_t	*pGren;
	int		 iUp;

	if(NeoTFClientDisconnected(pEntity))								// 00090C2C
		return;
	if(!strcmp(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))			// 00090C57
		return;
	if(FNullEnt(pEntity))												// 00090C71
		return;
	if(!(int)CVAR_GET_FLOAT("ntf_cage_torture3"))						// 00090C9E
		return;

	iUp   = 36;															// 00090C99
	pGren = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));			// 00090CE0
	m_DispatchSpawn(pGren);

	if(pEntity->v.flags & FL_DUCKING)									// 00090CED  edict+225h & 0x40
		iUp = 0;

	pGren->v.origin    = pEntity->v.origin + Vector(0, 0, (float)iUp);
	pGren->v.velocity  = g_vecZero;										// 00090D69 edict+0A0h..0A8h
	pGren->v.owner     = pEntity;										// 00090D87
	pGren->v.effects  |= EF_NODRAW;										// 00090D8D edict+198h |= 0x80
	pGren->v.dmg       = 10.0;											// 00090D99 136D40
	pGren->v.nextthink = gpGlobals->time;								// 00090DA7
	pGren->v.classname = MAKE_STRING("ntf_llamacage_parole");			// 00090DB3
}


//=============================================================================
//  ANIM-TEST TURRET AIMING
//=============================================================================

//-----------------------------------------------------------------------------
// NTF_MoveTestTuret @ 000CAD28
//
// Slews the test turret's two bone controllers towards its goal angles.
// pev->vuser1 is the goal (x = pitch, y = yaw), pev->vuser2 is the current
// aim.  pev->ideal_yaw is the per-tick yaw acceleration and pev->yaw_speed the
// accumulated speed.  Returns true if anything moved this tick.
//-----------------------------------------------------------------------------
bool NTF_MoveTestTuret(edict_t *pEntity)
{
	entvars_t	*pev = &pEntity->v;
	int			 bMoved = 0;
	float		 flDir;
	float		 flNew;
	float		 flDiff;

	// ---- pitch ------------------------------------------------------------
	if(pev->vuser1.x != pev->vuser2.x)									// 000CAD40 fucom/cmp ah,40h/jz -> '=='
	{
		flDir = -1.0;													// 000CAD50 13E004 == -1.0
		if(pev->vuser1.x > pev->vuser2.x)								// 000CAD58 and ah,45h/jnz -> '>'
			flDir = 1.0;

		flNew = pev->vuser2.x + pev->yaw_speed * 0.1 * flDir;			// 000CAD67 13E008 == 0.1 (double)
		pev->vuser2.x = flNew;

		if(flDir == 1.0)												// 000CAD87 and ah,44h/xor ah,40h/jnz -> '!='
		{
			if(flNew > pev->vuser1.x)									// 000CAD95 and ah,45h/jnz -> '>'
				pev->vuser2.x = pev->vuser1.x;
		}
		else
		{
			if(flNew < pev->vuser1.x)									// 000CADA0 cmp ah,1 -> '<'
				pev->vuser2.x = pev->vuser1.x;
		}

		NTF_SetController(pEntity, 1, -pev->vuser2.x);					// 000CADCA
		bMoved = 1;
	}

	// ---- yaw --------------------------------------------------------------
	if(pev->vuser1.y != pev->vuser2.y)									// 000CADEB fucom/cmp ah,40h/jz -> '=='
	{
		flDir = -1.0;													// 000CADFB
		if(pev->vuser1.y > pev->vuser2.y)								// 000CAE03 and ah,45h/jnz -> '>'
			flDir = 1.0;

		flDiff = (float)fabs((double)(pev->vuser1.y - pev->vuser2.y));	// 000CAE12 fsubrp / fabs
		if(flDiff > 180.0)												// 000CAE18 13E010 == 180.0, '>'
		{
			flDiff = 360.0 - flDiff;									// 13E014 == 360.0
			flDir  = -flDir;
		}

		if(flDiff > 30.0)												// 000CAE31 13E018 == 30.0, '>'
		{
			// 000CAE3E: accelerate only while below ideal_yaw * 10
			if(pev->yaw_speed < pev->ideal_yaw * 10.0)					// 000CAE52 cmp ah,1 -> '<'  (13E01C == 10.0)
				pev->yaw_speed = pev->ideal_yaw + pev->yaw_speed;
		}
		else
		{
			if(pev->yaw_speed > 45.0)									// 000CAE76 13E020 == 45.0, '>'
				pev->yaw_speed = pev->yaw_speed - pev->ideal_yaw;
			else
				pev->yaw_speed = pev->yaw_speed + pev->ideal_yaw;
		}

		flNew = pev->vuser2.y + flDir * (pev->yaw_speed * 0.1);			// 000CAE9C
		pev->vuser2.y = flNew;

		if(flNew < 0.0)													// 000CAEC2 cmp ah,1 -> '<'
			pev->vuser2.y = flNew + 360.0;
		else if(360.0 <= flNew)											// 000CAED8 dec ah/cmp ah,40h/jnb -> NOT('>' | unordered)
			pev->vuser2.y = flNew - 360.0;

		if(pev->ideal_yaw * 0.05 > flDiff)								// 000CAEFA 13E028 == 0.05 (double), '>'
			pev->vuser2.y = pev->vuser1.y;

		NTF_SetController(pEntity, 0, pev->vuser2.y - pev->angles.y);	// 000CAF33
		bMoved = 1;
	}
	else
	{
		if(!bMoved)														// 000CAF45
			pev->yaw_speed = pev->ideal_yaw;
	}

	return bMoved != 0;
}


//=============================================================================
//  LLAMA CAGE
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFCageLlama @ 0008E240
//
// Teleports pEntity into pCage and books him into one of the cage's three
// prisoner slots (pev->euser2/3/4; euser1 is the cage's builder).  When all
// three are full every existing prisoner is released first.
//-----------------------------------------------------------------------------
void NeoTFCageLlama(edict_t *pEntity, CBaseEntity *pCage)
{
	entvars_t	*pevCage;
	edict_t		*pTalk;

	if(pEntity->v.playerclass == 1)										// 0008E24C  scout
		UTIL_KillEntityByOwner(pEntity, 5, "ntf_teleporter");

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);			// 0008E275
	WRITE_BYTE(TE_TELEPORT);
	WRITE_COORD(pEntity->v.origin.x);
	WRITE_COORD(pEntity->v.origin.y);
	WRITE_COORD(pEntity->v.origin.z);
	MESSAGE_END();

	pEntity->v.origin.x = pCage->pev->origin.x;							// 0008E2DA
	pEntity->v.origin.y = pCage->pev->origin.y;
	pEntity->v.origin.z = pCage->pev->origin.z + 40;					// 0008E2F3

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);			// 0008E314
	WRITE_BYTE(TE_TELEPORT);
	WRITE_COORD(pEntity->v.origin.x);
	WRITE_COORD(pEntity->v.origin.y);
	WRITE_COORD(pEntity->v.origin.z);
	MESSAGE_END();

	// 0008E374: the binary evaluates CBaseEntity::Instance(pEntity) here and
	// throws the result away.  Kept because it can call ENT(0) into the engine.
	(void)CBaseEntity::Instance(pEntity);

	pevCage = pCage->pev;

	if(pevCage->euser1 == pEntity)										// 0008E38E
	{
		// 0008E3C5 -- caged yourself.
		pTalk = NTF_LlamaTalkTarget(pevCage->euser1);
		if(pTalk)
			ClientPrint(pTalk, HUD_PRINTTALK, "> You have caged yourself.\n");
		return;
	}

	if(pevCage->euser2 == pEntity || pevCage->euser3 == pEntity			// 0008E396 .. 0008E3B5
	|| pevCage->euser4 == pEntity)
	{
		// 0008E400 -- already in one of this cage's slots.
		pTalk = NTF_LlamaTalkTarget(pevCage->euser1);
		if(pTalk)
			ClientPrint(pTalk, HUD_PRINTTALK, "> This Player already llamafied.\n");
		return;
	}

	// ---- 0008E447: book him in ---------------------------------------------
	if(!pevCage->euser2)
	{
		pevCage->euser2 = pEntity;										// 0008E44B
	}
	else if(!pevCage->euser3)
	{
		pevCage->euser3 = pEntity;										// 0008E45A
	}
	else if(!pevCage->euser4)
	{
		pevCage->euser4 = pEntity;										// 0008E469
	}
	else
	{
		// 0008E474: all three slots taken -- release everybody, then take
		// slot 2 for the newcomer.
		NeoTFLlamaRestore(pevCage->euser2, true);
		NeoTFLlamaRestore(pCage->pev->euser3, true);
		NeoTFLlamaRestore(pCage->pev->euser4, true);

		pCage->pev->euser2 = NULL;
		pCage->pev->euser3 = NULL;
		pCage->pev->euser4 = NULL;
		pCage->pev->euser2 = pEntity;

		pTalk = NTF_LlamaTalkTarget(pCage->pev->euser1);				// 0008E4F1
		if(pTalk)
		{
			ClientPrint(pTalk, HUD_PRINTTALK, "> ALERT: max # of llamafied Players exceeded\n");
			ClientPrint(pTalk, HUD_PRINTTALK, "> restoring current llamafied Players functions\n");
			ClientPrint(pTalk, HUD_PRINTTALK, "> and llamafying this new Llama.\n");
		}
	}

	pTalk = NTF_LlamaTalkTarget(pEntity);								// 0008E57E
	if(pTalk)
	{
		ClientPrint(pTalk, HUD_PRINTTALK, "> You have been Caged...don't drop the soap.\n");
		ClientPrint(pTalk, HUD_PRINTTALK, "> You = LLAMA. Some TFC + NeoTF commands \n");
		ClientPrint(pTalk, HUD_PRINTTALK, "> of yours will be blocked while this cage exists .\n");
	}

	NeoTFMakeCivilian(pEntity);											// 0008E611
	EntTimes[ENTINDEX(pEntity)].LlamaTime = gpGlobals->time;				// 0008E632  EntTimes+98h
}


//-----------------------------------------------------------------------------
// NeoTFLLamaCageBuild @ 0008E644
//
// The whole llama-cage command group, dispatched off Cmd_Argv(0):
//   llamacage / llamacage2..4   build a cage of that type
//   detspecialcage             blow up every cage you own
//   cageme / cageme2..4        cage yourself in the first cage of that type
//   unllamacage <player>       release one prisoner
//   llamafy / llamafy2..4      cage whoever you are aiming at
// Returns true whenever the word was one of the above (so the caller swallows
// the command) -- with one quirk: the "no such player" arm of unllamacage
// returns FALSE (0008F907 jumps to the "xor eax,eax" epilogue).
//-----------------------------------------------------------------------------
bool NeoTFLLamaCageBuild(edict_t *pEntity)
{
	char			 szCage[64];
	char			 szMsg[128];
	TraceResult		 tr;
	Vector			 vecSrc, vecDir, vecEnd;
	CBaseEntity		*pCEnt;
	edict_t			*pCage;
	edict_t			*pGren;
	edict_t			*pTalk;
	edict_t			*pTarget;
	int				 iType;
	int				 iArmor;
	int				 iMax;
	int				 i;
	float			 flYaw;

	iMax = (int)CVAR_GET_FLOAT("ntf_max_cages");						// 0008E712 (recomputed at each gate, as in the binary)

	// =======================================================================
	//  llamacage / llamacage2 / llamacage3 / llamacage4  --  build
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "llamacage")  || !strcmp(Cmd_Argv(0), "llamacage2")
	||  !strcmp(Cmd_Argv(0), "llamacage3") || !strcmp(Cmd_Argv(0), "llamacage4"))
	&& pEntity->v.deadflag == 0											// 0008E6DF
	&& EntInfo[ENTINDEX(pEntity)].UsedCages < iMax)						// 0008E733 jge -> bail
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008E748
			return true;
		if(NeoTFNoBuild(pEntity))										// 0008E75F
			return true;

		iType = 0;
		if(!strcmp(Cmd_Argv(0), "llamacage"))							// 0008E785
		{
			strcpy(szCage, "ntf_llamacage");
			iType = 0;
		}
		else if(!strcmp(Cmd_Argv(0), "llamacage2"))
		{
			strcpy(szCage, "ntf_llamacage2");
			iType = 2;
		}
		else if(!strcmp(Cmd_Argv(0), "llamacage3"))
		{
			strcpy(szCage, "ntf_llamacage3");
			iType = 3;
		}
		else if(!strcmp(Cmd_Argv(0), "llamacage4"))
		{
			strcpy(szCage, "ntf_llamacage4");
			iType = 4;
		}

		// 0008E885: trace 64 units along the flat forward vector.
		vecSrc = pEntity->v.origin;
		vecDir = Vector(gpGlobals->v_forward.x * 64,					// 136BB8 == 64.0
						gpGlobals->v_forward.y * 64,
						0);
		vecEnd = Vector(vecDir.x + vecSrc.x, vecDir.y + vecSrc.y, vecSrc.z);

		UTIL_MakeVectors(pEntity->v.v_angle);							// 0008E941
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)										// 0008E96E and ah,44h/xor 40h/jnz -> '!='
			return true;

		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))			// 0008E9C2 (136BBC == 32.0)
			return true;

		iArmor = (int)CVAR_GET_FLOAT("ntf_cage_armor");					// 0008E9DF
		if(iArmor <= 4)													// 0008E9FF jg
		{
			CVAR_SET_FLOAT("ntf_cage_armor", 5.0);						// 136BC0 == 5.0
			iArmor = 5;
		}

		if((float)iArmor > pEntity->v.armorvalue)						// 0008EA36 dec ah/cmp ah,40h/jnb -> NOT('<' | '==')
		{
			// 0008EFB0
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return true;
		}

		UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"ntf_built_llamacage%d\"\n",
					   STRING(pEntity->v.netname),
					   GETPLAYERUSERID(pEntity),
					   (*g_engfuncs.pfnGetPlayerAuthId)(pEntity),
					   NeoTFGetTeamName(pEntity->v.team),
					   iType);											// 0008EAAB

		pEntity->v.armorvalue = pEntity->v.armorvalue - (float)iArmor;	// 0008EAB3
		EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/building.wav",
						1.0, 0.8, 0, 100);								// 0008EAED (136BC4 == 0.8)

		pCage = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));			// 0008EB0C
		m_DispatchSpawn(pCage);

		pCage->v.origin   = tr.vecEndPos;								// 0008EB19
		pCage->v.angles.x = pEntity->v.v_angle.x;						// 0008EB37
		pCage->v.angles.y = pEntity->v.v_angle.y;
		flYaw             = pCage->v.angles.y + 180.0;					// 136BC8 == 180.0
		pCage->v.angles.x = 0;
		pCage->v.angles.z = pEntity->v.v_angle.z;
		pCage->v.angles.z = 0;
		pCage->v.angles.y = flYaw;
		if(flYaw >= 360.0)												// 0008EB84 and ah,05h/jnz -> '>='  (136BCC == 360.0)
			pCage->v.angles.z = -360.0;									// 136C08 == -360.0

		UTIL_MakeVectors(pEntity->v.v_angle);							// 0008EBA7

		pCage->v.velocity   = g_vecZero;								// 0008EBD0
		pCage->v.euser1     = pEntity;									// 0008EBF6
		pCage->v.euser2     = NULL;
		pCage->v.euser3     = NULL;
		pCage->v.euser4     = NULL;
		pCage->v.takedamage = 1.0;										// 0008EC28  DAMAGE_YES
		pCage->v.fuser1     = gpGlobals->time + 10.0;					// 136BD0 == 10.0 (double)
		pCage->v.movetype   = MOVETYPE_TOSS;							// 0008EC38  6
		pCage->v.solid      = SOLID_BBOX;								// 0008EC42  2
		pCage->v.max_health = 1000000.0;								// 136BD8
		pCage->v.health     = 1000000.0;
		pCage->v.gravity    = 0.1;										// 136BDC
		pCage->v.team       = pEntity->v.team;							// 0008EC70

		SET_MODEL(pCage, "models/neotf/neo_cage.mdl");					// 0008EC81
		NEOFLAG(pCage, 3);												// 0008EC89

		pCage->v.colormap = NTF_GetTeamColormap(pEntity->v.team);		// 0008ECA6
		NeoTFSetEntKeyValue(pCage, "team_no", UTIL_dtos1(pEntity->v.team));

		UTIL_SetSize(VARS(pCage), Vector(-36, -36, 0), Vector(36, 36, 36));	// 0008ED10 (136BE0/136BE4)
		pCage->v.classname = MAKE_STRING("ntf_llamacage");				// 0008ED29
		pCage->v.body      = 0;											// 0008ED2F
		pCage->v.iuser1    = 0;											// 0008ED39

		switch(iType)
		{
		case 2:															// 0008ED52
			UTIL_SetSize(VARS(pCage), Vector(-50, -50, -150), Vector(36, 36, 36));
			pCage->v.classname = MAKE_STRING("ntf_llamacage2");
			pCage->v.body      = 1;
			pCage->v.iuser1    = 2;
			break;
		case 3:															// 0008EDCB
			UTIL_SetSize(VARS(pCage), Vector(-72, -72, -500), Vector(36, 36, 36));
			pCage->v.classname = MAKE_STRING("ntf_llamacage3");
			pCage->v.body      = 2;
			pCage->v.iuser1    = 3;
			break;
		case 4:															// 0008EE41
			UTIL_SetSize(VARS(pCage), Vector(-72, -72, -1000), Vector(36, 36, 36));
			pCage->v.classname = MAKE_STRING("ntf_llamacage4");
			pCage->v.body      = 2;
			pCage->v.iuser1    = 4;
			break;
		}

		pCage->v.nextthink = gpGlobals->time;							// 0008EEB5

		if(pCage->v.flags & FL_ONGROUND)								// 0008EEBD  edict+225h & 0x02
			pCage->v.vuser1 = pCage->v.origin + Vector(0, 0, 40);		// 136BFC == 40.0
		else
			pCage->v.vuser1 = pCage->v.origin;							// 0008EF40

		pCage->v.vuser2 = pCage->v.origin;								// 0008EF64

		EntInfo[ENTINDEX(pEntity)].UsedCages++;							// 0008EFA0
		return true;
	}

	// =======================================================================
	//  llamacage* while already at the cap
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "llamacage")  || !strcmp(Cmd_Argv(0), "llamacage2")
	||  !strcmp(Cmd_Argv(0), "llamacage3") || !strcmp(Cmd_Argv(0), "llamacage4"))
	&& pEntity->v.deadflag == 0											// 0008F066
	&& EntInfo[ENTINDEX(pEntity)].UsedCages >= iMax)					// 0008F0BA jl -> fall through
	{
		if(NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008F0CB
			NeoTFNoSpamTalkEntity(pEntity, "> You have enough llama Cages.\n");
		return true;
	}

	// =======================================================================
	//  detspecialcage  --  blow every cage this player owns
	// =======================================================================
	if(!strcmp(Cmd_Argv(0), "detspecialcage"))							// 0008F108
	{
		bool	bEmpty;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008F121
			return true;

		pCEnt = NULL;
		EntInfo[ENTINDEX(pEntity)].UsedCages = 0;						// 0008F14A
		bEmpty = false;													// 0008F155  var_14D

		// 0008F164: the classnames swept are ntf_llamacage, ntf_llamacage1,
		// ntf_llamacage2, ntf_llamacage3, ntf_llamacage4 -- yes, including the
		// "1" form, which no build path ever produces.
		for(i = 0; i <= 4; i++)
		{
			if(i)
				sprintf(szCage, "ntf_llamacage%d", i);
			else
				strcpy(szCage, "ntf_llamacage");

			while((pCEnt = UTIL_FindEntityByClassname(pCEnt, szCage)) != NULL)
			{
				if(pCEnt->pev->euser1 != pEntity)						// 0008F1C5
					continue;

				UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"ntf_destroyed_llamacage\" (type \"%s\")\n",
							   STRING(pEntity->v.netname),
							   GETPLAYERUSERID(pEntity),
							   (*g_engfuncs.pfnGetPlayerAuthId)(pEntity),
							   NeoTFGetTeamName(pEntity->v.team),
							   szCage);									// 0008F227

				// 0008F231: all three prisoner slots empty -> the cage was
				// unused, so the "grenade" gets negative damage (a no-op) and
				// nobody nearby is hurt.  The flag is sticky across cages,
				// exactly as in the binary.
				if(FNullEnt(pCEnt->pev->euser2)
				&& FNullEnt(pCEnt->pev->euser3)
				&& FNullEnt(pCEnt->pev->euser4))
					bEmpty = true;

				pGren = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));	// 0008F2CB
				m_DispatchSpawn(pGren);

				pGren->v.origin   = pCEnt->pev->origin;					// 0008F2DD
				pGren->v.velocity = g_vecZero;							// 0008F31C
				pGren->v.dmg      = bEmpty ? -5.0f : 100.0f;			// 0008F33A (136C00 / 136C04)
				pGren->v.owner    = pEntity;							// 0008F365
				pGren->v.effects |= EF_NODRAW;							// 0008F36B
				pGren->v.nextthink = gpGlobals->time;					// 0008F379
				pGren->v.classname = MAKE_STRING("ntf_llamacage_parole");	// 0008F385

				if(pCEnt->pev->euser2)									// 0008F38D
				{
					NeoTFLlamaRestore(pCEnt->pev->euser2, false);
					pCEnt->pev->euser2 = NULL;
				}
				if(pCEnt->pev->euser3)									// 0008F3BC
				{
					NeoTFLlamaRestore(pCEnt->pev->euser3, false);
					pCEnt->pev->euser3 = NULL;
				}
				if(pCEnt->pev->euser4)									// 0008F3ED
				{
					NeoTFLlamaRestore(pCEnt->pev->euser4, false);
					pCEnt->pev->euser4 = NULL;
				}

				pCEnt->pev->flags |= FL_KILLME;							// 0008F420 pev+1A7h |= 0x40

				MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);		// 0008F434 (MSG_PAS with a NULL origin -- as shipped)
				WRITE_BYTE(100);
				WRITE_COORD(pGren->v.origin.x);
				WRITE_COORD(pGren->v.origin.y);
				WRITE_COORD(pGren->v.origin.z);
				WRITE_SHORT(precached_models[PMDL_EXIT1]);				// 0008F48A precached_models+48h
				WRITE_SHORT(0);
				MESSAGE_END();

				NeoTFTalkEntity(pEntity, "> Your llama cage was destroyed.\n");
			}
		}
		return true;
	}

	// =======================================================================
	//  cageme / cageme2 / cageme3 / cageme4
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "cageme")  || !strcmp(Cmd_Argv(0), "cageme2")
	||  !strcmp(Cmd_Argv(0), "cageme3") || !strcmp(Cmd_Argv(0), "cageme4"))
	&& pEntity->v.deadflag == 0)										// 0008F581
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008F594
			return true;

		if(!strcmp(Cmd_Argv(0), "cageme"))								// 0008F5BA
			strcpy(szCage, "ntf_llamacage");
		else if(!strcmp(Cmd_Argv(0), "cageme2"))
			strcpy(szCage, "ntf_llamacage2");
		else if(!strcmp(Cmd_Argv(0), "cageme3"))
			strcpy(szCage, "ntf_llamacage3");
		else if(!strcmp(Cmd_Argv(0), "cageme4"))
			strcpy(szCage, "ntf_llamacage4");
		else
			return true;												// 0008F680

		pCEnt = UTIL_FindEntityByClassname((CBaseEntity *)NULL, szCage);	// 0008F6A8
		if(pCEnt)
		{
			NeoTFLogCommand(pEntity, "ntf_cageme");						// 0008F6C6
			NeoTFCageLlama(pEntity, pCEnt);								// 0008F6D3
		}
		return true;
	}

	// =======================================================================
	//  unllamacage <player>
	// =======================================================================
	if(ComW("unllamacage") && Cmd_Argc() == 2)							// 0008F6E8 / 0008F6F8
	{
		bool	bDone;
		bool	bOwner;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008F70F
			return true;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));							// 0008F72D
		if(!pTarget)
		{
			// 0008F8F6 -- this is the one arm that returns FALSE (0008F907
			// jumps to the "xor eax,eax" epilogue rather than the "mov eax,1"
			// one).  Reproduced deliberately.
			NeoTFTalkEntity(pEntity, "ERROR: Could not find matching Player.\n");
			return false;
		}

		pCEnt  = NULL;
		bDone  = false;													// var_14E
		bOwner = false;													// var_14F

		for(i = 0; i <= 4 && !bDone; i++)								// 0008F760 / 0008F886
		{
			if(i)
				sprintf(szCage, "ntf_llamacage%d", i);
			else
				strcpy(szCage, "ntf_llamacage");

			while((pCEnt = UTIL_FindEntityByClassname(pCEnt, szCage)) != NULL)
			{
				if(pCEnt->pev->euser1 == pTarget)						// 0008F7C2
				{
					bDone  = true;
					bOwner = true;
				}
				else if(pCEnt->pev->euser2 == pTarget)					// 0008F7E0
				{
					NeoTFLlamaRestore(pTarget, true);
					pCEnt->pev->euser2 = NULL;
					bDone = true;
				}
				else if(pCEnt->pev->euser3 == pTarget)					// 0008F805
				{
					NeoTFLlamaRestore(pTarget, true);
					pCEnt->pev->euser3 = NULL;
					bDone = true;
				}
				else if(pCEnt->pev->euser4 == pTarget)					// 0008F830
				{
					NeoTFLlamaRestore(pTarget, true);
					pCEnt->pev->euser4 = NULL;
					bDone = true;
				}

				if(bDone)												// 0008F85D
					break;
			}
		}

		if(bOwner)														// 0008F8A0 / 0008F8C0
		{
			NeoTFTalkEntity(pEntity, "> Cage owners can detonate their cages to get out.\n");
			return true;
		}
		if(bDone)
		{
			NeoTFLogTriggerCommand(pEntity, "ntf_unllamacage", pTarget);	// 0008F8B6
			return true;
		}

		NeoTFTalkEntity(pEntity, "ERROR: This Player has not been caged.\n");	// 0008F8E0
		return true;
	}

	// =======================================================================
	//  llamafy / llamafy2 / llamafy3 / llamafy4  --  cage whoever you aim at
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "llamafy")  || !strcmp(Cmd_Argv(0), "llamafy2")
	||  !strcmp(Cmd_Argv(0), "llamafy3") || !strcmp(Cmd_Argv(0), "llamafy4"))
	&& pEntity->v.deadflag == 0)										// 0008F99F
	{
		CBaseEntity	*pPlayer;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACAGE))					// 0008F9B2
			return true;

		vecSrc = pEntity->v.origin + pEntity->v.view_ofs;				// 0008F9C8
		vecEnd = vecSrc + gpGlobals->v_forward * 8192;					// 136C0C == 8192.0

		pPlayer = NULL;
		for(;;)															// 0008FCB5
		{
			pPlayer = UTIL_FindEntityByClassname(pPlayer, "player");
			if(!pPlayer)
				return true;

			UTIL_MakeVectors(pEntity->v.v_angle);						// 0008FABD
			UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

			if(tr.pHit == ENT(pPlayer->pev))							// 0008FAF0
				break;
		}

		if(!strcmp(Cmd_Argv(0), "llamafy"))								// 0008FB12
			strcpy(szCage, "ntf_llamacage");
		else if(!strcmp(Cmd_Argv(0), "llamafy2"))
			strcpy(szCage, "ntf_llamacage2");
		else if(!strcmp(Cmd_Argv(0), "llamafy3"))
			strcpy(szCage, "ntf_llamacage3");
		else if(!strcmp(Cmd_Argv(0), "llamafy4"))
			strcpy(szCage, "ntf_llamacage4");
		else
			return true;												// 0008FBD4

		pCEnt = UTIL_FindEntityByClassname((CBaseEntity *)NULL, szCage);	// 0008FC9E
		if(pCEnt)
		{
			pTarget = ENT(pPlayer->pev);								// 0008FC05

			if(EntTimes[ENTINDEX(pTarget)].LlamaTime == 0.0)			// 0008FC24 cmp ah,40h -> '=='
			{
				NeoTFLogTriggerCommand(pEntity, "ntf_llamafy", pTarget);	// 0008FC84
				NeoTFCageLlama(pTarget, pCEnt);
			}
			else
			{
				pTalk = NTF_LlamaTalkTarget(pEntity);					// 0008FC30
				if(pTalk)
					ClientPrint(pTalk, HUD_PRINTTALK, "> ABORTED: This player already llamafied.\n");
			}
		}
		return true;
	}

	return false;														// 0008FCD5
}


//=============================================================================
//  S.A.M. LAUNCHER
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFDeploySAMLauncher @ 000B3AF0
//
//   buildspecial / samlauncher   build one (or, when you already own one,
//                                print its health once every two seconds)
//   detspecial2                  blow it up
//
// The launcher is two entities: an "ntf_samlauncher" base carrying the state
// (iuser1 = team, fuser1 = ammo, fuser2 = next health report, fuser3 = build
// time) and an "ntf_samlauncher_gun" turret parented to it through euser1.
//-----------------------------------------------------------------------------
void NeoTFDeploySAMLauncher(edict_t *pEntity)
{
	char		 szMsg[128];
	TraceResult	 tr;
	Vector		 vecSrc, vecDir, vecEnd;
	edict_t		*pBase;
	edict_t		*pGun;
	edict_t		*pGren;
	CBaseEntity	*pSam;
	int			 iArmor;
	float		 flYaw;
	float		 flPct;

	// =======================================================================
	//  build
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "buildspecial") || !strcmp(Cmd_Argv(0), "samlauncher"))
	&& EntInfo2[ENTINDEX(pEntity)].UsedSAM <= 0							// 000B3B5D jg -> bail
	&& pEntity->v.deadflag == 0)										// 000B3B6B
	{
		if(NeoTFNoBuild(pEntity))										// 000B3B7C
			return;

		UTIL_MakeVectors(pEntity->v.v_angle);							// 000B3B96
		vecSrc = pEntity->v.origin;
		vecDir = Vector(gpGlobals->v_forward.x * 64,					// 13B368 == 64.0
						gpGlobals->v_forward.y * 64,
						0);
		vecEnd = Vector(vecDir.x + vecSrc.x, vecDir.y + vecSrc.y, vecSrc.z);

		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)										// 000B3C36 and ah,44h/xor 40h/jnz -> '!='
			return;
		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))			// 000B3C78 (13B36C == 32.0)
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_samlauncher_armor", 5.0, 150.0);	// 000B3CA8 (13B374/13B370)

		if((float)iArmor > pEntity->v.armorvalue)						// 000B3CD7 dec ah/cmp ah,40h/jnb
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_inert_S.A.M.Launcher");		// 000B3CF6
		NeoTFAdjustBuildVariables(pEntity);								// 000B3CFF
		pEntity->v.armorvalue = pEntity->v.armorvalue - (float)iArmor;
		EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/building.wav",
						1.0, 0.8, 0, 100);

		// ---- the base ------------------------------------------------------
		pBase = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pBase);

		pBase->v.origin   = pEntity->v.origin;
		pBase->v.angles.x = pEntity->v.v_angle.x;
		pBase->v.angles.y = pEntity->v.v_angle.y;
		flYaw             = pBase->v.angles.y + 180.0;					// 13B37C == 180.0
		pBase->v.angles.x = 0;
		pBase->v.angles.z = pEntity->v.v_angle.z;
		pBase->v.angles.z = 0;
		pBase->v.angles.y = flYaw;
		if(flYaw >= 360.0)												// 000B3DDD and ah,05h/jnz -> '>=' (13B380)
			pBase->v.angles.z = -360.0;									// 13B3C0

		UTIL_MakeVectors(pEntity->v.v_angle);

		// velocity = half the builder's own velocity, plus 256 forward and
		// 128 up, so the base arcs out in front of him.
		pBase->v.velocity = Vector(pEntity->v.velocity.x * 0.5f + gpGlobals->v_forward.x * 256.0f,
								   pEntity->v.velocity.y * 0.5f + gpGlobals->v_forward.y * 256.0f,
								   pEntity->v.velocity.z * 0.5f + gpGlobals->v_forward.z * 256.0f + 128.0f);

		pBase->v.euser1     = pEntity;
		pBase->v.euser2     = NULL;
		pBase->v.euser3     = NULL;
		pBase->v.owner      = pEntity;
		pBase->v.movetype   = MOVETYPE_TOSS;							// 6
		pBase->v.solid      = SOLID_BBOX;								// 2
		pBase->v.takedamage = 1.0;
		pBase->v.max_health = 1000000.0;								// 13B390
		pBase->v.health     = 1000000.0;
		pBase->v.iuser1     = pEntity->v.team;
		pBase->v.iuser2     = 0;
		pBase->v.iuser3     = 0;
		pBase->v.fuser1     = 1000000.0;
		pBase->v.fuser2     = gpGlobals->time + 2.0;					// 13B398 == 2.0 (double)
		pBase->v.fuser3     = gpGlobals->time;
		pBase->v.team       = pEntity->v.team;

		SET_MODEL(pBase, "models/base.mdl");
		NEOFLAG(pBase, 5);

		UTIL_SetSize(VARS(pBase), Vector(-16, -16, 0), Vector(16, 16, 24));	// 13B3A8/13B3A0/13B3A4
		pBase->v.classname = MAKE_STRING("ntf_samlauncher");
		pBase->v.nextthink = gpGlobals->time;
		pBase->v.colormap  = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pBase, "team_no", UTIL_dtos1(pEntity->v.team));

		pBase->v.renderamt  = 200.0;									// 13B3AC
		pBase->v.rendermode = 5;										// kRenderTransAdd
		pBase->v.renderfx   = 19;

		switch(pEntity->v.team)											// 000B4069
		{
		case 1:  pBase->v.rendercolor = Vector(  0,   0, 255); break;
		case 2:  pBase->v.rendercolor = Vector(255,   0,   0); break;
		case 3:  pBase->v.rendercolor = Vector(255, 255,   0); break;
		case 4:  pBase->v.rendercolor = Vector(  0, 255,   0); break;
		default: pBase->v.rendercolor = Vector(255, 255, 255); break;
		}

		// ---- the gun -------------------------------------------------------
		pGun = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pGun);

		pGun->v.origin   = pBase->v.origin;
		pGun->v.origin.z = pBase->v.origin.z - 16.0;					// 13B3A8 == -16.0
		pGun->v.angles.x = pBase->v.v_angle.x;
		pGun->v.angles.y = pBase->v.v_angle.y;
		flYaw            = pGun->v.angles.y + 180.0;
		pGun->v.angles.x = 0;
		pGun->v.angles.z = pBase->v.v_angle.z;
		pGun->v.angles.z = 0;
		pGun->v.angles.y = flYaw;
		if(flYaw >= 360.0)												// 000B41B2
			pGun->v.angles.z = -360.0;

		UTIL_MakeVectors(pEntity->v.v_angle);

		pGun->v.vuser1     = pGun->v.angles;
		pGun->v.takedamage = 0;
		pGun->v.euser1     = pBase;
		pGun->v.owner      = pBase;
		pGun->v.movetype   = MOVETYPE_FLY;								// 8
		pGun->v.solid      = SOLID_NOT;									// 0
		pGun->v.team       = pEntity->v.team;

		SET_MODEL(pGun, "models/p_mini.mdl");
		// 000B424D: yes, the BASE.  The shipped code passes esi (pBase) here,
		// not the gun.  Reproduced verbatim.
		NEOFLAG(pBase, 1);

		UTIL_SetSize(VARS(pGun), Vector(-8, -8, 0), Vector(8, 8, 16));	// 13B3B8/13B3B4/13B3A0

		pGun->v.renderamt  = 0;
		pGun->v.frame      = 1.0;
		pGun->v.framerate  = 1.0;
		pGun->v.classname  = MAKE_STRING("ntf_samlauncher_gun");
		pGun->v.rendermode = 5;
		pGun->v.renderfx   = 0;
		pGun->v.sequence   = 3;
		pGun->v.nextthink  = gpGlobals->time;

		EntInfo2[ENTINDEX(pEntity)].UsedSAM++;
		return;
	}

	// =======================================================================
	//  buildspecial / samlauncher while you already own one -- health report
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "buildspecial") || !strcmp(Cmd_Argv(0), "samlauncher"))
	&& EntInfo2[ENTINDEX(pEntity)].UsedSAM > 0							// 000B43A6 jle -> fall through
	&& pEntity->v.deadflag == 0)										// 000B43AC
	{
		pSam = NULL;
		while((pSam = UTIL_FindEntityByClassname(pSam, "ntf_samlauncher")) != NULL)
		{
			if(pSam->pev->euser1 != pEntity)								// 000B43C5
				continue;
			if(pSam->pev->fuser2 > gpGlobals->time)						// 000B43DD dec ah/cmp ah,40h/jnb -> NOT('<'|'==')
				continue;

			flPct = NeoTFGetEntityHealthPercent(pSam->pev->health, 400);	// 000B43FF
			if(flPct > 0.0)												// 000B4409 cmp ah,1 -> 0.0 < flPct
			{
				szMsg[0] = 0;
				sprintf(szMsg, "SAM Launcher Health: %.f%%%%.\n", (double)flPct);
				ClientPrint(pSam->pev->euser1, HUD_PRINTNOTIFY, szMsg);
				pSam->pev->fuser2 = gpGlobals->time + 2.0;				// 13B398
			}
		}
		return;
	}

	// =======================================================================
	//  detspecial2
	// =======================================================================
	if(!strcmp(Cmd_Argv(0), "detspecial2"))								// 000B4498
	{
		EntInfo2[ENTINDEX(pEntity)].UsedSAM = 0;						// 000B44C0

		pSam = NULL;
		while((pSam = UTIL_FindEntityByClassname(pSam, "ntf_samlauncher")) != NULL)
		{
			if(pSam->pev->euser1 != pEntity)								// 000B44D2
				continue;
			if(pSam->pev->iuser2 == 2)									// 000B44DE -- already detonating
				return;

			NeoTFLogCommand(pEntity, "ntf_destroyed_S.A.M.Launcher");
			pSam->pev->flags |= FL_KILLME;								// 000B4504

			pGren = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pGren);

			pGren->v.origin    = pSam->pev->origin;
			pGren->v.velocity  = g_vecZero;
			pGren->v.dmg       = 75.0;									// 13B3BC
			pGren->v.owner     = pEntity;
			pGren->v.effects  |= EF_NODRAW;
			pGren->v.nextthink = gpGlobals->time;
			pGren->v.classname = MAKE_STRING("ntf_samlauncher_detonation");

			NeoTFTalkEntity(pEntity, "> You destroyed your S.A.M. Launcher.\n");
		}
	}
}


//=============================================================================
//  BEAM LADDER
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFLadderDeploy @ 000C0A78
//
//   buildspecial2 / ladder   build one, or (when one already exists)
//                            dismantle it if you stand at its foot
//   detspecial2              destroy it outright
//
// The ladder entity is "ntf_ladder": euser1 = builder, owner = builder,
// iuser1 = 10 (segment count), iuser3 = the builder's class, iuser4 = 24
// (rung spacing), fuser1 = build time, fuser2 = expiry, fuser3 = health,
// vuser1 = the foot position.
//-----------------------------------------------------------------------------
void NeoTFLadderDeploy(edict_t *pEntity)
{
	char		 szMsg[128];
	TraceResult	 tr;
	Vector		 vecSrc, vecDir, vecEnd, vecDelta;
	CBaseEntity	*pCEnt;
	edict_t		*pLadder;
	edict_t		*pGren;
	int			 iArmor;
	int			 iIndex;
	float		 flDist;
	float		 flYaw;
	float		 flArmor;
	bool		 bLadderNear;
	bool		 bPlayerNear;

	iIndex = ENTINDEX(pEntity);

	// =======================================================================
	//  buildspecial2 / ladder  --  build
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "buildspecial2") || !strcmp(Cmd_Argv(0), "ladder"))
	&& pEntity->v.deadflag == 0
	&& EntInfo2[iIndex].UsedLadder <= 0)
	{
		if(NeoTFNoBuild(pEntity))
			return;

		if(NeoTFIsFlagCarrier(pEntity))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Flag/Key detected...cancelling Build.\n");
			return;
		}

		// ---- 000C0B?? : refuse if another ladder is within 84 units -------
		bLadderNear = false;
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_ladder")) != NULL)
		{
			vecDelta = pCEnt->pev->origin - pEntity->v.origin;
			flDist   = (float)sqrt(vecDelta.x * vecDelta.x
								 + vecDelta.y * vecDelta.y
								 + vecDelta.z * vecDelta.z);

			if(flDist < 84.0)											// 000C0B98 cmp ah,1 -> '<'  (13D364 == 84.0)
			{
				if(pCEnt->pev->euser1 != pEntity)						// 000C0BAA setnz
					bLadderNear = true;
			}
		}

		// ---- refuse if another live player is within 72 units -------------
		bPlayerNear = false;
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "player")) != NULL)
		{
			vecDelta = pCEnt->pev->origin - pEntity->v.origin;
			flDist   = (float)sqrt(vecDelta.x * vecDelta.x
								 + vecDelta.y * vecDelta.y
								 + vecDelta.z * vecDelta.z);

			if(flDist < 72.0 && IsAlive(ENT(pCEnt->pev)))				// 000C0C3C '<' (13D368 == 72.0), 000C0C58
			{
				if(ENTINDEX(ENT(pCEnt->pev)) != ENTINDEX(pEntity))		// 000C0C??
					bPlayerNear = true;
			}
		}

		if(bLadderNear)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Another Ladder in Range...cancelling Build.\n");
			return;
		}
		if(bPlayerNear)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> ERROR: Another Player in Range...cancelling Build.\n");
			return;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecSrc = pEntity->v.origin;
		vecDir = Vector(gpGlobals->v_forward.x * 64,					// 13D36C == 64.0
						gpGlobals->v_forward.y * 64,
						0);
		vecEnd = Vector(vecDir.x + vecSrc.x, vecDir.y + vecSrc.y, vecSrc.z);

		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		if(tr.flFraction != 1.0)										// 000C0D90 '!='
			return;
		if(!UTIL_CheckBox(tr.vecEndPos, Vector(32, 32, 64)))			// (13D370 == 32.0)
			return;

		iArmor = (int)NTF_SetCvarLimits("ntf_beamladder_armor", 5.0, 50.0);	// 13D378/13D374

		if((float)iArmor > pEntity->v.armorvalue)						// 000C0E38 dec ah/cmp ah,40h/jnb
		{
			sprintf(szMsg, "> You need %d armor to build this.\n", iArmor);
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		NeoTFLogCommand(pEntity, "ntf_built_beamladder");				// 000C0E57
		pEntity->v.armorvalue = pEntity->v.armorvalue - (float)iArmor;
		EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "weapons/building.wav",
						1.0, 0.8, 0, 100);								// 13D37C == 0.8

		pLadder = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pLadder);

		pLadder->v.origin = tr.vecEndPos;

		UTIL_MakeVectors(pEntity->v.v_angle);

		pLadder->v.angles.x = pEntity->v.v_angle.x;
		pLadder->v.angles.y = pEntity->v.v_angle.y;
		flYaw               = pLadder->v.angles.y + 180.0;				// 13D380
		pLadder->v.angles.x = 0;
		pLadder->v.angles.z = pEntity->v.v_angle.z;
		pLadder->v.angles.z = 0;
		pLadder->v.angles.y = flYaw;
		if(flYaw >= 360.0)												// 000C0F3C and ah,05h -> '>=' (13D384)
			pLadder->v.angles.z = -360.0;								// 13D3B0

		UTIL_MakeVectors(pLadder->v.angles);							// 000C0F5F

		pLadder->v.takedamage = 1.0;									// 000C0F64
		pLadder->v.max_health = 1000000.0;								// 13D388
		pLadder->v.health     = 1000000.0;
		pLadder->v.velocity   = g_vecZero;
		pLadder->v.team       = pEntity->v.team;

		pLadder->v.euser1 = pEntity;									// 000C0FC1
		pLadder->v.owner  = pEntity;									// 000C0FC7
		pLadder->v.fuser1 = gpGlobals->time;							// 000C0FCF
		pLadder->v.fuser2 = gpGlobals->time + 120.0;					// 13D38C == 120.0
		pLadder->v.iuser1 = 10;											// 000C0FDD
		pLadder->v.iuser2 = 0;
		pLadder->v.fuser3 = pLadder->v.health;							// 000C0FF7
		pLadder->v.iuser3 = pEntity->v.playerclass;						// 000C1003
		pLadder->v.iuser4 = 24;											// 000C1015

		pLadder->v.vuser1 = pLadder->v.origin + Vector(0, 0, 24);		// 13D390 == 24.0

		pLadder->v.movetype = MOVETYPE_TOSS;							// 6
		pLadder->v.solid    = SOLID_TRIGGER;							// 1

		SET_MODEL(pLadder, "models/base.mdl");
		NEOFLAG(pLadder, 13);

		UTIL_SetSize(VARS(pLadder), Vector(-16, -16, 0), Vector(16, 16, 20));	// 13D39C/13D394/13D398

		pLadder->v.classname = MAKE_STRING("ntf_ladder");
		pLadder->v.nextthink = gpGlobals->time + 0.5;					// 13D3A0 == 0.5 (double)

		EntInfo2[ENTINDEX(pEntity)].UsedLadder++;						// 000C112E
		EntTimes[ENTINDEX(pEntity)].NextBuild = gpGlobals->time + 4.0;	// 000C1157 EntTimes+94h, 13D3A8 == 4.0

		pLadder->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
		NeoTFSetEntKeyValue(pLadder, "team_no", UTIL_dtos1(pEntity->v.team));
		return;
	}

	// =======================================================================
	//  buildspecial2 / ladder while one exists  --  dismantle
	// =======================================================================
	if((!strcmp(Cmd_Argv(0), "buildspecial2") || !strcmp(Cmd_Argv(0), "ladder"))
	&& EntInfo2[ENTINDEX(pEntity)].UsedLadder > 0						// 000C1204 jle -> fall through
	&& pEntity->v.deadflag == 0)										// 000C1212
	{
		if(gpGlobals->time < EntTimes[ENTINDEX(pEntity)].NextBuild)		// 000C123F cmp ah,1 -> '<'
		{
			sprintf(szMsg, "> You have less than %d second(s) before you can dismantle this.\n",
					(int)(EntTimes[ENTINDEX(pEntity)].NextBuild - gpGlobals->time) + 1);	// 000C128D inc eax
			NeoTFNoSpamTalkEntity(pEntity, szMsg);
			return;
		}

		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_ladder")) != NULL)
		{
			if(pCEnt->pev->euser1 != pEntity)							// 000C12B8
				continue;

			vecDelta = pCEnt->pev->origin - pEntity->v.origin;
			flDist   = (float)sqrt(vecDelta.x * vecDelta.x
								 + vecDelta.y * vecDelta.y
								 + vecDelta.z * vecDelta.z);

			if(flDist > 72.0)											// 000C1305 dec ah/cmp ah,40h/jnb
			{
				NeoTFNoSpamTalkEntity(pEntity, "> You must be at the foot of your Ladder to dismantle it.\n");
				return;
			}

			if(pCEnt->pev->iuser2)										// 000C131D
				pCEnt->pev->iuser2 = 0;

			iArmor = (int)NTF_SetCvarLimits("ntf_beamladder_armor", 5.0, 50.0);
			EntInfo2[ENTINDEX(pEntity)].UsedLadder--;					// 000C1381

			flArmor = (float)iArmor + pEntity->v.armorvalue;
			if(flArmor > 50.0)											// 000C1397 and ah,45h/jnz -> '>' (13D374)
				flArmor = 50.0;
			pEntity->v.armorvalue = flArmor;

			UTIL_SpeakSoundPlayer(pEntity, "ambience/xtal_down1");
			NeoTFLogCommand(pEntity, "ntf_dismantled_ladder");
			NeoTFTalkEntity(pEntity, "> You Dismantled your Beam Ladder.\n");
			pCEnt->pev->flags |= FL_KILLME;
		}
	}

	// =======================================================================
	//  detspecial2
	// =======================================================================
	if(!strcmp(Cmd_Argv(0), "detspecial2"))								// 000C14??
	{
		EntInfo2[ENTINDEX(pEntity)].UsedLadder = 0;						// 000C145A
		EntTimes[ENTINDEX(pEntity)].NextBuild  = 0.0;					// 000C1478

		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_ladder")) != NULL)
		{
			if(pCEnt->pev->euser1 != pEntity)							// 000C1489
				continue;

			NeoTFLogCommand(pEntity, "ntf_destroyed_ladder");

			if(pCEnt->pev->iuser2)										// 000C14A8
				pCEnt->pev->iuser2 = 0;

			pGren = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));	// 000C14D5
			m_DispatchSpawn(pGren);

			pGren->v.origin    = pCEnt->pev->origin;
			pGren->v.velocity  = g_vecZero;
			pGren->v.dmg       = -5.0;									// 13D3AC
			pGren->v.owner     = pEntity;
			pGren->v.effects  |= EF_NODRAW;
			pGren->v.nextthink = gpGlobals->time;
			pGren->v.classname = MAKE_STRING("worldspawn");				// 000C159A

			pCEnt->pev->origin = g_vecZero;								// 000C15BA
			pCEnt->pev->iuser1 = -10;									// 000C15CB
			pCEnt->pev->flags |= FL_KILLME;								// 000C15DA

			NeoTFTalkEntity(pEntity, "> Your Beam Ladder was destroyed.\n");
		}
	}
}


//=============================================================================
//  MORTAR MISSILE
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFMortarMissileDeploy @ 000B64AC   ("mortarmissile" / "mortarfire")
//
// Calls an artillery strike from the team mortar the player is aiming at onto
// the ntf_mortarmarker he owns.  The launch elevation is picked from a
// distance ladder and, for close-in high-angle shots, mirrored about 90
// degrees; UTIL_TossSpeedFromAngle then solves for the muzzle speed.
//-----------------------------------------------------------------------------
void NeoTFMortarMissileDeploy(edict_t *pEntity)
{
	char		 szMsg[128];
	TraceResult	 tr;
	edict_t		*pMarkerEnt;
	CBaseEntity	*pMarker;
	CBaseEntity	*pMortar;
	edict_t		*pMissile;
	Vector		 vecSrc, vecEnd;
	Vector		 vecOfs;
	Vector		 vecLaunch, vecTarget, vecDelta, vecNorm, vecAng, vecAim;
	Vector		 vecAtt, vecAttAng;
	int			 iInterval;
	int			 iArmorGive;
	int			 iDist3D;
	float		 flHeight, flDist2D, flElev, flDist3D;
	float		 flAngle;
	float		 flLen;
	float		 flSpeed;
	float		 flCtrl;
	float		 flMaxArmour;
	float		 flNewArmour;
	edict_t		*pOwner;

	if(strcmp(Cmd_Argv(0), "mortarmissile") && strcmp(Cmd_Argv(0), "mortarfire"))
		return;															// 000B64FA

	if(pEntity->v.playerclass == 6 || pEntity->v.deadflag)				// 000B6503 / 000B6510
		return;

	iInterval  = (int)NTF_SetCvarLimits("ntf_mortar_interval", 1.0, 60.0);	// 13BA1C == 60.0
	iArmorGive = (int)NTF_SetCvarLimits("ntf_mortar_armor", 5.0, 300.0);	// 13BA24 / 13BA20

	pMarkerEnt = UTIL_GetEntityByOwner(pEntity, 5, "ntf_mortarmarker");
	if(!pMarkerEnt)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> You need a mortar marker to launch this.\n");
		return;
	}

	pMarker = CBaseEntity::Instance(pMarkerEnt);						// 000B65D3 edict+124
	if(!pMarker || !pMarker->pev)										// GUARD ADDED (binary derefs blind)
		return;

	if(pMarker->pev->fuser1 > gpGlobals->time)							// 000B65E9 and ah,45h/jnz -> '>'
	{
		sprintf(szMsg, "> You have less than %d second(s) for next Mortar strike.\n",
				(int)(pMarker->pev->fuser1 - gpGlobals->time) + 1);		// 000B6616 inc eax
		NeoTFTalkEntity(pEntity, szMsg);
		return;
	}

	// ---- what are we aiming at? -------------------------------------------
	UTIL_MakeVectors(pEntity->v.v_angle);
	vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
	vecEnd = vecSrc + gpGlobals->v_forward * 2048;						// 13BA28 == 2048.0
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

	if(!tr.pHit														// GUARD ADDED (binary derefs tr.pHit blind)
	|| strcmp(STRING(tr.pHit->v.classname), "ntf_mortar")				// 000B6??? strcmp
	|| tr.pHit->v.team != pEntity->v.team)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Point at a team Mortar to call a strike on your Marker.\n");
		return;
	}

	pMortar = CBaseEntity::Instance(tr.pHit);
	if(!pMortar || !pMortar->pev)										// GUARD ADDED
		return;

	vecOfs = Vector(0, 0, 40);											// 13BA2C == 40.0

	// ---- geometry ---------------------------------------------------------
	flHeight = pMarker->pev->origin.z - (pMortar->pev->origin.z + 40.0f);
	flDist2D = (float)sqrt((pMarker->pev->origin.y - pMortar->pev->origin.y)
						 * (pMarker->pev->origin.y - pMortar->pev->origin.y)
						 + (pMarker->pev->origin.x - pMortar->pev->origin.x)
						 * (pMarker->pev->origin.x - pMortar->pev->origin.x));
	flElev   = (float)(atan2((double)(flHeight / flDist2D), 1.0)
					   * 57.29577951308232);							// 13BA30 == 180/PI

	vecLaunch = Vector(pMortar->pev->origin.x + 0.0f,
					   pMortar->pev->origin.y + 0.0f,
					   pMortar->pev->origin.z + 40.0f);
	vecDelta  = pMarker->pev->origin - vecLaunch;
	flDist3D  = (float)sqrt(vecDelta.z * vecDelta.z
						  + vecDelta.y * vecDelta.y
						  + vecDelta.x * vecDelta.x);
	iDist3D   = (int)flDist3D;

	pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));		// 000B68??
	m_DispatchSpawn(pMissile);
	pMissile->v.classname = MAKE_STRING("ntf_mortar_missile");
	pMissile->v.origin    = pMortar->pev->origin + vecOfs;
	pMissile->v.owner     = pEntity;
	m_DispatchSpawn(pMissile);											// 000B6924 -- spawned twice, as shipped

	// ---- elevation ladder, 000B692C..000B6A5B ------------------------------
	if(flDist2D > 4096.0)												// 13BA38
		flAngle = 75.0;													// 13BA3C
	else if(flDist2D > 3072.0 && flDist2D <= 4096.0)					// 13BA40 (double)
		flAngle = 60.0;													// 13BA1C
	else if(flDist2D > 2048.0 && flDist2D <= 3072.0)					// 13BA28
		flAngle = 45.0;													// 13BA48
	else if(flDist2D > 1024.0 && flDist2D <= 2048.0)					// 13BA4C
		flAngle = 30.0;													// 13BA50
	else if(flDist2D > 600.0 && flDist2D <= 1024.0)						// 13BA54
		flAngle = 20.0;													// 13BA58
	else if(flDist2D > 300.0 && flDist2D <= 600.0)						// 13BA20
		flAngle = 15.0;													// 13BA5C
	else
		flAngle = 5.0;													// 13BA24

	// 000B6A5B: close-in shots that must climb get the complementary angle.
	if(iDist3D <= 2048 && (flHeight >= 128.0 || flElev >= 45.0))			// 13BA60 == 128.0, and ah,05h -> '>='
		flAngle = 90.0 - flAngle;										// 13BA64

	pMissile->v.avelocity = g_vecZero;									// 000B6ABF edict+220..228

	// ---- point the missile at the marker, leading it by its own velocity ---
	vecTarget = pMarker->pev->origin + pMarker->pev->velocity * 0.1f;	// 13BA68 == 0.1
	vecDelta  = vecTarget - (pMortar->pev->origin + vecOfs);
	flLen     = (float)sqrt(vecDelta.y * vecDelta.y
						  + vecDelta.x * vecDelta.x
						  + vecDelta.z * vecDelta.z);

	if(flLen != 0.0)													// 000B6BC8 and ah,44h/xor 40h/jnz -> '!='
		vecNorm = vecDelta * (1.0f / flLen);
	else
		vecNorm = Vector(0, 0, 1);

	vecAng = UTIL_VecToAngles(vecNorm);									// 000B6C1F

	pMissile->v.angles.x = vecAng.x - flAngle;							// 000B6C77
	pMissile->v.angles.y = vecAng.y;
	pMissile->v.angles.z = vecAng.z;
	pMissile->v.angles.z = 0;											// 000B6C9B

	UTIL_MakeVectors(pMortar->pev->angles);								// 000B6CB4
	UTIL_MakeVectors(pMissile->v.angles);								// 000B6CC3

	// ---- swing the mortar model's yaw controller to face the marker -------
	vecAim = UTIL_VecToAngles(pMarker->pev->origin - pMortar->pev->origin);	// 000B6D18

	if(vecAim.y > 360.0)												// 000B6D2E cmp ah,1 -> 360 < y  (13BA6C)
		vecAim.y = vecAim.y - 360.0;
	if(vecAim.y < 0.0)													// 000B6D50 and ah,45h -> 0 > y
		vecAim.y = vecAim.y + 360.0;

	flCtrl = (vecAim.y - pMortar->pev->angles.y) * 255.0f / 360.0f;		// 000B6D6D (13BA70 == 255.0)
	pMortar->pev->controller[0] = (byte)(int)flCtrl;					// 000B6D9A pev+13Ch

	// ---- solve for the muzzle speed ---------------------------------------
	vecLaunch = pMortar->pev->origin + vecOfs;							// 000B6DA0
	vecTarget = pMarker->pev->origin;									// 000B6DD7

	flSpeed = UTIL_TossSpeedFromAngle(vecLaunch, vecTarget,
									  (float)(3.141592653589793 * flAngle / 180.0));	// 13BA78 / 13BA80

	if(flSpeed > 0.0)													// 000B6E30 cmp ah,1 -> 0 < speed
	{
		pMissile->v.velocity = gpGlobals->v_forward * flSpeed;
	}
	else
	{
		// 000B6E57: fall back on a fixed lob.
		pMissile->v.velocity = gpGlobals->v_forward * 150.0				// 13BA88 == 150.0
							 + gpGlobals->v_up * 60.0;					// 13BA1C == 60.0
	}

	pMissile->v.gravity = 0.1;											// 000B6F08 edict+412
	pMissile->v.euser1  = ENT(pMarker->pev);							// 000B6F1F edict+788

	SET_MODEL(pMissile, "models/rpgrocket.mdl");
	NEOFLAG(pMissile, 1);
	EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/sgun1.wav",
					1.0, 0.8, 0, 100);									// 13BA8C == 0.8

	UTIL_SetSize(VARS(pMissile), Vector(-2, -4, -2), Vector(2, 4, 2));	// 13BA98/13BA9C/13BA90/13BA94

	pMissile->v.solid     = SOLID_BBOX;									// 000B6FC2  3? -- see below
	pMissile->v.movetype  = MOVETYPE_BOUNCE;							// 000B6FCC  10
	pMissile->v.nextthink = gpGlobals->time;
	pMissile->v.team      = pEntity->v.team;
	pMissile->v.iuser1    = 15;											// 000B6FEA
	pMissile->v.iuser2    = pEntity->v.team;							// 000B6FF4
	pMissile->v.effects  &= ~EF_LIGHT;									// 000B7008 &= 0xBF
	pMissile->v.fuser1    = gpGlobals->time + 15.0;						// 13BA5C == 15.0
	pMissile->v.dmg       = 200.0;										// 13BAA0
	pMissile->v.nextthink = gpGlobals->time;

	pMarker->pev->fuser1 = (float)iInterval + gpGlobals->time;			// 000B7039 pev+254h

	UTIL_SpeakSound(pEntity->v.origin, 512, 32, "buttons/blip2");		// 000B7052
	NeoTFLogCommand(pEntity, "ntf_launched_mortarmissile");

	// ---- the tracer beam from the caller to the mortar --------------------
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
	WRITE_BYTE(0);														// TE_BEAMPOINTS
	WRITE_COORD(pEntity->v.origin.x);
	WRITE_COORD(pEntity->v.origin.y);
	WRITE_COORD(pEntity->v.origin.z + 16.0);							// 13BAA4 == 16.0
	WRITE_COORD(pMortar->pev->origin.x);
	WRITE_COORD(pMortar->pev->origin.y);
	WRITE_COORD(pMortar->pev->origin.z + 24.0);							// 13BAA8 == 24.0
	WRITE_SHORT(precached_models[PMDL_LASERBEAM]);						// precached_models+0
	WRITE_BYTE(1);
	WRITE_BYTE(0);
	WRITE_BYTE(5);
	WRITE_BYTE(20);
	WRITE_BYTE(0);
	switch(pEntity->v.team)												// 000B719E
	{
	case 1:  WRITE_BYTE(0);   WRITE_BYTE(0);   WRITE_BYTE(255); break;
	case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
	case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
	case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
	default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
	}
	WRITE_BYTE(128);
	WRITE_BYTE(0);
	MESSAGE_END();

	// ---- muzzle flash on the mortar's attachment 0 ------------------------
	GET_ATTACHMENT(ENT(pMortar->pev), 0, vecAtt, vecAttAng);				// 000B7280

	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, vecAtt);				// 000B7291
	WRITE_BYTE(17);														// TE_SPRITE
	WRITE_COORD(vecAtt.x);
	WRITE_COORD(vecAtt.y);
	WRITE_COORD(vecAtt.z);
	WRITE_SHORT(precached_models[PMDL_XSPARK4]);						// precached_models+3Ch
	WRITE_BYTE(6);
	WRITE_BYTE(128);
	MESSAGE_END();

	// ---- pay the mortar's owner ------------------------------------------
	pOwner = pMortar->pev->euser1;
	if(pOwner && ENTINDEX(pOwner) != ENTINDEX(pEntity))					// 000B73??
	{
		flMaxArmour = g_flClassMaxArmour[(pOwner->v.playerclass >= 0
									   && pOwner->v.playerclass < 12)
									   ? pOwner->v.playerclass : 0];	// 0014D7CC + 20*class
		flMaxArmour = (float)(int)flMaxArmour;

		flNewArmour = (float)iArmorGive + pOwner->v.armorvalue;
		if(flMaxArmour < flNewArmour)									// 000B73B5 cmp ah,1 -> '<'
			flNewArmour = flMaxArmour;
		pOwner->v.armorvalue = flNewArmour;

		szMsg[0] = 0;
		sprintf(szMsg, "%s used your Mortar.\n", STRING(pEntity->v.netname));
		ClientPrint(pOwner, HUD_PRINTNOTIFY, szMsg);					// 000B7429
	}

	// ---- beam-follow trail on the missile ---------------------------------
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
	WRITE_BYTE(TE_BEAMFOLLOW);											// 22
	WRITE_SHORT(ENTINDEX(pMissile));
	WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
	WRITE_BYTE(10);
	WRITE_BYTE(4);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	MESSAGE_END();
}


//=============================================================================
//  REMOTE / RECON REMOTE
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFRemoteDeploy @ 0008A4E8
//
// Two completely different weapons live behind the same commands, selected by
// the "ntf_old_remotes" cvar:
//   ntf_old_remotes on  -- the 1.1 "ntf_remote" flying bomb.
//   ntf_old_remotes off -- the 1.9 "ntf_reconremote" aircraft, with
//                          toggleboost / toggleview / togglehover, a rocket
//                          (_special2), a bomb (buildspecial2), a guided
//                          hellfire missile (hellfire) and, for authorised
//                          admins, apachenuke.
//
// Recon-remote pev layout: owner/euser1 = pilot, iuser1 = kill flag,
// iuser2 = view mode, iuser3 = hover mode, iuser4 = boost flag,
// fuser2 = boost expiry, fuser4 = altitude above ground.
//-----------------------------------------------------------------------------
void NeoTFRemoteDeploy(edict_t *pEntity)
{
	char		 szMsg[128];
	edict_t		*pRemote;
	edict_t		*pOwned;
	edict_t		*pMissile;
	CBaseEntity	*pCEnt;
	CBaseEntity	*pTarget;
	int			 iMaxRemotes;
	int			 iApacheAmmo;
	int			 iIndex;
	int			 iPitchOfs;
	Vector		 vecVel;

	iIndex      = ENTINDEX(pEntity);
	iMaxRemotes = (int)NTF_SetCvarLimits("ntf_max_remotes", 1.0, 255.0);	// 136484 == 255.0

	// =======================================================================
	//  ntf_old_remotes -- the 1.1 flying bomb
	// =======================================================================
	if((int)CVAR_GET_FLOAT("ntf_old_remotes"))							// 0008A504
	{
		if((!strcmp(Cmd_Argv(0), "remote") || !strcmp(Cmd_Argv(0), "_special2"))
		&& pEntity->v.deadflag == 0
		&& EntInfo[iIndex].UsedRemotes < iMaxRemotes)
		{
			if(pEntity != NeoTFPlayerView(pEntity) || NeoTFNoBuild(pEntity))
				return;

			NeoTFLogCommand(pEntity, "ntf_remote");

			pRemote = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pRemote);
			pRemote->v.classname = MAKE_STRING("ntf_remote");
			pRemote->v.movetype  = MOVETYPE_FLY;						// 5

			pRemote->v.origin = pEntity->v.origin + pEntity->v.view_ofs;
			pRemote->v.v_angle = pEntity->v.v_angle;
			pRemote->v.angles  = pEntity->v.v_angle;

			UTIL_MakeVectors(pEntity->v.v_angle);
			pRemote->v.velocity   = gpGlobals->v_forward * 400;			// 136488 == 400.0
			pRemote->v.avelocity  = g_vecZero;
			pRemote->v.max_health = 1000000.0;							// 13648C
			pRemote->v.health     = 1000000.0;
			pRemote->v.owner      = pEntity;
			pRemote->v.dmg        = 150.0;								// 136490
			pRemote->v.team       = pEntity->v.team;
			pRemote->v.effects   |= EF_LIGHT;							// 0008A??? edict+408 |= 0x40
			pRemote->v.iuser1     = 0;
			pRemote->v.fuser1     = 0;
			pRemote->v.blending[0]= 0;									// edict+320 == pev 192? see note
			pRemote->v.nextthink  = gpGlobals->time + 0.1;				// 136498 == 0.1 (double)
			NEOFLAG(pRemote, 5);

			UTIL_SetSize(VARS(pRemote), Vector(-8, -8, -4), Vector(8, 8, 4));	// 1364A8/1364AC/1364A0/1364A4
			SET_MODEL(pRemote, "models/rpgrocket.mdl");
			SET_VIEW(pEntity, pRemote);									// 0008A851

			EntInfo[ENTINDEX(pEntity)].UsedRemotes++;
			NeoTFDisplayRemoteAmmo(pEntity, 0);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pRemote));
			WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
			WRITE_BYTE(40);
			WRITE_BYTE(4);
			switch(pEntity->v.team)
			{
			case 1:  WRITE_BYTE(0);   WRITE_BYTE(127); WRITE_BYTE(255); break;
			case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
			case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
			case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
			default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
			}
			WRITE_BYTE(128);
			MESSAGE_END();
		}

		if(!strcmp(Cmd_Argv(0), "detspecial") && pEntity->v.deadflag == 0)	// 0008A???
		{
			pOwned = UTIL_GetEntityByOwner(pEntity, 0, "ntf_remote");
			if(pOwned)
				pOwned->v.iuser1 = 2;
		}
		return;
	}

	// =======================================================================
	//  the 1.9 recon remote
	// =======================================================================
	iApacheAmmo = (int)NTF_SetCvarLimits("ntf_apache_ammo", 1.0, 255.0);

	// ---- remote / _special2 : spawn the aircraft --------------------------
	if((!strcmp(Cmd_Argv(0), "remote") || !strcmp(Cmd_Argv(0), "_special2"))
	&& pEntity->v.deadflag == 0
	&& EntInfo[iIndex].UsedRemotes < iMaxRemotes)
	{
		bool	 bPiloting = false;
		edict_t	*pView;

		pView = NeoTFPlayerView(pEntity);
		if(pView != pEntity)
		{
			if(strcmp(STRING(pView->v.classname), "ntf_reconremote"))
				return;
			bPiloting = true;
		}

		if(!bPiloting && !UTIL_FindEntityByOwner(pEntity, 0, "ntf_reconremote"))
		{
			if(NeoTFNoBuild(pEntity))
				return;

			pRemote = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			EntInfo[ENTINDEX(pEntity)].RemoteAmmo = 0;					// EntInfo+24h
			NeoTFLogCommand(pEntity, "ntf_reconremote");
			m_DispatchSpawn(pRemote);

			pRemote->v.classname = MAKE_STRING("ntf_reconremote");
			pRemote->v.movetype  = MOVETYPE_FLY;						// 5
			pRemote->v.origin    = pEntity->v.origin + pEntity->v.view_ofs;
			pRemote->v.v_angle   = pEntity->v.v_angle;
			pRemote->v.angles    = pEntity->v.v_angle;

			UTIL_MakeVectors(pEntity->v.v_angle);
			pRemote->v.velocity   = gpGlobals->v_forward * 200;			// 1364B0 == 200.0
			pRemote->v.avelocity  = g_vecZero;
			pRemote->v.max_health = 1000000.0;
			pRemote->v.health     = 1000000.0;
			pRemote->v.takedamage = 1.0;
			pRemote->v.solid      = SOLID_BBOX;							// 2
			pRemote->v.owner      = pEntity;
			pRemote->v.euser1     = pEntity;
			pRemote->v.maxspeed   = 0;
			pRemote->v.team       = pEntity->v.team;
			pRemote->v.dmg        = -5.0;								// 1364B4
			pRemote->v.fuser1     = 1000000.0;
			pRemote->v.fuser2     = 0;
			pRemote->v.fuser3     = 0;
			// 0008AD48: "and dword ptr [ebx+198h], 40h" -- an AND with 0x40,
			// not with ~0x40; everything except EF_LIGHT is cleared.
			*(int *)&pRemote->v.effects &= 0x40;
			pRemote->v.iuser1     = 0;
			pRemote->v.iuser2     = 0;
			pRemote->v.iuser3     = 0;
			pRemote->v.iuser4     = 0;
			pRemote->v.radsuit_finished = 0;							// edict+516
			pRemote->v.blending[0] = 1;									// 0008AD81 edict+140h

			EntTimes[ENTINDEX(pEntity)].NextBuild = 0.0;				// EntTimes+94h
			pRemote->v.nextthink = gpGlobals->time + 0.1;
			NEOFLAG(pRemote, 5);
			SET_VIEW(pEntity, pRemote);									// 0008ADCE
			NeoTFExecClientCommand(pEntity, "speak fvox/targetting_system.online;");
			pRemote->v.renderamt = 172.0;								// 1364B8

			switch(pEntity->v.team)
			{
			case 1:
				SET_MODEL(pRemote, "models/neotf/neo_apache.mdl");
				pRemote->v.enemy = (edict_t *)1;						// edict+400 -- see note
				pRemote->v.controller[0] = 130;							// -126
				pRemote->v.controller[1] = 10;
				break;
			case 2:
				SET_MODEL(pRemote, "models/neotf/neo_osprey.mdl");
				pRemote->v.enemy = (edict_t *)1;
				pRemote->v.controller[0] = 128;
				break;
			case 3:
				SET_MODEL(pRemote, "models/neotf/neo_osprey.mdl");
				pRemote->v.enemy = NULL;
				pRemote->v.controller[0] = 255;
				break;
			case 4:
				SET_MODEL(pRemote, "models/neotf/neo_apache.mdl");
				pRemote->v.enemy = NULL;
				pRemote->v.controller[0] = 130;
				pRemote->v.controller[1] = 10;
				break;
			default:
				SET_MODEL(pRemote, "models/neotf/neo_osprey.mdl");
				pRemote->v.enemy = (edict_t *)2;
				pRemote->v.controller[0] = 0;
				break;
			}

			UTIL_SetSize(VARS(pRemote), Vector(-12, -48, -30), Vector(12, 48, 0));	// 1364C4/1364C8/1364CC/1364BC
			EMIT_SOUND_DYN2(pRemote, 5, "apache/ap_rotor4.wav", 1.0, 0.8, 0, 100);

			pRemote->v.frame      = 0;
			pRemote->v.framerate  = 1.0;
			pRemote->v.sequence   = 0;
			pRemote->v.rendermode = 2;
			pRemote->v.renderfx   = 0;

			EntInfo[ENTINDEX(pEntity)].UsedRemotes++;
			pRemote->v.colormap = NTF_GetTeamColormap(pEntity->v.team);
			NeoTFSetEntKeyValue(pRemote, "team_no", UTIL_dtos1(pEntity->v.team));

			NeoTFDisplayRemoteAmmo(pEntity, 1);							// LABEL_187
			return;
		}
	}

	// ---- detspecial : kill every aircraft you own -------------------------
	if(!strcmp(Cmd_Argv(0), "detspecial") && pEntity->v.deadflag == 0)
	{
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner == pEntity)
				pCEnt->pev->iuser1 = 2;
		}
	}

	// ---- toggleboost ------------------------------------------------------
	if(!strcmp(Cmd_Argv(0), "toggleboost") && pEntity->v.deadflag == 0)
	{
		pCEnt = NULL;
		for(;;)
		{
			pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote");
			if(!pCEnt)
				break;
			if(pCEnt->pev->owner != pEntity)
				continue;

			if(pCEnt->pev->iuser3)										// hovering
				return;

			// 0008B09E / 0008B0AD: still cooling down AND past this boost's
			// own expiry -> nag and stop.
			if(gpGlobals->time < EntTimes[ENTINDEX(pEntity)].NextBuild	// cmp ah,1 -> '<'
			&& gpGlobals->time >= pCEnt->pev->fuser2)					// and ah,05h -> '>='
			{
				sprintf(szMsg, "> You have less than %d second(s) for next speedboost.\n",
						(int)(EntTimes[ENTINDEX(pEntity)].NextBuild - gpGlobals->time) + 1);
				NeoTFNoSpamTalkEntity(pEntity, szMsg);
				return;
			}

			if(pCEnt->pev->iuser4										// 0008B0C4
			|| EntTimes[ENTINDEX(pEntity)].NextBuild != 0.0)			// 0008B0EA '!='
			{
				if(pCEnt->pev->iuser4 == 1)
				{
					pCEnt->pev->velocity = gpGlobals->v_forward * 200;
					pCEnt->pev->iuser4   = 0;
				}
			}
			else
			{
				pCEnt->pev->fuser2 = gpGlobals->time + 5.0;				// 1364D8 == 5.0 (double)
				EntTimes[ENTINDEX(pEntity)].NextBuild = pCEnt->pev->fuser2 + 10.0;	// 1364E0 == 10.0
				pCEnt->pev->iuser4 = 1;
				pCEnt->pev->velocity = gpGlobals->v_forward * 200 * 3.0;	// 1364E8 == 3.0

				NeoTFLogCommand(pEntity, "ntf_reconremote_turboboost");
				UTIL_SpeakSoundPlayer(pEntity, "weapons/egon_windup2");
				MESSAGE_BEGIN(MSG_ONE, ntfMsgIdItemPickup, NULL, pEntity);
				WRITE_STRING("item_longjump");
				MESSAGE_END();
			}
		}
	}

	// ---- toggleview -------------------------------------------------------
	if(!strcmp(Cmd_Argv(0), "toggleview") && pEntity->v.deadflag == 0)
	{
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner != pEntity)
				continue;

			if(pCEnt->pev->iuser2 == 0)									// 0008B2C2
			{
				SET_VIEW(pEntity, pEntity);
				pCEnt->pev->iuser2 = 1;
				NeoTFLogCommand(pEntity, "ntf_reconremote_toggleview_player");
			}
			else if(pCEnt->pev->iuser2 == 1)							// 0008B2E6
			{
				SET_VIEW(pEntity, pCEnt->pev->pContainingEntity);
				pCEnt->pev->iuser2 = 0;
				NeoTFLogCommand(pEntity, "ntf_reconremote_toggleview_remote");
			}
		}
	}

	// ---- togglehover ------------------------------------------------------
	if(!strcmp(Cmd_Argv(0), "togglehover") && pEntity->v.deadflag == 0)
	{
		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner != pEntity)
				continue;

			if(pCEnt->pev->iuser3 == 0)
			{
				szMsg[0] = 0;
				sprintf(szMsg, "Aircraft now in Hover mode.\n");
				ClientPrint(pEntity, HUD_PRINTNOTIFY, szMsg);
				szMsg[0] = 0;
				sprintf(szMsg, "Use togglehover again to restore flight.\n");
				ClientPrint(pEntity, HUD_PRINTCENTER, szMsg);

				pCEnt->pev->iuser3     = 1;
				pCEnt->pev->renderamt  = 255.0;
				pCEnt->pev->rendermode = 0;
				pCEnt->pev->iuser4     = 0;
				pCEnt->pev->fuser2     = 0;
				UTIL_SpeakSoundPlayer(pEntity, "hgrunt/maintain position");
				NeoTFLogCommand(pEntity, "ntf_reconremote_togglehoverON");
			}
			else if(pCEnt->pev->iuser3 == 1)
			{
				sprintf(szMsg, "Aircraft Hover mode Deactivated.\n");
				ClientPrint(pEntity, HUD_PRINTNOTIFY, szMsg);

				pCEnt->pev->iuser3     = 0;
				pCEnt->pev->renderamt  = 172.0;
				pCEnt->pev->rendermode = 2;
				UTIL_SpeakSoundPlayer(pEntity, "hgrunt/move out");
				NeoTFLogCommand(pEntity, "ntf_reconremote_togglehoverOFF");
			}
		}
	}

	// ---- _special2 : fire a rocket ---------------------------------------
	if(!strcmp(Cmd_Argv(0), "_special2") && pEntity->v.deadflag == 0
	&& EntInfo[ENTINDEX(pEntity)].RemoteAmmo < iApacheAmmo)
	{
		if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_remote"))
			return;

		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner != pEntity)
				continue;

			if(pCEnt->pev->iuser4)										// boosting
			{
				NeoTFNoSpamTalkEntity(pEntity, "> You cannot launch weapons while in boost.\n");
				return;
			}
			// 0008B5C9 / 0008B5D5: fuser4 is the aircraft's clearance above
			// the ground, maintained by its think.
			if(pCEnt->pev->fuser4 != 0.0 && pCEnt->pev->fuser4 < 48.0)	// 1364C0 == 48.0
			{
				NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to launch here.\n");
				return;
			}

			pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pMissile);
			pMissile->v.classname = MAKE_STRING("ntf_remote");
			EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/rocketfire1.wav",
							1.0, 0.8, 0, 100);
			pMissile->v.health   = 1000000.0;
			pMissile->v.movetype = MOVETYPE_FLY;						// 5

			iPitchOfs = -48;											// 0008B674
			if(pEntity->v.v_angle.x < -15.0)							// 1364EC == -15.0, cmp ah,1 -> '<'
				iPitchOfs = 1;

			UTIL_MakeAimVectors(pCEnt->pev->angles);					// 0008B699 pev+50h

			// forward*10 + right*36*side + up*iPitchOfs, off the aircraft
			// origin; "side" flips every shot so the pods alternate.
			vecVel = gpGlobals->v_forward * 10							// 1364F0 == 10.0
				   + gpGlobals->v_right * 36 * g_flRemoteSide			// 1364F4 == 36.0
				   + gpGlobals->v_up * (float)iPitchOfs;
			pMissile->v.origin = pCEnt->pev->origin + vecVel;
			g_flRemoteSide = -g_flRemoteSide;							// 0008B803

			UTIL_SetSize(VARS(pMissile), Vector(-8, -8, -4), Vector(8, 8, 4));
			UTIL_MakeVectors(pCEnt->pev->angles);
			pMissile->v.velocity  = gpGlobals->v_forward * 600;
			pMissile->v.avelocity = g_vecZero;
			pMissile->v.angles    = UTIL_VecToAngles(pMissile->v.avelocity);
			pMissile->v.dmg       = 175.0;								// 1364F8
			pMissile->v.owner     = pEntity;
			SET_MODEL(pMissile, "models/rpgrocket.mdl");
			pMissile->v.iuser1    = 0;
			pMissile->v.blending[0] = 2;								// edict+320
			NEOFLAG(pMissile, 5);

			EntInfo[ENTINDEX(pEntity)].RemoteAmmo++;
			pMissile->v.nextthink = gpGlobals->time + 0.1;
			NeoTFDisplayRemoteAmmo(pEntity, 1);

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pMissile));
			WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
			WRITE_BYTE(5);
			WRITE_BYTE(4);
			switch(pEntity->v.team)
			{
			case 1:  WRITE_BYTE(0);   WRITE_BYTE(127); WRITE_BYTE(255); break;
			case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
			case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
			case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
			default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
			}
			WRITE_BYTE(120);
			MESSAGE_END();

			NeoTFLogCommand(pEntity, "ntf_reconremote_launched_missile");
		}
	}

	// ---- buildspecial2 : drop a bomb -------------------------------------
	if(!strcmp(Cmd_Argv(0), "buildspecial2") && pEntity->v.deadflag == 0
	&& EntInfo[ENTINDEX(pEntity)].RemoteAmmo < iApacheAmmo)
	{
		if(iApacheAmmo - EntInfo[ENTINDEX(pEntity)].RemoteAmmo <= 1)
		{
			NeoTFDisplayRemoteAmmo(pEntity, 1);
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough ammo to launch this weapon.\n");
			return;
		}
		if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_apachebomb"))
			return;

		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner != pEntity)
				continue;
			if(pCEnt->pev->iuser4)
			{
				NeoTFNoSpamTalkEntity(pEntity, "> You cannot launch weapons while in boost.\n");
				return;
			}
			if(pCEnt->pev->fuser4 != 0.0 && pCEnt->pev->fuser4 < 48.0)
			{
				NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to launch here.\n");
				return;
			}

			pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pMissile);
			pMissile->v.classname = MAKE_STRING("ntf_apachebomb");
			EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/glauncher2.wav",
							1.0, 0.8, 0, 100);
			SET_MODEL(pMissile, "models/bomblet.mdl");
			NEOFLAG(pMissile, 1);
			pMissile->v.movetype = MOVETYPE_TOSS;						// 6
			pMissile->v.solid    = SOLID_NOT;							// 0

			pMissile->v.origin  = pCEnt->pev->origin + Vector(0, 0, -48);
			pMissile->v.v_angle = pEntity->v.v_angle;
			pMissile->v.angles  = pEntity->v.v_angle;

			UTIL_MakeVectors(pMissile->v.v_angle);
			UTIL_MakeVectors(pMissile->v.angles);

			pMissile->v.velocity  = gpGlobals->v_forward * 600;
			pMissile->v.avelocity = g_vecZero;
			pMissile->v.dmg       = 250.0;								// 1364FC
			pMissile->v.owner     = pEntity;
			// 0008BE34: again an AND with 0x40, not with ~0x40.
			*(int *)&pMissile->v.effects &= 0x40;

			EntInfo[ENTINDEX(pEntity)].RemoteAmmo += 2;
			NeoTFDisplayRemoteAmmo(pEntity, 1);
			pMissile->v.nextthink = gpGlobals->time + 2.0;				// 136500 == 2.0 (double)

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pMissile));
			WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
			WRITE_BYTE(5);
			WRITE_BYTE(4);
			switch(pEntity->v.team)
			{
			case 1:  WRITE_BYTE(0);   WRITE_BYTE(127); WRITE_BYTE(255); break;
			case 2:  WRITE_BYTE(255); WRITE_BYTE(0);   WRITE_BYTE(0);   break;
			case 3:  WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(0);   break;
			case 4:  WRITE_BYTE(0);   WRITE_BYTE(255); WRITE_BYTE(0);   break;
			default: WRITE_BYTE(255); WRITE_BYTE(255); WRITE_BYTE(255); break;
			}
			WRITE_BYTE(120);
			MESSAGE_END();

			NeoTFLogCommand(pEntity, "ntf_reconremote_dropped_bomb");
		}
	}

	// ---- hellfire : guided missile ---------------------------------------
	if(!strcmp(Cmd_Argv(0), "hellfire") && pEntity->v.deadflag == 0
	&& EntInfo[ENTINDEX(pEntity)].RemoteAmmo < iApacheAmmo)
	{
		if(iApacheAmmo - EntInfo[ENTINDEX(pEntity)].RemoteAmmo <= 1)
		{
			NeoTFDisplayRemoteAmmo(pEntity, 1);
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough ammo to launch this weapon.\n");
			return;
		}
		if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_hellfire_missile"))
			return;

		pCEnt = NULL;
		while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
		{
			if(pCEnt->pev->owner != pEntity)
				continue;

			if(pCEnt->pev->iuser4)
			{
				NeoTFNoSpamTalkEntity(pEntity, "> You cannot launch weapons while in boost.\n");
				return;
			}
			if(pCEnt->pev->fuser4 != 0.0 && pCEnt->pev->fuser4 < 48.0)
			{
				NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to launch here.\n");
				return;
			}

			// 0008C12D: pev->enemy is the pre-locked target, else pick the
			// closest enemy inside 1024 units and a 10-degree cone.
			if(pCEnt->pev->enemy)
				pTarget = CBaseEntity::Instance(pCEnt->pev->enemy);
			else
				pTarget = GetClosestEnemy(pCEnt, pCEnt->pev->origin,
										  1024.0, 0.98480773f, true);	// 13650C / 136508

			if(!pTarget)
			{
				sprintf(szMsg, "No valid Targets in range.\n");
				ClientPrint(pEntity, HUD_PRINTCENTER, szMsg);
				return;
			}

			pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("tf_gl_grenade"));
			m_DispatchSpawn(pMissile);
			pMissile->v.classname = MAKE_STRING("ntf_hellfire_missile");
			pMissile->v.origin    = pCEnt->pev->origin + Vector(0, 0, -48);
			pMissile->v.owner     = pEntity;
			m_DispatchSpawn(pMissile);									// spawned twice, as shipped

			pMissile->v.avelocity = pCEnt->pev->avelocity;
			pMissile->v.angles    = pEntity->v.v_angle;
			pMissile->v.v_angle   = pEntity->v.v_angle;

			UTIL_MakeVectors(pMissile->v.v_angle);
			UTIL_MakeVectors(pMissile->v.angles);

			pMissile->v.velocity = gpGlobals->v_forward * 250;			// 1364FC == 250.0
			pMissile->v.euser1   = ENT(pTarget->pev);					// edict+788

			SET_MODEL(pMissile, "models/rpgrocket.mdl");
			NEOFLAG(pMissile, 1);
			EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/sgun1.wav",
							1.0, 0.8, 0, 100);

			UTIL_SetSize(VARS(pMissile), Vector(-8, -8, -4), Vector(8, 8, 4));

			pMissile->v.movetype  = MOVETYPE_FLY;						// 5
			pMissile->v.nextthink = gpGlobals->time + 0.1;
			pMissile->v.iuser1    = 0;
			pMissile->v.iuser2    = 0;
			pMissile->v.effects  &= ~EF_LIGHT;							// 0008C3F3 &= 0xBF
			pMissile->v.fuser1    = gpGlobals->time + 10.0;				// 1364F0 == 10.0
			pMissile->v.dmg       = 150.0;								// 136490

			szMsg[0] = 0;
			sprintf(szMsg, "FoxONE!!! Missile AWAY!!!\n");
			ClientPrint(pEntity, HUD_PRINTCENTER, szMsg);

			EntInfo[ENTINDEX(pEntity)].RemoteAmmo += 2;
			NeoTFDisplayRemoteAmmo(pEntity, 1);
			pMissile->v.nextthink = gpGlobals->time + 0.1;

			pMissile->v.rendermode = 0;
			pMissile->v.renderfx   = 19;
			pMissile->v.renderamt  = 255.0;
			switch(pEntity->v.team)
			{
			case 1:  pMissile->v.rendercolor = Vector(  0,   0, 255); break;
			case 2:  pMissile->v.rendercolor = Vector(255,   0,   0); break;
			case 3:  pMissile->v.rendercolor = Vector(255, 255,   0); break;
			case 4:  pMissile->v.rendercolor = Vector(  0, 255,   0); break;
			default: pMissile->v.rendercolor = Vector(255, 255, 255); break;
			}

			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMFOLLOW);
			WRITE_SHORT(ENTINDEX(pMissile));
			WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
			WRITE_BYTE(10);
			WRITE_BYTE(4);
			WRITE_BYTE(255);
			WRITE_BYTE(255);
			WRITE_BYTE(255);
			WRITE_BYTE(120);
			MESSAGE_END();

			NeoTFLogTriggerCommand(pEntity, "ntf_reconremote_hellfire_missile",
								   ENT(pTarget->pev));
		}
	}

	// ---- specialquadpowerup / apachenuke ---------------------------------
	// 0008C65C: the whole nuke arm is gated on the sign bit of Features.
	if(Features >= 0)
		return;

	if(strcmp(Cmd_Argv(0), "specialquadpowerup") && strcmp(Cmd_Argv(0), "apachenuke"))
		return;

	if(pEntity->v.deadflag || EntInfo[ENTINDEX(pEntity)].RemoteAmmo >= iApacheAmmo)
	{
		// 0008C710: out of ammo -- the status bar version only when
		// FEAT2 bit 0x20000 is on.
		if(pEntity->v.deadflag)
			return;
		if(Features & 0x20000)
			NeoTFSendStatusBarText(pEntity, "[Aircraft ammo remaining: 0]\n", 0, -1);
		else
			NeoTFNoSpamTalkEntity(pEntity, "> Your Aircraft is out of ammo.\n");
		return;
	}

	if(iApacheAmmo - EntInfo[ENTINDEX(pEntity)].RemoteAmmo <= 1)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Not enough ammo to launch this weapon.\n");
		NeoTFDisplayRemoteAmmo(pEntity, 1);
		return;
	}

	if(!NeoTFIsAuthorized(pEntity, AUTH_NUKE))							// 0008C80A  128
		return;

	NeoTFLogCommand(pEntity, "apachenuke");

	if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_apachenuke"))
		return;

	pCEnt = NULL;
	while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_reconremote")) != NULL)
	{
		if(pCEnt->pev->owner != pEntity)
			continue;

		if(pCEnt->pev->fuser4 != 0.0 && pCEnt->pev->fuser4 < 48.0)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to launch here.\n");
			return;
		}

		pMissile = CREATE_NAMED_ENTITY(MAKE_STRING("detpack"));			// 0008C8B0
		m_DispatchSpawn(pMissile);
		pMissile->v.classname = MAKE_STRING("ntf_apachenuke");
		EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/glauncher2.wav",
						1.0, 0.8, 0, 100);
		SET_MODEL(pMissile, "models/detpack.mdl");
		NEOFLAG(pMissile, 1);
		pMissile->v.movetype = MOVETYPE_TOSS;							// 6

		pMissile->v.origin      = pCEnt->pev->origin + Vector(0, 0, -48);
		pMissile->v.renderamt   = 255.0;
		pMissile->v.rendermode  = 0;
		pMissile->v.renderfx    = 19;
		pMissile->v.rendercolor = Vector(128, 128, 55);					// 136510 / 136514
		pMissile->v.solid       = SOLID_NOT;							// 0

		UTIL_SetSize(VARS(pMissile), Vector(-8, -8, -4), Vector(8, 8, 4));

		pMissile->v.v_angle   = pEntity->v.v_angle;
		pMissile->v.angles.x  = pEntity->v.v_angle.x;
		pMissile->v.angles.y  = pEntity->v.v_angle.y;
		pMissile->v.angles.x  = 0;
		pMissile->v.angles.z  = pEntity->v.v_angle.z;
		pMissile->v.angles.z  = 0;

		UTIL_MakeVectors(pMissile->v.v_angle);
		UTIL_MakeVectors(pMissile->v.angles);

		pMissile->v.velocity  = gpGlobals->v_forward * 600;
		pMissile->v.avelocity = g_vecZero;
		pMissile->v.dmg       = 700.0;									// 136518
		pMissile->v.owner     = pEntity;
		pMissile->v.effects  &= ~EF_LIGHT;								// 0008CB6D &= 0xBF

		EntInfo[ENTINDEX(pEntity)].RemoteAmmo += 2;

		EMIT_SOUND_DYN2(pMissile, CHAN_WEAPON, "weapons/mortar.wav",
						1.0, 0.8f, 0, 100);
		sprintf(szMsg, "...tick..tick..tick..tick...\n");
		ClientPrint(pEntity, HUD_PRINTCENTER, szMsg);

		UTIL_SpeakSound(pMissile->v.origin, 512, 32,
			"vox/bizwarn warning number(e10) you clear launch detected kill(e45) selected(e15) your ass goodbye");

		NeoTFDisplayRemoteAmmo(pEntity, 1);
		pMissile->v.health = gpGlobals->time + 30.0;					// 136520 == 30.0 (double)
		pMissile->v.iuser2 = 0;

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(ENTINDEX(pMissile));
		WRITE_SHORT(precached_models[PMDL_LASERBEAM]);
		WRITE_BYTE(5);
		WRITE_BYTE(4);
		WRITE_BYTE(0);
		WRITE_BYTE(127);
		WRITE_BYTE(255);
		WRITE_BYTE(120);
		MESSAGE_END();
	}
}
