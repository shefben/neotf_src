//
// engine.cpp
//

#include "extdll.h"
#include "util.h"

#include "dll.h"
#include "engine.h"

#include "neotf.h"

extern enginefuncs_t g_engfuncs;
extern int mod_id;


// messages created in RegUserMsg which will be "caught"
int message_VGUI = 0;
int message_ShowMenu = 0;
int message_WeaponList = 0;
int message_CurWeapon = 0;
int message_AmmoX = 0;
int message_WeapPickup = 0;
int message_AmmoPickup = 0;
int message_ItemPickup = 0;
int message_Health = 0;
int message_Battery = 0;  // Armor
int message_Damage = 0;
int message_Money = 0;  // for Counter-Strike
int message_DeathMsg = 0;
int message_TextMsg = 0;
int message_WarmUp = 0;      // for Front Line Force
int message_WinMessage = 0;  // for Front Line Force
int message_ScreenFade = 0;

// The rest of the table pfnRegUserMsg @0011C1E4 actually latches. Every one of
// these is read by pfnWriteByte / pfnWriteString / pfnMessageBegin below, so
// they are not decoration -- with them left at 0 those bodies compare
// CurrentMessage against 0 and misfire.
int message_SayText = 0;     // 0014DB60
int message_StatusText = 0;  // 0014DB68
int message_StatusValue = 0; // 0014DB6C
int message_SecAmmoVal = 0;  // 0014DB54
int message_TeamNames = 0;   // 0014DB9C
int message_HudText = 0;     // 0014DB58
int message_HudTextPro = 0;  // 0014DB5C
int message_MOTD = 0;        // 0014DB7C
int message_HideWeapon = 0;  // 0014DB8C
int message_StatusIcon = 0;  // 0014DBA4

typedef struct msg_s
{
	char Name[256];
} msg_t;

msg_t ma[512];

bool LogMessage;

int CurrentMessage;
int CurrentDest;
const float *CurrentOrigin;
edict_t *CurrentEdict;
int CurrentArg;
int LastIntArg;

static FILE *fp;

// szMsgStr1_813 @006D0AA0 -- a 128-byte file-scope buffer (the next object,
// ma, starts at 006D0B20). pfnWriteString parks the "#Disguise_asclass" /
// "#Disguise_asteam" selector here between WRITE_STRING arg 2 and arg 3.
static char szMsgStr1[128];

// Two words inside the 1116-byte .bss object the symbol table calls MapStart
// (0x00602460); these are +36 and +40. Relocation analysis says the only two
// functions that touch them are pfnWriteByte (below) and NeoTFDispatchSpawn,
// which resets them at map start -- so they are defined non-static here for
// neotf.cpp to extern once that reset lands.
int g_bTeamCountCaptured = 0;   // 0x00602484, a byte in the binary
int g_iTeamCount = 0;           // 0x00602488

//---------------------------------------------------------------------------
// Metamod plumbing.
//
// engine.cpp is compiled WITHOUT ..\metamod on the include path (metamod's
// sdk_util.h redefines ENT / OFFSET / FStrEq against dlls/util.h), so
// meta_api.h cannot be pulled in here. Only three things from it are needed.
// Forward-declaring the struct tag keeps gpMetaGlobals' mangled name identical
// to meta_api.cpp's definition without needing the layout.
//
// Every wrapper in the shipped .so ends with the same two-part convention,
// visible at e.g. 0011B336 / 0011B356 in pfnWriteShort:
//
//     if(!mr_meta)  <call the real engine function>;
//     ... bookkeeping ...
//     if(mr_meta)   gpMetaGlobals->mres = MRES_HANDLED;
//
// i.e. standalone game-DLL builds call the engine themselves, and Metamod
// builds do NOT -- they return MRES_HANDLED (2) and let Metamod make the call.
// Getting this backwards double-fires every engine call.
//---------------------------------------------------------------------------
struct meta_globals_s;
extern meta_globals_s *gpMetaGlobals;   // meta_api.cpp
extern bool mr_meta;                    // meta_api.cpp

// meta_globals_t::mres is the first member, and MRES_HANDLED == 2. This is the
// literal `mov dword ptr [eax], 2` the binary emits.
#define SET_MRES_HANDLED()  (*(int *)gpMetaGlobals = 2)
// meta_globals_t::orig_ret is at +12; META_RESULT_ORIG_RET(int) derefs it.
#define META_ORIG_RET_INT() (**(int **)((char *)gpMetaGlobals + 12))

// Set by pfnRegUserMsg_Post (meta_api.cpp) around its re-entry into
// pfnRegUserMsg. In the shipped .so this is ONE global (0x0014DB40) shared by
// both translation units.
// meta_api.cpp used to declare its own `static int meta_post`, which gave the
// two TUs separate objects and left the post-hook branch in pfnRegUserMsg
// below unreachable; it now carries `extern int meta_post;` instead.
int meta_post = 0;

//---------------------------------------------------------------------------
// Cross-module callees. Declared here rather than in a header on purpose --
// each signature is the one the defining .cpp already uses, so no overload is
// created (see NeoTFSetTeamName, whose mangled symbol says const char* but
// whose port definition in neotf.cpp says char*).
//---------------------------------------------------------------------------
extern void  NeoTFRoundOver(void);                                      // 0010F214
extern void  NeoTFRoundOverRestore(void);                               // 0010EB84
extern void  NeoTFSetTeamName(char *pszName, unsigned int iTeam);       // 0010E5A4
extern bool  NeoTFIsInvulnerable(edict_t *pEntity);                     // 0011093C
extern void  NeoTFInvulnerableMarker(edict_t *pEntity, float flTime);   // 00110654
extern void  UTIL_KillEntityByOwner(edict_t *pOwner, int iMode,
                                    char *pszClassname);                // 0012C0FC
extern float NTF_SetCvarLimits(const char *pszCvar, float flMin,
                               float flMax);                            // 00113AD4
extern void  NTF_RecordEmitSound(edict_t *pEntity, int iChannel,
                                 const char *pszSample);                // 00116190


