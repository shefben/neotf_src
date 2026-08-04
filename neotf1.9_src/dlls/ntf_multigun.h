//
// ntf_multigun.h -- NeoTF 1.9.0 multigun subsystem.
//
// Everything in here was recovered from the shipped Linux binary
//   neotf1.9_bin/dlls/NeoTF_i486.so   (ELF32, not stripped, GCC 2.95)
// Each function in ntf_multigun.cpp carries the address it was read at.
//
// NOTE FOR THE INTEGRATOR: this header deliberately does NOT touch neotf.h.
// The 1.1-era declarations of NeoTFMultigunBuild/Think, NeoTFFlamegunBuild/
// Think, NeoTFTeslaCoilBuild/Think, NeoTFGrenLaunchBuild/Think,
// NeoTFRockLaunchBuild/Think and NeoTFLRLaunchBuild/Think still live in
// neotf.h/neotf.cpp and will collide at link time with the definitions here.
// Delete the 1.1 bodies from neotf.cpp and the matching externs from neotf.h
// when wiring this in.
//

#ifndef NTF_MULTIGUN_H
#define NTF_MULTIGUN_H

// ---------------------------------------------------------------------------
// Multigun health model.
//
// 1.9 no longer uses 100000/MULTIGUN_HEALTH the way 1.1 did. A freshly built
// multigun gets pev->health = pev->max_health = pev->fuser4 = 1000000, and is
// considered dead once health drops to/below 1000000 - MULTIGUN_HEALTH(400)
// == 999600. The MG model-addon and the displacer/biocannon child entities use
// a tighter 999990 "still perfectly healthy" gate.
// (999600 was read as the literal 0xF40B0 that Hex-Rays rendered as
// "(int)&loc_F40B0" in NeoTFDisplacerThink @ 000d47b8.)
// ---------------------------------------------------------------------------
#define NTF_MG_BASEHEALTH   1000000.0
#define NTF_MG_DEADHEALTH    999600.0
#define NTF_MG_ADDONHEALTH   999990.0

// Index into NeoTFMGType[] / the value stashed in a model addon's pev->iuser3.
#define MGTYPE_MULTIGUN     0
#define MGTYPE_FLAMEGUN     1
#define MGTYPE_TESLACOIL    2
#define MGTYPE_GRENLAUNCH   3
#define MGTYPE_ROCKLAUNCH   4
#define MGTYPE_LRLAUNCH     5
#define MGTYPE_CROWBAR      6
#define MGTYPE_DISPLACER    7
#define MGTYPE_BIOCANNON    8

// MGTYPE_COUNT and NeoTFMGType[] moved to neotf.h -- ntf_specials.cpp needs
// them too, and two independent declarations of the same table is how the
// earlier signature clashes started. Contents were verified by reading the
// bytes straight out of .data @ 0014d1a0; the table is still defined in
// ntf_multigun.cpp.

// ---------------------------------------------------------------------------
// precached_models[] slots used by the multigun code.
//
// 1.9's NeoTFPrecacheModels() @ 00089df8 fills precached_models (.bss
// 006c5800) in this order. Only the entries the multigun subsystem reads are
// named here; the full table is in the port report.
// ---------------------------------------------------------------------------
#define PMDL_LASERBEAM       0  // sprites/laserbeam.spr
#define PMDL_LGTNING         3  // sprites/lgtning.spr
#define PMDL_WCROWBAR        7  // models/w_crowbar.mdl
#define PMDL_GWAVE1          8  // sprites/gwave1.spr
#define PMDL_BLAST          14  // sprites/blast.spr
#define PMDL_XSPARK4        15  // sprites/xspark4.spr
#define PMDL_FLARE6         16  // sprites/flare6.spr
#define PMDL_EXIT1          18  // sprites/exit1.spr

// ---------------------------------------------------------------------------
// 1.9 per-entity parallel tables.
//
// neotf.h still declares the 1.1 shapes of EntTimes[]/EntInfo[], which are the
// wrong size for 1.9 (enttimes_t is 8 floats, 1.9 wants 48; entinfo_t is not
// 92 bytes). Rather than edit neotf.h these are declared separately, as raw
// blocks of the right stride, and indexed by the offsets read out of the
// binary. Base addresses come from the .so symbol table:
//     EntTimes  @ 001bd460, stride 192 (48 floats)
//     EntInfo   @ 00290460, stride  92
//     EntInfo2  @ 002ec460, stride  84
//     CurrAmmo  @ 00562460, stride 160
// ---------------------------------------------------------------------------
typedef struct ntf_enttimes19_s
{
    float f[48];
} ntf_enttimes19_t;                 // 192 bytes

typedef union ntf_entinfo19_u
{
    int           i[23];
    unsigned char b[92];
} ntf_entinfo19_t;                  // 92 bytes

typedef struct ntf_entinfo219_s
{
    int i[21];
} ntf_entinfo219_t;                 // 84 bytes

typedef struct ntf_currammo19_s
{
    int i[40];
} ntf_currammo19_t;                 // 160 bytes

