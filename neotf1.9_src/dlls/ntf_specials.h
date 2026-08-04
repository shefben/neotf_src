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

// Snarks (medic). Thrown entity classname is "ntf_squeak".
extern void NeoTFSnarkDeploy(edict_t *pEntity);                     // 000bb300
extern bool NeoTFSnarkHuntThink(edict_t *pEntity);                  // 000bbe80
extern void NeoTFSnarkBite(edict_t *pEntity, edict_t *pOther);      // 000bdae4

// Saber disc (demoman). The thrown entity's classname is "ntf_shuriken".
extern void NeoTFSaberDiscDeploy(edict_t *pEntity);                 // 000be064
extern bool NeoTFSaberDiscThink(edict_t *pEntity);                  // 000beb40
extern void NeoTFSaberDiscTouch(edict_t *pEntity, edict_t *pOther); // 000bf658
extern bool NeoTFDemoHudTarget(edict_t *pEntity);                   // 000c06f4

// Land mines. The deploy dispatches to the sticky variant for two of the three
// PlayerVar[].landminetype settings, so the three are one feature.
extern void NTF_StickyLandMineDeploy(edict_t *pEntity);             // 00091898
extern void NeoTFLandMineDeploy(edict_t *pEntity);                  // 00090f48
extern bool NeoTFLandMineThink(edict_t *pEntity);                   // 00091eec

// Sensor mines. Same shape as the land mines but they warn rather than trigger.
extern void NeoTFSensorMineDeploy(edict_t *pEntity);                // 00094abc
extern bool NeoTFSensorMineThink(edict_t *pEntity);                 // 000953f8

// Tripmines (soldier). Laser-armed wall mine; spawn + think are one feature.
extern void NeoTFTripmineSpawn(edict_t *pEntity);                   // 000cb0b0
extern bool NeoTFTripmineThink(edict_t *pEntity);                   // 000cb864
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

// Anti-grenade shield pod (medic). One "shield"/"buildspecial"/"_special2"
// build spawns TWO entities: the pod itself ("ntf_shield") and a separate
// healing aura ("ntf_agheal") parented to it through euser1/euser2. The pod
// shoots down incoming ordnance with homing "ntf_shield_missile" grenades,
// which is the third think. All four share EntInfo[].UsedAntiGren and
// EntTimes[].AntiGrenShield.
extern void NeoTFAntiGrenShield(edict_t *pEntity);                  // 00092460
extern bool NeoTFAntiGrenShieldThink(edict_t *pEntity);             // 00092e48
extern bool NeoTFAGMThink(edict_t *pEntity);                        // 00093a94
extern bool NeoTFAntiGrenHealThink(edict_t *pEntity);               // 00093ff0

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
extern bool  NeoTFClientDisconnected(edict_t *pEntity);             // 001116a8
extern bool  NeoTFNoBuildAreas(edict_t *pEntity, int iRange);       // 0010e76c
extern bool  NeoTFIsMultigun(edict_t *pEntity);                     // 000d7ed4
extern bool  NeoTFIsPlayerBot(edict_t *pEntity);                    // 00111890
extern bool  NeoTFIsHunted(edict_t *pEntity);
extern void  m_DispatchTouch(edict_t *pEntity, edict_t *pOther);
extern void  m_DispatchUse(edict_t *pEntity, edict_t *pOther);
extern bool  ComW(const char *pszCommand);                          // 000b0eec
extern edict_t *NeoTFPlayerView(edict_t *pEntity);
extern float NeoTFGetPlayerDamage(edict_t *pEntity, float flDamage,
                                  bool a, bool b, bool c);      // 00112490
extern int   NeoTFGetSGTeam(edict_t *pEntity);                      // 001061f0
extern edict_t *UTIL_GetSentryGunFromBase(edict_t *pEntity);        // 0012cf0c
extern Vector VecBModelOrigin(edict_t *pEntity);                    // 0012a224
extern void  UTIL_BloodDrips(const Vector &vecOrigin, const Vector &vecDir,
                             int iColor, int iAmount);              // 0012c74c
extern bool  FInViewCone2(edict_t *pEntity, edict_t *pLooker,
                          float flDot);                             // 0008dc00
extern void  NeoTFSendStatusValue(edict_t *pEntity, int a, int b, int c);
                                                                    // 001123c0
extern void  NTF_ResetSequenceInfo(edict_t *pEntity);               // 000c5000
extern void  NTF_Tripbeam(edict_t *pEntity, Vector vecEnd);
extern edict_t *NTF_GetTFCMissileOwner(edict_t *pEntity);
extern void  NTF_FireBullets(edict_t *pEntity, int iShots, const Vector &vecSrc,
                             const Vector &vecDir, const Vector &vecSpread,
                             float flDamage, int a, int b, int c,
                             edict_t *pAttacker, const char *pszName);
// __FP7edict_si, and the epilogue at 0012cb86/0012cb90 is mov al,0 / mov al,1,
// so it really is a bool rather than an int.
extern bool  UTIL_IsInRespawn(edict_t *pEntity, int iRange);        // 0012c9a4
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
extern void  NTF_PlayerMaxHeal(edict_t *pEntity, float flAmount);
                                                                    // 0011811c
extern void  UTIL_HudPrintAll(int iDest, const char *pszText, int iTeam,
                              bool bFlag);                          // 00116f8c

// NOTE for the coordinator: NeoTFAntiGrenHealThink @ 00093ff0 needs the ITG
// (info_tfgoal) descriptor -- infotfgoal_t, NTF_Init_ITG @ 0011472c and
// NTF_SetUseITG @ 000cfd6c -- which currently live in ntf_admin.h. Rather than
// re-declare a 5216-byte struct in a second header, ntf_specials.cpp includes
// ntf_admin.h. If two subsystems needing it means it belongs in neotf.h, move
// it there and drop the include.

#endif // NTF_SPECIALS_H