int pfnPrecacheModel(char* s)
{
   return (*g_engfuncs.pfnPrecacheModel)(s);
}
int pfnPrecacheSound(char* s)
{
   return (*g_engfuncs.pfnPrecacheSound)(s);
}
void pfnSetModel(edict_t *e, const char *m)
{
   (*g_engfuncs.pfnSetModel)(e, m);
}
int pfnModelIndex(const char *m)
{
   return (*g_engfuncs.pfnModelIndex)(m);
}
int pfnModelFrames(int modelIndex)
{
   return (*g_engfuncs.pfnModelFrames)(modelIndex);
}
void pfnSetSize(edict_t *e, const float *rgflMin, const float *rgflMax)
{
   (*g_engfuncs.pfnSetSize)(e, rgflMin, rgflMax);
}
void pfnChangeLevel(char* s1, char* s2)
{
   (*g_engfuncs.pfnChangeLevel)(s1, s2);
}
void pfnGetSpawnParms(edict_t *ent)
{
   (*g_engfuncs.pfnGetSpawnParms)(ent);
}
void pfnSaveSpawnParms(edict_t *ent)
{
   (*g_engfuncs.pfnSaveSpawnParms)(ent);
}
float pfnVecToYaw(const float *rgflVector)
{
   return (*g_engfuncs.pfnVecToYaw)(rgflVector);
}
void pfnVecToAngles(const float *rgflVectorIn, float *rgflVectorOut)
{
   (*g_engfuncs.pfnVecToAngles)(rgflVectorIn, rgflVectorOut);
}
void pfnMoveToOrigin(edict_t *ent, const float *pflGoal, float dist, int iMoveType)
{
   (*g_engfuncs.pfnMoveToOrigin)(ent, pflGoal, dist, iMoveType);
}
void pfnChangeYaw(edict_t* ent)
{
   (*g_engfuncs.pfnChangeYaw)(ent);
}
void pfnChangePitch(edict_t* ent)
{
   (*g_engfuncs.pfnChangePitch)(ent);
}
edict_t* pfnFindEntityByString(edict_t *pEdictStartSearchAfter, const char *pszField, const char *pszValue)
{
   return (*g_engfuncs.pfnFindEntityByString)(pEdictStartSearchAfter, pszField, pszValue);
}
int pfnGetEntityIllum(edict_t* pEnt)
{
   return (*g_engfuncs.pfnGetEntityIllum)(pEnt);
}
edict_t* pfnFindEntityInSphere(edict_t *pEdictStartSearchAfter, const float *org, float rad)
{
   return (*g_engfuncs.pfnFindEntityInSphere)(pEdictStartSearchAfter, org, rad);
}
edict_t* pfnFindClientInPVS(edict_t *pEdict)
{
   return (*g_engfuncs.pfnFindClientInPVS)(pEdict);
}
edict_t* pfnEntitiesInPVS(edict_t *pplayer)
{
   return (*g_engfuncs.pfnEntitiesInPVS)(pplayer);
}
void pfnMakeVectors(const float *rgflVector)
{
   (*g_engfuncs.pfnMakeVectors)(rgflVector);
}
void pfnAngleVectors(const float *rgflVector, float *forward, float *right, float *up)
{
   (*g_engfuncs.pfnAngleVectors)(rgflVector, forward, right, up);
}
edict_t* pfnCreateEntity(void)
{
   edict_t *pent = (*g_engfuncs.pfnCreateEntity)();
   return pent;
}
void pfnRemoveEntity(edict_t* e)
{
   (*g_engfuncs.pfnRemoveEntity)(e);
}
edict_t* pfnCreateNamedEntity(int className)
{
   edict_t *pent = (*g_engfuncs.pfnCreateNamedEntity)(className);
   return pent;
}
void pfnMakeStatic(edict_t *ent)
{
   (*g_engfuncs.pfnMakeStatic)(ent);
}
int pfnEntIsOnFloor(edict_t *e)
{
   return (*g_engfuncs.pfnEntIsOnFloor)(e);
}
int pfnDropToFloor(edict_t* e)
{
   return (*g_engfuncs.pfnDropToFloor)(e);
}
int pfnWalkMove(edict_t *ent, float yaw, float dist, int iMode)
{
   return (*g_engfuncs.pfnWalkMove)(ent, yaw, dist, iMode);
}
void pfnSetOrigin(edict_t *e, const float *rgflOrigin)
{
   (*g_engfuncs.pfnSetOrigin)(e, rgflOrigin);
}
//  pfnEmitSound @ 0011a738  (pfnEmitSound__FP7edict_siPCcffii)
//  NTF_RecordEmitSound is one of the three functions that is genuinely EMPTY
//  (7 bytes) in the shipped binary -- the call site at 0011A750 is real and is
//  reproduced; the empty callee is correct, not a stub.
void pfnEmitSound(edict_t *entity, int channel, const char *sample, /*int*/float volume, float attenuation, int fFlags, int pitch)
{
	NTF_RecordEmitSound(entity, channel, sample);

	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return;
	}
	(*g_engfuncs.pfnEmitSound)(entity, channel, sample, volume, attenuation, fFlags, pitch);
}
void pfnEmitAmbientSound(edict_t *entity, float *pos, const char *samp, float vol, float attenuation, int fFlags, int pitch)
{
   (*g_engfuncs.pfnEmitAmbientSound)(entity, pos, samp, vol, attenuation, fFlags, pitch);
}
void pfnTraceLine(const float *v1, const float *v2, int fNoMonsters, edict_t *pentToSkip, TraceResult *ptr)
{
   (*g_engfuncs.pfnTraceLine)(v1, v2, fNoMonsters, pentToSkip, ptr);
}
void pfnTraceToss(edict_t* pent, edict_t* pentToIgnore, TraceResult *ptr)
{
   (*g_engfuncs.pfnTraceToss)(pent, pentToIgnore, ptr);
}
int pfnTraceMonsterHull(edict_t *pEdict, const float *v1, const float *v2, int fNoMonsters, edict_t *pentToSkip, TraceResult *ptr)
{
   return (*g_engfuncs.pfnTraceMonsterHull)(pEdict, v1, v2, fNoMonsters, pentToSkip, ptr);
}
void pfnTraceHull(const float *v1, const float *v2, int fNoMonsters, int hullNumber, edict_t *pentToSkip, TraceResult *ptr)
{
   (*g_engfuncs.pfnTraceHull)(v1, v2, fNoMonsters, hullNumber, pentToSkip, ptr);
}
void pfnTraceModel(const float *v1, const float *v2, int hullNumber, edict_t *pent, TraceResult *ptr)
{
   (*g_engfuncs.pfnTraceModel)(v1, v2, hullNumber, pent, ptr);
}
const char *pfnTraceTexture(edict_t *pTextureEntity, const float *v1, const float *v2 )
{
   return (*g_engfuncs.pfnTraceTexture)(pTextureEntity, v1, v2);
}
void pfnTraceSphere(const float *v1, const float *v2, int fNoMonsters, float radius, edict_t *pentToSkip, TraceResult *ptr)
{
   (*g_engfuncs.pfnTraceSphere)(v1, v2, fNoMonsters, radius, pentToSkip, ptr);
}
void pfnGetAimVector(edict_t* ent, float speed, float *rgflReturn)
{
   (*g_engfuncs.pfnGetAimVector)(ent, speed, rgflReturn);
}
void pfnServerCommand(char* str)
{
   (*g_engfuncs.pfnServerCommand)(str);
}
void pfnServerExecute(void)
{
   (*g_engfuncs.pfnServerExecute)();
}
void pfnClientCommand(edict_t* pEdict, char* szFmt, ...)
{
	va_list ap;
	va_start(ap, szFmt);
	(*g_engfuncs.pfnClientCommand)(pEdict, szFmt, ap);
	va_end(ap);
}
void pfnParticleEffect(const float *org, const float *dir, float color, float count)
{
   (*g_engfuncs.pfnParticleEffect)(org, dir, color, count);
}
void pfnLightStyle(int style, char* val)
{
   (*g_engfuncs.pfnLightStyle)(style, val);
}
//  pfnDecalIndex @ 0011ab18  (pfnDecalIndex__FPCc)
//  The log gate is re-read from the cvar on every call (0011AB2B); do not cache
//  it. Note this wrapper uses the file-scope `fp`, not a local, unlike the
//  WRITE_* wrappers -- 0011AB76 stores the fopen result to ds:fp.
int pfnDecalIndex(const char *name)
{
	if(Features & FEAT_DEVMODE)                        // 0011AB22 test Features+1,2
	{
		// 0011AB3A: fldz / fucompp / and ah,45h / cmp ah,40h / jz  ==  "== 0"
		if(CVAR_GET_FLOAT("ntf_logengmsg") != 0)
			LogMessage = 1;
		else
			LogMessage = 0;
	}
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "DECAL LOADED: <%s>\n", name);
		fclose(fp);
	}

	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return 0;
	}
	return (*g_engfuncs.pfnDecalIndex)(name);
}
int pfnPointContents(const float *rgflVector)
{
   return (*g_engfuncs.pfnPointContents)(rgflVector);
}
//  pfnMessageBegin @ 0011abf8  (pfnMessageBegin__FiiPCfP7edict_s)
void pfnMessageBegin(int msg_dest, int msg_type, const float *pOrigin, edict_t *ed)
{
	FILE *fp;

	CurrentMessage = msg_type;
	CurrentDest = msg_dest;
	CurrentOrigin = pOrigin;
	CurrentEdict = ed;
	CurrentArg = 0;
	LastIntArg = 0;

	if(Features & FEAT_DEVMODE)                        // 0011AC37 test Features+1,2
	{
		// 0011AC4F: fldz / fucompp / and ah,45h / cmp ah,40h / jz  ==  "== 0"
		if(CVAR_GET_FLOAT("ntf_logengmsg") != 0)
			LogMessage = 1;
		else
			LogMessage = 0;
	}
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		// 0011ACA8..0011ACC3 push exactly six values for five conversions: the
		// %f eats (pOrigin, ENTINDEX(ed)) as one double and the trailing %d
		// reads past the argument list. That is the 1.9 source as written, and
		// it only runs with ntf_logengmsg set in dev mode -- reproduced as-is.
		fprintf(fp, "MESSAGE_BEGIN: <%s> - <%d><%d><%f><%d>\n", ma[msg_type].Name, msg_dest, msg_type, pOrigin, ENTINDEX(ed));
		fclose(fp);
	}

	// 0011ACD7 -- StatusValue restarts the status-bar refresh clock.
	if(CurrentMessage == message_StatusValue)
		EntTimes[ENTINDEX(CurrentEdict)].StatusBarA = gpGlobals->time;

	if(!mr_meta)
		(*g_engfuncs.pfnMessageBegin)(msg_dest, msg_type, pOrigin, ed);
	CurrentArg++;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnMessageEnd @ 0011ad4c  (pfnMessageEnd__Fv)