// EntTimes float slots touched by the multigun code.
#define NTFT_MGGIB       5      // +20  gib/spark spam limiter on a damaged MG
#define NTFT_MGNAG      20      // +80  "you already have a captured MG" nag
#define NTFT_POISONICON 42      // +168 biocannon dmg_poison HUD icon refresh
#define NTFT_INFECT     46      // +184 per-player biocannon re-infect cooldown

// EntInfo slots. STATUSDIRTY is written as a single byte by the binary.
#define NTFI_STATUSDIRTY 16     // byte index, +16 (NeoTFUpdateStatusBar reads it)
#define NTFI_MGCOUNT      8     // int index,  +32 (multiguns this player owns)

// EntInfo2 slots.
#define NTFI2_TOUCHMG    18     // int index, +72 (entindex for "touchmg")

// CurrAmmo slots.
#define NTFA_CELLS        2     // int index, +8 (player cell ammo)

extern ntf_enttimes19_t  NTFEntTimes[NTF_MAX_ENTS];
extern ntf_entinfo19_t   NTFEntInfo[NTF_MAX_ENTS];
extern ntf_entinfo219_t  NTFEntInfo2[NTF_MAX_ENTS];
extern ntf_currammo19_t  NTFCurrAmmo[NTF_MAX_ENTS];

#define NTF_MGCOUNT(pEdict)     (NTFEntInfo[ENTINDEX(pEdict)].i[NTFI_MGCOUNT])
#define NTF_STATUSDIRTY(pEdict) (NTFEntInfo[ENTINDEX(pEdict)].b[NTFI_STATUSDIRTY])
#define NTF_CELLS(pEdict)       (NTFCurrAmmo[ENTINDEX(pEdict)].i[NTFA_CELLS])

// Cached copy of the ntf_max_multiguns cvar. In the binary this is the int at
// .bss 006028b8, written by NeoTFDispatchSpawn and NeoTFStartFrame and read
// only by NTF_EmpMGDmgFactor().
extern int NTF_MaxMultiguns;

// ---------------------------------------------------------------------------
// Helpers the multigun code needs that do not exist in this source tree yet.
// Every prototype below was taken from the GCC 2.95 mangled symbol in the .so,
// so the argument types are exact; return types are not encoded by the mangling
// and are best-effort.
// ---------------------------------------------------------------------------
extern float        NTF_SetCvarLimits(const char *pszCvar, float flMin, float flMax);        // 00113ad4
extern float        NTF_SetInputLimits(float flValue, float flMin, float flMax);             // 00113b60
extern bool         NeoTFNoBuild(edict_t *pEntity);                                          // 0010e950
extern bool         NeoTFNoBuildAreas(edict_t *pEntity, int iSize);                          // 0010e76c
extern int          NeoTFGetIFF(edict_t *pOne, edict_t *pTwo);                               // 001127c0
extern void         NTF_AdjustPlayerCellAmmo(edict_t *pEntity, int iAmount);                 // 000d958c
extern void         NeoTFSetEntKeyValue(edict_t *pEntity, char *pszKey, char *pszValue);     // 0011310c
extern int          NTF_GetTeamColormap(int iTeam);                                          // 00114578
extern void         NEOFLAG(edict_t *pEntity, int iFlag);                                    // 001139b8
extern void         NTF_SetController(edict_t *pEntity, int iController, float flValue);     // 000c54a8
extern void         NeoTFLogCommand(edict_t *pEntity, char *pszCommand);                     // 000b1110
extern void         NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCommand, edict_t *pAgainst); // 000b1178
extern void         NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszMessage);               // 000ee9d0
extern void         NeoTFTalkEntity(edict_t *pEntity, char *pszMessage);                     // 000ee944
extern char        *NeoTFGetTeamName(int iTeam);                                             // 0010e704
extern edict_t     *NeoTFFindEntityForward(edict_t *pEntity);                                // 000b1464
extern float        NeoTFGetEntityHealthPercent(float flHealth, int iMax);                   // 0010e730
// void, not int: 0010f42c has a single exit at 0010f617 and nothing sets eax
// deliberately before it -- the last write is `mov byte [EntInfo+11h][eax*4],0`
// at 0010f606, where eax is an index. Return types are not mangled, so the
// disassembly is the only evidence. ntf_specials.h had this right.
extern void         NeoTFSendStatusBarText(edict_t *pEntity, char *pszText, int a, int b);   // 0010f42c
extern bool         NeoTFIsPlayer(edict_t *pEntity);                                         // 00111cb0
extern bool         NeoTFIsFeignedSpy(edict_t *pEntity);                                     // 00113070
extern bool         NeoTFIsInvulnerable(edict_t *pEntity);                                   // 0011093c
extern bool         UTIL_IsDisguisedSpy(edict_t *pEntity, int iTeam);                        // 0012cec4
extern void         NeoTFUndisguiseSpy(edict_t *pEntity);                                    // 00111900
extern CBaseEntity *GetClosestEnemy(CBaseEntity *pCEntity, const Vector &vecOrigin, float flRange, float flDot, bool bVisible); // 00113210
extern void         UTIL_ComputerGibs(const Vector &vecOrigin, float flMagnitude, int iCount, float flLife); // 0012c864
extern void         UTIL_SpeakSound(const Vector &vecOrigin, int iRange, int iFlags, const char *pszSample); // 0012d03c
// UTIL_EmitPlayerPainSound moved to neotf.h -- three subsystems use it.
extern bool         UTIL_FindEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname);  // 0012c01c
extern void         NeoTFKillTrail(edict_t *pEntity);                                        // 0010e568
extern void         NeoTFKillSkullTrail(edict_t *pEntity);                                   // 0010c854
extern void         NeoTFAddSkullTrail(edict_t *pEntity);                                    // 0010c7e0
extern void         NeoTFAddDHelixTrailToEntity(edict_t *pEntity, Vector vecA, Vector vecB, Vector vecC, int iWidth, bool bFlag, float flLife); // 001090cc
extern void         NeoTFExecClientCommand(edict_t *pEntity, char *pszCommand);              // 00113188
// void, not int: 000c5914 has a single exit at 000c5b73 and the instruction
// before the epilogue is a call to m_DispatchTouch, so eax holds that call's
// leftover, not a value. ntf_admin.h had this right.
extern void         NeoTFKillThisPlayer(edict_t *pEntity, int iReason);                      // 000c5914
extern bool         ComW(const char *pszCommand);                                            // 000b0eec
// INFERRED return type: NeoTFCrowbarTouch subtracts the value this leaves in
// st0 from the victim's health, so it hands back the damage actually dealt
// (negative meaning "target cannot be hurt").
extern float        NeoTFGetPlayerDamage(edict_t *pEntity, float flDamage, bool a, bool b, bool c); // 00112490

