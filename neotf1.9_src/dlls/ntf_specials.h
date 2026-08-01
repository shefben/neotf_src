//=============================================================================
// ntf_specials.h -- NeoTF 1.9.0 per-class player specials and buildables.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). The binary
// address of the function each prototype belongs to is given beside it.
//
// The 1.9 layouts of the per-entity parallel tables (enttimes_t / entinfo_t /
// entinfo2_t / entbool_t / spyinfo_t, and EntTimes / EntInfo / EntInfo2 /
// EntBool / SpyInfo / EntChar / CurrAmmo) were recovered here and have since
// been folded into neotf.h. Use those; there are no table declarations left in
// this header.
//=============================================================================

#ifndef NTF_SPECIALS_H
#define NTF_SPECIALS_H

// ---------------------------------------------------------------------------
// Shared buildable helpers.
// ---------------------------------------------------------------------------
extern void NeoTFAdjustBuildVariables(edict_t *pEntity);            // 00110370
extern void NeoTFBuildTime(edict_t *pEntity);                       // 001118ac
extern void NeoTFBuildTimeConsole(void);                            // 001118ec
extern int  NeoTFDestroyBuildable(char *pszClassname);              // 0010eac4
extern void NeoTFInvulnerableMarker(edict_t *pEntity, float flTime); // 00110654
extern bool NeoTFInvulnerableMarkerThink(edict_t *pEntity);         // 001107f8
extern void NeoTFMaxspeedRestore(edict_t *pEntity, int iSpeed);     // 0009aff4
extern void NeoTFRoundOverRestore(void);                            // 0010eb84

// ---------------------------------------------------------------------------
// Per-class specials.
// ---------------------------------------------------------------------------
// Moved out of neotf.cpp: these are 1.9 rewrites, not patched 1.1 bodies.
extern void NeoTFRadar(edict_t *pEntity);                           // 001040b4
extern void NeoTFFlashGren(edict_t *pEntity);                       // 00105178
extern void NeoTFFlashThink(edict_t *pEntity);                      // 001057b0

extern void NeoTFShadowRing(edict_t *pEntity);                      // 0009d408
extern bool NeoTFShadowRingThink(edict_t *pEntity);                 // 0009d7c8
extern void NeoTFEmpDetMine(edict_t *pEntity);                      // 001104b0
extern void NeoTFHoverBoardDeploy(edict_t *pEntity);                // 000b87f4
extern bool NeoTFHoverBoardThink(edict_t *pEntity);                 // 000b8e2c
extern bool NeoTFJetpackThink(edict_t *pEntity);                    // 000963e8
extern void NTF_MedicHealScanner(edict_t *pEntity);                 // 00118180
extern void NeoTFBioCannonInfect(edict_t *pOwner, edict_t *pVictim); // 000d6ae8
extern void NTF_UpdateTeleAmmo(edict_t *pEntity, float flHoldTime); // 00098ab0
extern void NeoTFTeleporterDeploy(edict_t *pEntity);                 // 0009742c
extern bool NeoTFTeleporterThink(edict_t *pEntity);                 // 00098628
extern void NeoTFUpgradeSAM(edict_t *pEntity, edict_t *pSAM);       // 000b45f0
extern void NeoTFAirPodTouch(edict_t *pPod, edict_t *pOther);       // 000c4520
extern void NTF_PyroGascan(edict_t *pEntity);                       // 000d96a4
extern void NeoTFFreezeThrower(edict_t *pEntity);                    // 00098be4
extern bool NeoTFFreezeThrowerThink(edict_t *pEntity);               // 0009a1a8

// ===========================================================================
// EXTERNAL DEPENDENCIES
//
// Everything below belongs to some OTHER NeoTF 1.9 subsystem and is declared
// here only so this translation unit compiles standalone. Signatures were read
// off the GCC 2.95 mangled symbol names in NeoTF_i486.so, so they should
// already be right; delete each one as the owning module lands.
//
// ===========================================================================
// MGTYPE_COUNT, NeoTFMGType[] and NeoTFGetTeamName() are declared in neotf.h,
// which every TU here already includes.
// UTIL_EmitPlayerPainSound is declared in neotf.h too.

extern void  NeoTFTalkEntity(edict_t *pEntity, char *pszText);
extern void  NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszText);
extern void  NeoTFConsoleOutput(edict_t *pEntity, char *pszText);
extern void  NeoTFLogCommand(edict_t *pEntity, char *pszCmd);
extern void  NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCmd,
                                    edict_t *pTarget);
extern void  NeoTFExecClientCommand(edict_t *pEntity, char *pszCmd);
extern bool  NeoTFIsPlayer(edict_t *pEntity);
extern bool  NeoTFIsFlagCarrier(edict_t *pEntity);
extern bool  NeoTFIsFeignedSpy(edict_t *pEntity);
extern bool  NeoTFHasInvisPowerUp(edict_t *pEntity);
extern bool  NeoTFHasMgInfection(edict_t *pEntity);
extern bool  NeoTFNoBuild(edict_t *pEntity);
extern bool  NeoTFIsInvulnerable(edict_t *pEntity);
extern edict_t *NeoTFFindEntityForward(edict_t *pEntity, float flRange,
                                       const Vector &vecOfs);
extern int   NeoTFGetIFF(edict_t *pEntity, edict_t *pOther);
extern void  NeoTFSetEntKeyValue(edict_t *pEntity, char *pszKey,
                                 char *pszValue);
extern void  NeoTFSendStatusBarText(edict_t *pEntity, char *pszText,
                                    int iTime, int iLine);
extern void  NeoTFAddSkullTrail(edict_t *pEntity);
extern bool  NTF_IsInfected(edict_t *pEntity);
extern float NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax);
extern float NTF_SetInputLimits(float flValue, float flMin, float flMax);
extern int   NTF_GetTeamColormap(int iTeam);
extern void  NEOFLAG(edict_t *pEntity, int iFlag);
extern void  m_DispatchSpawn(edict_t *pEntity);
extern bool  UTIL_FindEntityByOwner(edict_t *pOwner, int iMode,
                                    char *pszClassname);
extern edict_t *UTIL_GetEntityByOwner(edict_t *pOwner, int iMode,
                                      char *pszClassname);
extern void  UTIL_KillEntityByOwner(edict_t *pOwner, int iMode,
                                    char *pszClassname);
extern void  UTIL_SpeakSound(const Vector &vecOrigin, int iRange,
                             int iPitch, const char *pszSentence);
extern void  UTIL_ComputerGibs(const Vector &vecOrigin, float flDamage,
                               int iCount, float flScale);
extern char *UTIL_dtos1(int iValue);

#endif // NTF_SPECIALS_H