void pfnMessageEnd(void)
{
	FILE *fp;

	CurrentMessage = NULL;
	CurrentDest = NULL;
	CurrentOrigin = NULL;
	CurrentEdict = NULL;
	CurrentArg = 0;
	LastIntArg = 0;

	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "MESSAGE_END\n");
		fclose(fp);
	}

	// 0011ADC9 -- this one is a true if/else, not the usual split pair.
	if(mr_meta)
		SET_MRES_HANDLED();
	else
		(*g_engfuncs.pfnMessageEnd)();
}

//  pfnWriteByte @ 0011adf0  (pfnWriteByte__Fi)
//
//  The 1.1 "intercept grenade type 2 and rewrite the flashbang count" hack is
//  gone in 1.9; what replaced it is the SecAmmoVal (type, amount) pair state
//  machine below, which mirrors the client's grenade counters into CurrAmmo and
//  substitutes the ntf_flashgren_ammo cvar for the sniper's second grenade.
void pfnWriteByte(int iValue)
{
	FILE *fp;
	// Function-scope statics; the binary keeps them as six separate globals
	// (state_789 @0014DBA8, type_790 @006D0A80, amount_791 @006D0A84,
	//  index_792 @006D0A88, state_793 @0014DBAC, amount_794 @006D0A8C).
	static int iSecState = 0;
	static int iSecType = 0;
	static int iSecAmount = 0;
	static int iAmmoIndex = 0;
	static int iAmmoState = 0;
	static int iAmmoAmount = 0;

	int iOut = iValue;                                 // esi -- what actually goes out

	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_BYTE: <%d>\n", iValue);
		fclose(fp);
	}

	// 0011AE37 -- SecAmmoVal arrives as two bytes: grenade slot then count.
	if(CurrentMessage == message_SecAmmoVal && CurrentDest == 1)
	{
		// Both reads happen before the state test (0011AE71 / 0011AE95).
		int iOldGren1 = CurrAmmo[ENTINDEX(CurrentEdict)][32];
		int iOldGren2 = CurrAmmo[ENTINDEX(CurrentEdict)][33];

		if(!iSecState)
		{
			iSecState = 1;
			iSecType = iValue;
		}
		else if(iSecState == 1)
		{
			iSecState = 0;
			iSecAmount = iValue;

			if(!iSecType)
			{
				if(iValue != CurrAmmo[ENTINDEX(CurrentEdict)][36])
					CurrAmmo[ENTINDEX(CurrentEdict)][36] = iOldGren1;
				CurrAmmo[ENTINDEX(CurrentEdict)][32] = iSecAmount;
				EntBool[ENTINDEX(CurrentEdict)].unk_13 = 0;
			}
			else if(iSecType == 1)
			{
				// 0011AF71 -- pev->playerclass, edict+0x28C
				if(CurrentEdict->v.playerclass == CLASS_SNIPER && (Features & FEAT_FLASHGREN))
				{
					// 0011AFA3 fnstcw/or 0C00h/fistp == truncating (int) cast
					CurrAmmo[ENTINDEX(CurrentEdict)][33] =
						(int)NTF_SetCvarLimits("ntf_flashgren_ammo", 0, 4.0);
				}
				else
				{
					if(iValue != CurrAmmo[ENTINDEX(CurrentEdict)][37])
						CurrAmmo[ENTINDEX(CurrentEdict)][37] = iOldGren2;
					CurrAmmo[ENTINDEX(CurrentEdict)][33] = iSecAmount;
				}
			}
		}
	}

	// 0011B046 -- message id 23 is hardcoded in the binary (not one of the
	// latched message_* ids). TFC's "the round is over" broadcast.
	if(CurrentMessage == 23 && CurrentArg == 2 && CurrentDest == 2
	   && iValue == 1 && LastIntArg == 125)
	{
		// 0011B06F: mov ebx,1 / call / dec ebx / jns -- NeoTFRoundOver runs
		// TWICE. Deliberate in 1.9, reproduced.
		for(int i = 1; i >= 0; i--)
			NeoTFRoundOver();
		NeoTFRoundOverRestore();
	}

	// 0011B081 -- track the active weapon id for NTF_MedicHealScanner.
	if(CurrentMessage == message_CurWeapon && CurrentArg == 2
	   && LastIntArg == 1 && CurrentDest == 1)
	{
		if(EntInfo2[ENTINDEX(CurrentEdict)].CurWeapon > 0)
			EntInfo2[ENTINDEX(CurrentEdict)].CurWeapon = 0;
		EntInfo2[ENTINDEX(CurrentEdict)].CurWeapon = iValue;
	}

	// 0011B113 -- AmmoX arrives as two bytes: ammo index then count.
	if(CurrentMessage == message_AmmoX && CurrentDest == 1)
	{
		if(!iAmmoState)
		{
			iAmmoState = 1;
			iAmmoIndex = iValue;
		}
		else if(iAmmoState == 1)
		{
			iAmmoState = 0;
			iAmmoAmount = iValue;
			CurrAmmo[ENTINDEX(CurrentEdict)][iAmmoIndex] = iAmmoAmount;
		}
	}

	// 0011B188 -- the first TeamNames byte is the team count; latch it once.
	if(CurrentMessage == message_TeamNames && CurrentArg == 1 && !g_bTeamCountCaptured)
	{
		g_iTeamCount = iValue;
		g_bTeamCountCaptured = 1;
	}

	// 0011B1B4
	if(CurrentMessage == message_HideWeapon && CurrentArg == 1)
		EntInfo2[ENTINDEX(CurrentEdict)].HideWeapon = iValue;

	// 0011B1EC -- "ntf_impulse hudprintfix": rewrite HUD_PRINTNOTIFY (1) into
	// HUD_PRINTTALK (3) for players who asked for it.
	if(CurrentMessage == message_TextMsg && CurrentArg == 1 && iValue == 1)
	{
		if(PlayerVar[ENTINDEX(CurrentEdict) - 1].hudprintfix == 1)
			iOut = 3;
	}

	if(!mr_meta)
		(*g_engfuncs.pfnWriteByte)(iOut);
	CurrentArg++;
	LastIntArg = iOut;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteChar @ 0011b26c  (pfnWriteChar__Fi)