// User message ids cached at map start (ntfMsgId* in .data 0014d1xx).
extern int          ntfMsgIdDamage;         // 0014d11c
extern int          ntfMsgIdStatusIcon;     // 0014d114

// 1.9 calls pfnGetPlayerAuthId (enginefuncs_t +572). The engine/eiface.h
// snapshot in this tree stops at pfnGetPlayerStats, so the call is wrapped;
// provide it once the engine table is extended.
extern const char  *NTF_GetPlayerAuthId(edict_t *pEntity);

// ---------------------------------------------------------------------------
// Multigun subsystem.
// ---------------------------------------------------------------------------
extern bool  NeoTFIsMultigun(edict_t *pEntity);
extern bool  NeoTFHasMgInfection(edict_t *pEntity);
extern float NTF_EmpMGDmgFactor(void);

extern int   NeoTFPrintMGHealth(edict_t *pEntity, bool bConsole);
extern int   NeoTFKillMG(edict_t *pPlayer, edict_t *pMultigun, char *pszExtra);
extern void  NeoTFDetonateMG(edict_t *pPlayer, char *pszClassname);
extern void  NeoTFMultigunDetspecial(edict_t *pEntity);
extern void  NeoTFMultigunBuild(edict_t *pEntity);
extern bool  NeoTFMultigunThink(edict_t *pEntity);
extern void  NeoTFUpgradeMG(edict_t *pPlayer, edict_t *pMultigun, char *pszClassname, char *pszNiceName);

extern void  NeoTFMGModelAddon(edict_t *pMultigun, int iType);
extern bool  NeoTFMGModelAddonThink(edict_t *pEntity);

extern bool  NeoTFFlamegunThink(edict_t *pEntity);
extern bool  NeoTFTeslaCoilThink(edict_t *pEntity);
extern bool  NeoTFGrenLaunchThink(edict_t *pEntity);
extern void  NeoTFGrenlaunchBombs(edict_t *pEntity);
extern bool  NeoTFRockLaunchThink(edict_t *pEntity);
extern bool  NeoTFLRLaunchThink(edict_t *pEntity);
extern bool  NeoTFCrowbarMGThink(edict_t *pEntity);
extern void  NeoTFCrowbarTouch(edict_t *pEntity, edict_t *pOther);
extern bool  NeoTFDisplacerThink(edict_t *pEntity);
extern bool  NeoTFDisplacerTeleportThink(edict_t *pEntity);
extern bool  NeoTFBioCannonThink(edict_t *pEntity);
extern void  NeoTFBioCannonInfect(edict_t *pOwner, edict_t *pVictim);
extern bool  NeoTFBioCannonInfectThink(edict_t *pEntity);

extern void  NTF_EngieDismantleEnemyMG(edict_t *pMultigun, edict_t *pOther);
extern int   NTF_ForceTouchMG(edict_t *pEntity);

// Extracted from the multigun block of NeoTFDispatchTouch @ 000c8xxx so that
// neotf.cpp only has to call one function. See ntf_multigun.cpp for the exact
// source range.
extern void  NTF_MultigunUpgradeTouch(edict_t *pEntity, edict_t *pOther);

#endif // NTF_MULTIGUN_H