void pfnWriteChar(int iValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_CHAR: <%d>\n", iValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteChar)(iValue);
	CurrentArg++;
	LastIntArg = iValue;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteShort @ 0011b2f0  (pfnWriteShort__Fi)
void pfnWriteShort(int iValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_SHORT: <%d>\n", iValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteShort)(iValue);
	CurrentArg++;
	LastIntArg = iValue;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteLong @ 0011b37c  (pfnWriteLong__Fi)
void pfnWriteLong(int iValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_LONG: <%d>\n", iValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteLong)(iValue);
	CurrentArg++;
	LastIntArg = iValue;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteAngle @ 0011b400  (pfnWriteAngle__Ff)
//  No LastIntArg update here or in pfnWriteCoord -- the binary only bumps
//  CurrentArg (0011B45D).
void pfnWriteAngle(float flValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_ANGLE: <%f>\n", flValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteAngle)(flValue);
	CurrentArg++;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteCoord @ 0011b480  (pfnWriteCoord__Ff)
void pfnWriteCoord(float flValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_COORD: <%f>\n", flValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteCoord)(flValue);
	CurrentArg++;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteString @ 0011b500  (pfnWriteString__FPCc)
//
//  This is the gameplay hook. NeoTF has no client DLL, so it learns what TFC
//  told the player by reading TFC's own outgoing HUD strings back out of the
//  message stream: spy disguises (TextMsg), invulnerability (#Item_pentfade /
//  #rock_protected), round end (#hunted_target_killed), pyro fire
//  (#Pyro_onfire) and the caltrop status icon.
void pfnWriteString(const char *sz)
{
	FILE *fp;

	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_STRING: <%s>\n", sz);
		fclose(fp);
	}

	// 0011B547 -- StatusText arg 2 is the status-bar format string.
	if(CurrentMessage == message_StatusText && LastIntArg == 2)
		strncpy(EntChar[ENTINDEX(CurrentEdict)], sz, 127);

	// 0011B595 -- HudTextPro is parked and re-sent 0.15 s later (dbl_1476F8).
	if(CurrentMessage == message_HudTextPro)
	{
		strncpy(&EntChar[ENTINDEX(CurrentEdict)][416], sz, 127);
		EntTimes[ENTINDEX(CurrentEdict)].unk_128 = gpGlobals->time + 0.15;
	}

	// 0011B606 -- TeamNames strings arrive one per WRITE_STRING after the count.
	if(CurrentMessage == message_TeamNames)
		NeoTFSetTeamName((char *)sz, CurrentArg - 1);

	if(CurrentMessage == message_TextMsg)
	{
		// 0011B63A
		if(LastIntArg == 1 && !strcmp(sz, "#hunted_target_killed"))
		{
			// 0011B65B -- twice, as in pfnWriteByte. Deliberate.
			for(int i = 1; i >= 0; i--)
				NeoTFRoundOver();
			NeoTFRoundOverRestore();
		}
		// 0011B66D -- the binary re-tests CurrentMessage here; kept.
		if(CurrentMessage == message_TextMsg && LastIntArg == 1
		   && !strcmp(sz, "#Item_pentfade") && !NeoTFIsInvulnerable(CurrentEdict))
			NeoTFInvulnerableMarker(CurrentEdict, 30.0);      // flt_147700
	}

	// 0011B6CD
	if(CurrentMessage == message_HudText && !strcmp(sz, "#rock_protected")
	   && !NeoTFIsInvulnerable(CurrentEdict))
		NeoTFInvulnerableMarker(CurrentEdict, 30.0);          // flt_147700

	if(CurrentMessage == message_TextMsg)
	{
		// 0011B735 -- being set on fire kills your deployed freezethrower.
		if(LastIntArg == 4 && !strcmp(sz, "#Pyro_onfire"))
		{
			UTIL_KillEntityByOwner(CurrentEdict, 2, "ntf_freezethrower");
			EntTimes[ENTINDEX(CurrentEdict)].NextHeal = gpGlobals->time + 5.0;  // dbl_147708
		}

		// 0011B79A -- spy disguise tracking. Only for the spy himself
		// (pev->playerclass == 8) and only on the two personal message dests.
		if(CurrentMessage == message_TextMsg
		   && (CurrentDest == 1 || CurrentDest == 8)
		   && CurrentEdict->v.playerclass == CLASS_SPY)
		{
			if(CurrentArg == 2)
			{
				bool bHandled = false;

				if(LastIntArg == 4)
				{
					// 0011B7EB
					if(!strcmp(sz, "#Disguise_Lost") || !strcmp(sz, "#Disguise_resetclass"))
					{
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_SPY;
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseIndex = CurrentEdict->v.team;
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseTeam = 0;
						szMsgStr1[0] = 0;
						bHandled = true;
					}
					// 0011B870
					else if(!strcmp(sz, "#Disguise_resetteam"))
					{
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseIndex = CurrentEdict->v.team;
						if(SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass == CLASS_SPY)
							SpyInfo[ENTINDEX(CurrentEdict)].DisguiseTeam = 0;
						else
							SpyInfo[ENTINDEX(CurrentEdict)].DisguiseTeam = 1;
						szMsgStr1[0] = 0;
						bHandled = true;
					}
				}

				// 0011B8F1 -- remember which "disguise as ..." prompt this was,
				// because the value arrives in the NEXT WRITE_STRING.
				if(!bHandled && LastIntArg == 1
				   && (!strcmp(sz, "#Disguise_asclass") || !strcmp(sz, "#Disguise_asteam")))
				{
					szMsgStr1[0] = 0;
					strncpy(szMsgStr1, sz, 127);
				}
			}
			else if(CurrentArg == 3)
			{
				// 0011B96A
				if(!strcmp(szMsgStr1, "#Disguise_asclass"))
				{
					if(!strcmp(sz, "#Scout"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_SCOUT;
					else if(!strcmp(sz, "#Sniper"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_SNIPER;
					else if(!strcmp(sz, "#Soldier"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_SOLDIER;
					else if(!strcmp(sz, "#Demoman"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_DEMOMAN;
					else if(!strcmp(sz, "#Medic"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_MEDIC;
					else if(!strcmp(sz, "#HWGuy"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_HWGUY;
					else if(!strcmp(sz, "#Pyro"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_PYRO;
					else if(!strcmp(sz, "#Spy"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_SPY;
					else if(!strcmp(sz, "#Engineer"))
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass = CLASS_ENGINEER;
					szMsgStr1[0] = 0;                     // 0011BD0E
				}
				// 0011BBC0
				else if(!strcmp(szMsgStr1, "#Disguise_asteam"))
				{
					SpyInfo[ENTINDEX(CurrentEdict)].DisguiseIndex = strtol(sz, NULL, 10);
					// DisguiseTeam is the "disguised as somebody else" flag:
					// clear only when the disguise is his own team AND his own
					// class. 0011BCCA / 0011BCCF.
					if(SpyInfo[ENTINDEX(CurrentEdict)].DisguiseIndex == CurrentEdict->v.team
					   && SpyInfo[ENTINDEX(CurrentEdict)].DisguiseClass == CLASS_SPY)
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseTeam = 0;
					else
						SpyInfo[ENTINDEX(CurrentEdict)].DisguiseTeam = 1;
					szMsgStr1[0] = 0;                     // 0011BD0E
				}
			}
		}
	}

	// 0011BD15 -- the caltrop status icon is the only writer of EntBool+16.
	// (NOTE: ntf_specials.cpp calls the matching read a "DEAD BRANCH" on the
	// grounds that nothing sets the field; that analysis came from .rel.text
	// addends, and both stores here go through a base register loaded once at
	// 0011BD63 / 0011BDAB, so they carry no relocation of their own.)
	if(CurrentMessage == message_StatusIcon && !strcmp(sz, "dmg_caltrop"))
	{
		if(LastIntArg == 1)
		{
			if(!EntBool[ENTINDEX(CurrentEdict)].AntiGrenHeal)
				EntBool[ENTINDEX(CurrentEdict)].AntiGrenHeal = 1;
		}
		else
		{
			if(EntBool[ENTINDEX(CurrentEdict)].AntiGrenHeal)
				EntBool[ENTINDEX(CurrentEdict)].AntiGrenHeal = 0;
		}
	}

	if(!mr_meta)
		(*g_engfuncs.pfnWriteString)(sz);
	CurrentArg++;
	if(mr_meta)
		SET_MRES_HANDLED();
}

//  pfnWriteEntity @ 0011be1c  (pfnWriteEntity__Fi)
void pfnWriteEntity(int iValue)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "\tWRITE_ENTITY: <%d>\n", iValue);
		fclose(fp);
	}
	if(!mr_meta)
		(*g_engfuncs.pfnWriteEntity)(iValue);
	CurrentArg++;
	LastIntArg = iValue;
	if(mr_meta)
		SET_MRES_HANDLED();
}
void pfnCVarRegister(cvar_t *pCvar)
{
   (*g_engfuncs.pfnCVarRegister)(pCvar);
}
float pfnCVarGetFloat(const char *szVarName)
{
   return (*g_engfuncs.pfnCVarGetFloat)(szVarName);
}
const char* pfnCVarGetString(const char *szVarName)
{
   return (*g_engfuncs.pfnCVarGetString)(szVarName);
}
void pfnCVarSetFloat(const char *szVarName, float flValue)
{
   (*g_engfuncs.pfnCVarSetFloat)(szVarName, flValue);
}
void pfnCVarSetString(const char *szVarName, const char *szValue)
{
   (*g_engfuncs.pfnCVarSetString)(szVarName, szValue);
}
void* pfnPvAllocEntPrivateData(edict_t *pEdict, int32 cb)
{
   return (*g_engfuncs.pfnPvAllocEntPrivateData)(pEdict, cb);
}
void* pfnPvEntPrivateData(edict_t *pEdict)
{
   return (*g_engfuncs.pfnPvEntPrivateData)(pEdict);
}
void pfnFreeEntPrivateData(edict_t *pEdict)
{
   (*g_engfuncs.pfnFreeEntPrivateData)(pEdict);
}
const char* pfnSzFromIndex(int iString)
{
   return (*g_engfuncs.pfnSzFromIndex)(iString);
}
int pfnAllocString(const char *szValue)
{
   return (*g_engfuncs.pfnAllocString)(szValue);
}
entvars_t* pfnGetVarsOfEnt(edict_t *pEdict)
{
   return (*g_engfuncs.pfnGetVarsOfEnt)(pEdict);
}
edict_t* pfnPEntityOfEntOffset(int iEntOffset)
{
   return (*g_engfuncs.pfnPEntityOfEntOffset)(iEntOffset);
}
int pfnEntOffsetOfPEntity(const edict_t *pEdict)
{
   return (*g_engfuncs.pfnEntOffsetOfPEntity)(pEdict);
}
int pfnIndexOfEdict(const edict_t *pEdict)
{
   return (*g_engfuncs.pfnIndexOfEdict)(pEdict);
}
edict_t* pfnPEntityOfEntIndex(int iEntIndex)
{
   return (*g_engfuncs.pfnPEntityOfEntIndex)(iEntIndex);
}
edict_t* pfnFindEntityByVars(entvars_t* pvars)
{
   return (*g_engfuncs.pfnFindEntityByVars)(pvars);
}
void* pfnGetModelPtr(edict_t* pEdict)
{
   return (*g_engfuncs.pfnGetModelPtr)(pEdict);
}
//  pfnRegUserMsg @ 0011c1e4  (pfnRegUserMsg__FPCci)
//
//  Under Metamod the pre-hook cannot learn the id -- the engine has not run
//  yet -- so it supercedes nothing, returns MRES_HANDLED and bails. The _Post
//  hook in meta_api.cpp then sets meta_post and calls straight back in here,
//  and this time the id is taken out of META_RESULT_ORIG_RET(int).
int pfnRegUserMsg(const char *pszName, int iSize)
{
	int msg;

	if(mr_meta)                                        // 0011C1ED
	{
		if(!meta_post)
		{
			SET_MRES_HANDLED();
			return 0;
		}
		msg = META_ORIG_RET_INT();                     // 0011C211  [gpMetaGlobals+12]
	}
	else
	{
		msg = (*g_engfuncs.pfnRegUserMsg)(pszName, iSize);
	}

	// 0011C237: fldz / fld [gpGlobals+14h] / fucompp / and ah,45h / cmp ah,40h
	// / jz  --  gpGlobals->deathmatch != 0. Listen servers running single
	// player never latch any of these.
	if(gpGlobals->deathmatch != 0)
	{
		if(!strcmp(pszName, "WeaponList"))
			message_WeaponList = msg;
		else if(!strcmp(pszName, "CurWeapon"))
			message_CurWeapon = msg;
		else if(!strcmp(pszName, "AmmoX"))
			message_AmmoX = msg;
		else if(!strcmp(pszName, "AmmoPickup"))
			message_AmmoPickup = msg;
		else if(!strcmp(pszName, "WeapPickup"))
			message_WeapPickup = msg;
		else if(!strcmp(pszName, "ItemPickup"))
			message_ItemPickup = msg;
		else if(!strcmp(pszName, "Health"))
			message_Health = msg;
		else if(!strcmp(pszName, "Battery"))
			message_Battery = msg;
		else if(!strcmp(pszName, "Damage"))
			message_Damage = msg;
		else if(!strcmp(pszName, "DeathMsg"))
			message_DeathMsg = msg;
		else if(!strcmp(pszName, "SayText"))
			message_SayText = msg;
		else if(!strcmp(pszName, "ScreenFade"))
			message_ScreenFade = msg;
		else if(!strcmp(pszName, "TextMsg"))
			message_TextMsg = msg;
		else if(!strcmp(pszName, "StatusText"))
			message_StatusText = msg;
		else if(!strcmp(pszName, "StatusValue"))
			message_StatusValue = msg;
		else if(!strcmp(pszName, "SecAmmoVal"))
			message_SecAmmoVal = msg;
		else if(!strcmp(pszName, "TeamNames"))
			message_TeamNames = msg;
		else if(!strcmp(pszName, "HudText"))
			message_HudText = msg;
		else if(!strcmp(pszName, "HudTextPro"))
			message_HudTextPro = msg;
		else if(!strcmp(pszName, "MOTD"))
			message_MOTD = msg;
		else if(!strcmp(pszName, "HideWeapon"))
			message_HideWeapon = msg;
		else if(!strcmp(pszName, "StatusIcon"))
			message_StatusIcon = msg;
	}

	sprintf(ma[msg].Name, "%s", pszName);              // 0011C52C
	return msg;
}
void pfnAnimationAutomove(const edict_t* pEdict, float flTime)
{
   (*g_engfuncs.pfnAnimationAutomove)(pEdict, flTime);
}
void pfnGetBonePosition(const edict_t* pEdict, int iBone, float *rgflOrigin, float *rgflAngles )
{
   (*g_engfuncs.pfnGetBonePosition)(pEdict, iBone, rgflOrigin, rgflAngles);
}
uint32 pfnFunctionFromName( const char *pName )
{
   return (*g_engfuncs.pfnFunctionFromName)(pName);
}
const char *pfnNameForFunction( uint32 function )
{
   return (*g_engfuncs.pfnNameForFunction)(function);
}
void pfnClientPrintf( edict_t* pEdict, PRINT_TYPE ptype, const char *szMsg )
{
   (*g_engfuncs.pfnClientPrintf)(pEdict, ptype, szMsg);
}
void pfnServerPrint( const char *szMsg )
{
   (*g_engfuncs.pfnServerPrint)(szMsg);
}
void pfnGetAttachment(const edict_t *pEdict, int iAttachment, float *rgflOrigin, float *rgflAngles )
{
   (*g_engfuncs.pfnGetAttachment)(pEdict, iAttachment, rgflOrigin, rgflAngles);
}
void pfnCRC32_Init(CRC32_t *pulCRC)
{
   (*g_engfuncs.pfnCRC32_Init)(pulCRC);
}
void pfnCRC32_ProcessBuffer(CRC32_t *pulCRC, void *p, int len)
{
   (*g_engfuncs.pfnCRC32_ProcessBuffer)(pulCRC, p, len);
}
void pfnCRC32_ProcessByte(CRC32_t *pulCRC, unsigned char ch)
{
   (*g_engfuncs.pfnCRC32_ProcessByte)(pulCRC, ch);
}
CRC32_t pfnCRC32_Final(CRC32_t pulCRC)
{
   return (*g_engfuncs.pfnCRC32_Final)(pulCRC);
}
int32 pfnRandomLong(int32 lLow, int32 lHigh)
{
   return (*g_engfuncs.pfnRandomLong)(lLow, lHigh);
}
float pfnRandomFloat(float flLow, float flHigh)
{
   return (*g_engfuncs.pfnRandomFloat)(flLow, flHigh);
}
void pfnSetView(const edict_t *pClient, const edict_t *pViewent )
{
   (*g_engfuncs.pfnSetView)(pClient, pViewent);
}
float pfnTime( void )
{
   return (*g_engfuncs.pfnTime)();
}
void pfnCrosshairAngle(const edict_t *pClient, float pitch, float yaw)
{
   (*g_engfuncs.pfnCrosshairAngle)(pClient, pitch, yaw);
}
byte *pfnLoadFileForMe(char *filename, int *pLength)
{
   return (*g_engfuncs.pfnLoadFileForMe)(filename, pLength);
}
void pfnFreeFile(void *buffer)
{
   (*g_engfuncs.pfnFreeFile)(buffer);
}
void pfnEndSection(const char *pszSectionName)
{
   (*g_engfuncs.pfnEndSection)(pszSectionName);
}
int pfnCompareFileTime(char *filename1, char *filename2, int *iCompare)
{
   return (*g_engfuncs.pfnCompareFileTime)(filename1, filename2, iCompare);
}
void pfnGetGameDir(char *szGetGameDir)
{
   (*g_engfuncs.pfnGetGameDir)(szGetGameDir);
}
void pfnCvar_RegisterVariable(cvar_t *variable)
{
   (*g_engfuncs.pfnCvar_RegisterVariable)(variable);
}
void pfnFadeClientVolume(const edict_t *pEdict, int fadePercent, int fadeOutSeconds, int holdTime, int fadeInSeconds)
{
   (*g_engfuncs.pfnFadeClientVolume)(pEdict, fadePercent, fadeOutSeconds, holdTime, fadeInSeconds);
}
void pfnSetClientMaxspeed(const edict_t *pEdict, float fNewMaxspeed)
{
   (*g_engfuncs.pfnSetClientMaxspeed)(pEdict, fNewMaxspeed);
}
edict_t * pfnCreateFakeClient(const char *netname)
{
   return (*g_engfuncs.pfnCreateFakeClient)(netname);
}
void pfnRunPlayerMove(edict_t *fakeclient, const float *viewangles, float forwardmove, float sidemove, float upmove, unsigned short buttons, byte impulse, byte msec )
{
   (*g_engfuncs.pfnRunPlayerMove)(fakeclient, viewangles, forwardmove, sidemove, upmove, buttons, impulse, msec);
}
int pfnNumberOfEntities(void)
{
   return (*g_engfuncs.pfnNumberOfEntities)();
}
//  pfnGetInfoKeyBuffer @ 0011cb7c  (pfnGetInfoKeyBuffer__FP7edict_s)
char* pfnGetInfoKeyBuffer(edict_t *e)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "KEYBUF <pfnGetInfoKeyBuffer> <Entindex: %d>\n", ENTINDEX(e));
		fclose(fp);
	}
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return NULL;
	}
	return (*g_engfuncs.pfnGetInfoKeyBuffer)(e);
}

//  pfnInfoKeyValue @ 0011cbfc  (pfnInfoKeyValue__FPcT0)
char* pfnInfoKeyValue(char *infobuffer, char *key)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "KEYBUF <pfnInfoKeyValue> %s %s\n", infobuffer, key);
		fclose(fp);
	}
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return NULL;
	}
	return (*g_engfuncs.pfnInfoKeyValue)(infobuffer, key);
}

//  pfnSetKeyValue @ 0011cc78  (pfnSetKeyValue__FPcN20)
void pfnSetKeyValue(char *infobuffer, char *key, char *value)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "KEYBUF <pfnSetKeyValue> <Key: %s> <Value: %s>\n", key, value);
		fclose(fp);
	}
	if(mr_meta)
		SET_MRES_HANDLED();
	else
		(*g_engfuncs.pfnSetKeyValue)(infobuffer, key, value);
}

//  pfnSetClientKeyValue @ 0011ccf0  (pfnSetClientKeyValue__FiPcN21)
void pfnSetClientKeyValue(int clientIndex, char *infobuffer, char *key, char *value)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "KEYBUF <pfnSetClientKeyValue> <Clientindex: %d> <Key: %s> <Value: %s>\n",
		        clientIndex, key, value);
		fclose(fp);
	}
	if(mr_meta)
		SET_MRES_HANDLED();
	else
		(*g_engfuncs.pfnSetClientKeyValue)(clientIndex, infobuffer, key, value);
}
int pfnIsMapValid(char *filename)
{
   return (*g_engfuncs.pfnIsMapValid)(filename);
}
void pfnStaticDecal( const float *origin, int decalIndex, int entityIndex, int modelIndex )
{
   (*g_engfuncs.pfnStaticDecal)(origin, decalIndex, entityIndex, modelIndex);
}
int pfnPrecacheGeneric(char* s)
{
   return (*g_engfuncs.pfnPrecacheGeneric)(s);
}
int pfnGetPlayerUserId(edict_t *e )
{
   return (*g_engfuncs.pfnGetPlayerUserId)(e);
}
void pfnBuildSoundMsg(edict_t *entity, int channel, const char *sample, /*int*/float volume, float attenuation, int fFlags, int pitch, int msg_dest, int msg_type, const float *pOrigin, edict_t *ed)
{
   (*g_engfuncs.pfnBuildSoundMsg)(entity, channel, sample, volume, attenuation, fFlags, pitch, msg_dest, msg_type, pOrigin, ed);
}
int pfnIsDedicatedServer(void)
{
   return (*g_engfuncs.pfnIsDedicatedServer)();
}
cvar_t* pfnCVarGetPointer(const char *szVarName)
{
   return (*g_engfuncs.pfnCVarGetPointer)(szVarName);
}
unsigned int pfnGetPlayerWONId(edict_t *e)
{
   return (*g_engfuncs.pfnGetPlayerWONId)(e);
}


// new stuff for SDK 2.0

//  pfnInfo_RemoveKey @ 0011cf64  (pfnInfo_RemoveKey__FPcPCc)
void pfnInfo_RemoveKey(char *s, const char *key)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "KEYDATA <pfnInfo_RemoveKey> <s: %s> <Key: %s>\n", s, key);
		fclose(fp);
	}
	if(mr_meta)
		SET_MRES_HANDLED();
	else
		(*g_engfuncs.pfnInfo_RemoveKey)(s, key);
}

//  pfnGetPhysicsKeyValue @ 0011cfd8  (pfnGetPhysicsKeyValue__FPC7edict_sPCc)
const char *pfnGetPhysicsKeyValue(const edict_t *pClient, const char *key)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "PHYSKEYDATA <pfnGetPhysicsKeyValue> <Key: %s> \n", key);
		fclose(fp);
	}
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return NULL;
	}
	return (*g_engfuncs.pfnGetPhysicsKeyValue)(pClient, key);
}

//  pfnSetPhysicsKeyValue @ 0011d058  (pfnSetPhysicsKeyValue__FPC7edict_sPCcT1)
void pfnSetPhysicsKeyValue(const edict_t *pClient, const char *key, const char *value)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "PHYSKEYDATA <pfnSetPhysicsKeyValue> <Key: %s> <Value:%s>\n", key, value);
		fclose(fp);
	}
	if(mr_meta)
		SET_MRES_HANDLED();
	else
		(*g_engfuncs.pfnSetPhysicsKeyValue)(pClient, key, value);
}

//  pfnGetPhysicsInfoString @ 0011d0d0  (pfnGetPhysicsInfoString__FPC7edict_s)
const char *pfnGetPhysicsInfoString(const edict_t *pClient)
{
	FILE *fp;
	if(LogMessage)
	{
		fp = fopen("tfc/msginfo.txt", "at");
		fprintf(fp, "PHYSKEYDATA <pfnGetPhysicsInfoString>\n");
		fclose(fp);
	}
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return NULL;
	}
	return (*g_engfuncs.pfnGetPhysicsInfoString)(pClient);
}
unsigned short pfnPrecacheEvent(int type, const char *psz)
{
   return (*g_engfuncs.pfnPrecacheEvent)(type, psz);
}
void pfnPlaybackEvent(int flags, const edict_t *pInvoker, unsigned short eventindex, float delay,
   float *origin, float *angles, float fparam1,float fparam2, int iparam1, int iparam2, int bparam1, int bparam2)
{
   (*g_engfuncs.pfnPlaybackEvent)(flags, pInvoker, eventindex, delay, origin, angles, fparam1, fparam2, iparam1, iparam2, bparam1, bparam2);
}
unsigned char *pfnSetFatPVS(float *org)
{
   return (*g_engfuncs.pfnSetFatPVS)(org);
}
unsigned char *pfnSetFatPAS(float *org)
{
   return (*g_engfuncs.pfnSetFatPAS)(org);
}
int pfnCheckVisibility(const edict_t *entity, unsigned char *pset)
{
   return (*g_engfuncs.pfnCheckVisibility)(entity, pset);
}
void pfnDeltaSetField(struct delta_s *pFields, const char *fieldname)
{
   (*g_engfuncs.pfnDeltaSetField)(pFields, fieldname);
}
void pfnDeltaUnsetField(struct delta_s *pFields, const char *fieldname)
{
   (*g_engfuncs.pfnDeltaUnsetField)(pFields, fieldname);
}
void pfnDeltaAddEncoder(char *name, void (*conditionalencode)( struct delta_s *pFields, const unsigned char *from, const unsigned char *to))
{
   (*g_engfuncs.pfnDeltaAddEncoder)(name, conditionalencode);
}
int pfnGetCurrentPlayer(void)
{
   return (*g_engfuncs.pfnGetCurrentPlayer)();
}
int pfnCanSkipPlayer(const edict_t *player)
{
   return (*g_engfuncs.pfnCanSkipPlayer)(player);
}
int pfnDeltaFindField(struct delta_s *pFields, const char *fieldname)
{
   return (*g_engfuncs.pfnDeltaFindField)(pFields, fieldname);
}
void pfnDeltaSetFieldByIndex(struct delta_s *pFields, int fieldNumber)
{
   (*g_engfuncs.pfnDeltaSetFieldByIndex)(pFields, fieldNumber);
}
void pfnDeltaUnsetFieldByIndex(struct delta_s *pFields, int fieldNumber)
{
   (*g_engfuncs.pfnDeltaUnsetFieldByIndex)(pFields, fieldNumber);
}
void pfnSetGroupMask(int mask, int op)
{
   (*g_engfuncs.pfnSetGroupMask)(mask, op);
}
int pfnCreateInstancedBaseline(int classname, struct entity_state_s *baseline)
{
   return (*g_engfuncs.pfnCreateInstancedBaseline)(classname, baseline);
}
void pfnCvar_DirectSet(struct cvar_s *var, char *value)
{
   (*g_engfuncs.pfnCvar_DirectSet)(var, value);
}
void pfnForceUnmodified(FORCE_TYPE type, float *mins, float *maxs, const char *filename)
{
   (*g_engfuncs.pfnForceUnmodified)(type, mins, maxs, filename);
}
void pfnGetPlayerStats(const edict_t *pClient, int *ping, int *packet_loss)
{
   (*g_engfuncs.pfnGetPlayerStats)(pClient, ping, packet_loss);
}

//  pfnVoice_GetClientListening @ 0011d53c  (pfnVoice_GetClientListening__Fii)
//  Two slots the port had no wrapper for at all, so meta_engfuncs left them
//  NULL. No logging block in either -- they are pure Metamod plumbing.
qboolean pfnVoice_GetClientListening(int iReceiver, int iSender)
{
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return 0;
	}
	return (*g_engfuncs.pfnVoice_GetClientListening)(iReceiver, iSender);
}

//  pfnVoice_SetClientListening @ 0011d574  (pfnVoice_SetClientListening__Fiii)
qboolean pfnVoice_SetClientListening(int iReceiver, int iSender, qboolean bListen)
{
	if(mr_meta)
	{
		SET_MRES_HANDLED();
		return 0;
	}
	return (*g_engfuncs.pfnVoice_SetClientListening)(iReceiver, iSender, bListen);
}

