//=============================================================================
// ntf_monsters.h -- NeoTF 1.9.0 ported Half-Life monsters and map entities.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). Binary
// addresses are given next to each prototype.
//
// Everything here is Half-Life SDK code (dlls/tentacle.cpp, dlls/barnacle.cpp,
// dlls/hgrunt.cpp, dlls/func_tank.cpp, dlls/h_cycler.cpp) rewritten from C++
// classes into flat C functions taking edict_t*. NeoTF is a server-side-only
// Metamod plugin and cannot use the game DLL's CBaseEntity vtables, so every
// class member the SDK relied on now lives either in an otherwise-unused
// entvars_t field or in the Anim[] parallel array (see ntf_anim.h).
//
// The entvars_t remapping is documented per-monster below; it was read out of
// the raw edict offsets in the Hex-Rays output (edict_t::v starts at edict+128
// in this engine, so e.g. edict+708 == pev->iuser1).
//=============================================================================

#ifndef NTF_MONSTERS_H
#define NTF_MONSTERS_H

#include "ntf_anim.h"

// ---------------------------------------------------------------------------
// Per-map limits. Enforced by the callers in neotf.cpp, quoted here because
// they are part of this subsystem's contract.
// ---------------------------------------------------------------------------
#define NTF_MAX_TENTACLES   6
#define NTF_MAX_BARNACLES   32

// ---------------------------------------------------------------------------
// Tentacle activities. Straight out of the SDK's dlls/tentacle.cpp.
// ---------------------------------------------------------------------------
#define ACT_T_IDLE      1010
#define ACT_T_TAP       1020
#define ACT_T_STRIKE    1030
#define ACT_T_REARIDLE  1040

// ---------------------------------------------------------------------------
// tentacle2.mdl sequence numbers (SDK TENTACLE_ANIM enum). Only the ones the
// 1.9.0 code names as literals are given.
// ---------------------------------------------------------------------------
#define TENTACLE_ANIM_Pit_Idle          0
#define TENTACLE_ANIM_Floor_Tap         8
#define TENTACLE_ANIM_Floor_Rear        10
#define TENTACLE_ANIM_Floor_Rear_Idle   11
#define TENTACLE_ANIM_Lev1_Tap          18
#define TENTACLE_ANIM_Lev1_Rear         20
#define TENTACLE_ANIM_Lev1_Rear_Idle    21
#define TENTACLE_ANIM_Lev2_Tap          28
#define TENTACLE_ANIM_Lev2_Rear         30
#define TENTACLE_ANIM_Lev2_Rear_Idle    31
#define TENTACLE_ANIM_Lev3_Tap          38
#define TENTACLE_ANIM_Lev3_Rear         40
#define TENTACLE_ANIM_Lev3_Rear_Idle    41
#define TENTACLE_ANIM_Engine_Idle       44
#define TENTACLE_ANIM_Engine_Sway       45
#define TENTACLE_ANIM_Engine_Swat       46
#define TENTACLE_ANIM_Engine_Bob        47
#define TENTACLE_ANIM_Engine_Death1     48
#define TENTACLE_ANIM_Engine_Death2     49
#define TENTACLE_ANIM_Engine_Death3     50

// Tap-sound selector, stored in pev->iuser3 (CTentacle::m_iTapSound).
#define TE_SILO     0
#define TE_DIRT     1
#define TE_WATER    2

// NeoTF "think state" values kept in pev->iuser2 in place of the SDK's
// SetThink() function pointer.
#define TENTACLE_THINK_START    0   // CTentacle::Start
#define TENTACLE_THINK_CYCLE    1   // CTentacle::Cycle
#define TENTACLE_THINK_DIE      2   // CTentacle::DieThink

#define BARNACLE_THINK_WAIT     0   // pre-spawn delay
#define BARNACLE_THINK_ALIVE    1   // CBarnacle::BarnacleThink
#define BARNACLE_THINK_DIE      2   // CBarnacle::Killed + WaitTillDead
#define BARNACLE_THINK_FADE     3   // fade-out then remove

// The tentacle and barnacle are given a nominal 1000000 health so TFC damage
// never actually kills them; the think functions watch for the health dropping
// below these thresholds instead. -1 is the "remove me now" sentinel.
#define NTF_MONSTER_HEALTH          1000000.0
#define TENTACLE_DEATH_THRESHOLD    999400.0    // 600 damage taken
#define TENTACLE_PIT_THRESHOLD      999900.0    // 100 damage taken -> retreat
#define BARNACLE_DEATH_THRESHOLD    999800.0    // 200 damage taken

// CBarnacle constants, from the SDK.
#define BARNACLE_BODY_HEIGHT    44
#define BARNACLE_PULL_SPEED     8

// ---------------------------------------------------------------------------
// NTF_Classify @ 000c7ee4 return values.
// ---------------------------------------------------------------------------
#define NTFCLASS_NONE           0
#define NTFCLASS_MULTIGUN       1
#define NTFCLASS_TELEPORTER     2
#define NTFCLASS_AMLAUNCHER     3
#define NTFCLASS_LADDER         4
#define NTFCLASS_REMOTE         5
#define NTFCLASS_RECONREMOTE    6
#define NTFCLASS_SAMLAUNCHER    7
#define NTFCLASS_TRIPMINE       8
#define NTFCLASS_MINE           9
#define NTFCLASS_SENSORMINE     10
#define NTFCLASS_SHURIKEN       11
#define NTFCLASS_SHIELD         12
#define NTFCLASS_SQUEAK         13
#define NTFCLASS_AIRPOD         14
#define NTFCLASS_MORTAR         15
#define NTFCLASS_HWPOWERUP      16
#define NTFCLASS_HOVERBOARD     17
#define NTFCLASS_BOUNCEPAD      18
#define NTFCLASS_TESTTURRET     19
#define NTFCLASS_MORTARMARKER   20
#define NTFCLASS_HGRUNT         21
#define NTFCLASS_TANK           22
#define NTFCLASS_FUNCTANK       23
#define NTFCLASS_TENTACLE       24
#define NTFCLASS_BARNACLE       25
#define NTFCLASS_LLAMACAGE      26
#define NTFCLASS_BREAKABLE      27
#define NTFCLASS_DISCOBALL      28
#define NTFCLASS_FLAREGREN      29
#define NTFCLASS_ELVIS          30
#define NTFCLASS_XENTREE        31
#define NTFCLASS_POWERUP        32
#define NTFCLASS_AMMOPACK       33
#define NTFCLASS_WEAPONBOX      34
#define NTFCLASS_MAPWEAPON      35
#define NTFCLASS_BUTTON         36
#define NTFCLASS_CYCLER         37
#define NTFCLASS_SPEEDBALL      38
#define NTFCLASS_TRANSBEACON    39

// ---------------------------------------------------------------------------
// NTF_CreateCycler model selector (its last argument).
// 0 is the gargantua, 1..9 are the TFC player models by TFC_CLASS_*, and
// 11..15 are the NeoTF air vehicles (skin 0/1/2 for the three osprey teams).
// ---------------------------------------------------------------------------
#define NTF_CYCLER_GARG         0
#define NTF_CYCLER_APACHE       11
#define NTF_CYCLER_APACHE2      12
#define NTF_CYCLER_OSPREY       13
#define NTF_CYCLER_OSPREY2      14
#define NTF_CYCLER_OSPREY3      15

// ---------------------------------------------------------------------------
// linklist_t / LinkList[NTF_MAX_ENTS] now live in neotf.h alongside the other
// per-entity tables. The array itself is still defined in ntf_monsters.cpp.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// EntBool[] / EntInfo2[] fields this subsystem touches. Both tables live in
// neotf.h now; the barnacle code indexes EntBool as
// byte_27D462[19 * ENTINDEX + n] (EntBool's base is 0027d460), i.e.
// EntBool[i].<field at offset n + 2>.
//
//   EntBool[i].Frozen     (+9)  shared with NeoTFFreezeThrower. Set while a
//                         player is held by a barnacle -- this is the 1.9.0
//                         changelog's "fixed being able to fire the sniper
//                         rifle while barnacled".
//   EntBool[i].DrivingVehicle
//                         (+15) shared with NTF_TankThink and NTF_BansheeThink
//                         ("player is driving something"). TongueTouchEnt
//                         refuses to grab anyone with this set.
//   EntBool[i].Barnacled  (+18) set the instant a barnacle claims a victim and
//                         tested by CBarnacleTongueTouchEnt -- this is the
//                         1.9.0 changelog's "fixed two barnacles catching the
//                         same prey".
//   EntInfo2[i].HideWeapon
//                         (+20) "weapons hidden because the player is driving"
//                         state that NTF_ClipBrushThink pokes.
// ---------------------------------------------------------------------------
#define NTF_EntInVehicle(i)     (EntBool[(i)].DrivingVehicle)
#define NTF_EntHideWeapon(i)    (EntInfo2[(i)].HideWeapon)

// ---------------------------------------------------------------------------
// Helpers this subsystem calls that live in other translation units. They are
// forward declared here so ntf_monsters.cpp compiles standalone; move them to
// util.h / neotf.h as those subsystems land.
// ---------------------------------------------------------------------------
extern bool  FVectorEq(const Vector &a, const Vector &b);                       // 0011439c
extern void  NEOFLAG(edict_t *pEntity, int iFlag);                              // 001139b8
extern bool  FNeoFlagged(edict_t *pEntity, int iFlag);                          // 00113a0c
extern float NTF_SetInputLimits(float flValue, float flMin, float flMax);       // 00113b60
extern void  UTIL_SpeakSound(const Vector &vecOrigin, int iRadius, int iMax, const char *pszSound); // 0012d03c
extern void  UTIL_ComputerGibs(const Vector &vecOrigin, float flRadius, int iCount, float flLife);
extern bool  NeoTFIsPlayer(edict_t *pEntity);
extern bool  NeoTFIsInvulnerable(edict_t *pEntity);
extern bool  NeoTFIsMultigun(edict_t *pEntity);
// void, not int -- see the note in ntf_multigun.h. Single exit at 000c5b73
// with a call to m_DispatchTouch immediately before the epilogue.
extern void  NeoTFKillThisPlayer(edict_t *pEntity, int iReason);
extern float NeoTFGetPlayerDamage(edict_t *pEntity, float flDamage, bool a, bool b, bool c);
extern void  NeoTFExecClientCommand(edict_t *pEntity, char *pszCommand);
extern int   GetTFCBuildingType(edict_t *pEntity);
extern float NTF_DmgTFCBuilding(edict_t *pEntity, float flDamage, int iType);
extern void  NTF_DmgNeoTFBuilding(edict_t *pEntity, float flDamage);
extern int   ntfMsgIdHideWeapon;
extern void  m_DispatchSpawn(edict_t *pEntity);
extern void  m_DispatchBlocked(edict_t *pentBlocked, edict_t *pentOther);
extern void  NeoTFSetEntKeyValue(edict_t *pEntity, char *pszKey, char *pszValue);
extern void  NeoTFTalkEntity(edict_t *pEntity, char *pszText);
extern char *NTF_RANDOM_STRING(int iLength);
extern char *UTIL_dtos1(int d);
extern void  UTIL_MoveToOrigin(edict_t *pEntity, const Vector &vecGoal, float flDist, int iMoveType); // 00129798
extern float UTIL_CeilingZ(const Vector &vecOrigin);                                        // 0012dd68
extern bool  UTIL_WeaponStrip(edict_t *pEntity);                                            // 00116900
extern void  UTIL_KillEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname);        // 0012c0fc
extern edict_t *UTIL_GetEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname);      // 0012c048
extern int   NTF_GiveClassTFCWeapon(edict_t *pEntity);                                      // 00116a1c
extern edict_t *NTF_SpawnRocket(const Vector &vecOrigin, const Vector &vecDir,
                                int iSpeed, edict_t *pOwner);                               // 000caf60
extern void  NTF_FireBullets(edict_t *pEntity, int cShots, const Vector &vecSrc,
                             const Vector &vecDirShooting, const Vector &vecSpread,
                             float flDistance, int iBulletType, int iTracerFreq,
                             int iDamage, edict_t *pAttacker, const char *pszClassname);    // 000c66b4
extern edict_t *NTF_DeployViewEnt(edict_t *pPlayer, edict_t *pTank,
                                  const Vector &vecOrigin, const Vector &vecParams);        // 000e83d0
extern bool  NeoTFIsPlayerBot(edict_t *pEntity);                                            // 00111890
extern bool  NeoTFClientDisconnected(edict_t *pEntity);                                     // 001116a8
extern void  NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszText);                        // 000ee9d0
extern void  NTF_ServerLogCommand(edict_t *pEntity, char *pszCommand);                      // 000b21a4
extern void  NTF_KillPlayer(edict_t *pVictim, edict_t *pAttacker, const char *pszWeapon);   // 000c5b74
extern CBaseEntity *GetClosestEnemy(CBaseEntity *pLooker, const Vector &vecOrigin,
                                    float flRange, float flDot, bool bVisible);             // 00113210
extern CBaseEntity *GetClosestPlayer(CBaseEntity *pLooker, const Vector &vecOrigin,
                                     float flRange, float flDot, bool bVisible);            // 001136c4
extern CBaseEntity *GetClosestFriendly(CBaseEntity *pLooker, const Vector &vecOrigin,
                                       float flRange, float flDot, bool bVisible,
                                       bool bPlayersOnly);                                  // 00113480
extern bool  FBoxVisible(edict_t *pLooker, edict_t *pTarget, Vector &vecTargetOrigin, float flSize); // 0012db80
extern bool  FVisible(const Vector &vecOrigin, edict_t *pEntity);                           // 0012a094
extern void  UTIL_ClientSpeak(edict_t *pEntity, const char *pszSentence);                   // 0012dad8
extern int   NeoTFGetIFF(edict_t *pOne, edict_t *pTwo);                                     // 001127c0
extern float NeoTFGetEntityHealthPercent(float flHealth, int iMax);                         // 0010e730
extern void  NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCommand, edict_t *pAgainst); // 000b1178
// Implemented by the admin/ITG subsystem -- see the NOT PORTED note below.
extern int   NTF_TankAdjPlayerRocketAmmo(edict_t *pEntity, int iAmount);                    // 000edc0c

extern int   ntfMsgIdDamage;                // 0014d11c
extern int   ntfMsgIdSecAmmoIcon;
extern int   ntfMsgIdCurWeapon;
extern int   ntfMsgIdAmmoX;
extern int   ntfMsgIdWeaponList;

// ---------------------------------------------------------------------------
// Anim-event dispatch (called from the animation layer).
// ---------------------------------------------------------------------------
extern void NTF_HandleAnimEvent      (edict_t *pEntity, MonsterEvent_t *pEvent); // 000c5458
extern void CTentacle_HandleAnimEvent(edict_t *pEntity, MonsterEvent_t *pEvent); // 000dc44c
extern void NTF_Hgrunt_HandleAnimEvent(edict_t *pEntity, MonsterEvent_t *pEvent);// 000e8340
extern float NTF_HgruntSetYawSpeed   (edict_t *pEntity);                         // 000e82d8

// ---------------------------------------------------------------------------
// HGrunt.
//
// DEAD CODE in 1.9.0: the only spawner, NTF_CreateHGrunt @ 000e5178, is a bare
// "return 0;", so nothing in the shipped mod can produce an
// "ntf_monster_hgrunt". Ported for completeness -- the function exists in the
// binary and NTF_TransBeaconThink, the tentacle and the barnacle all have
// (unreachable) hgrunt branches.
//
// entvars_t remap:
//   owner player      pev->euser1        (edict+788)
//   followed player   pev->euser2        (edict+792)
//   repel beam        pev->euser3        (edict+796)
//   enemy             pev->enemy         (edict+528)
//   state             pev->iuser1        (edict+708)  0 normal / 1 repelling /
//                                                     2 held by a barnacle
//   walking flag      pev->iuser3        (edict+716)
//   escorting flag    pev->impulse       (edict+516)
//   MP5 ammo          pev->button        (edict+512)
//   map-spawned flag  pev->playerclass   (edict+652)
//   resting yaw       pev->fov           (edict+660)
//   last yaw move     pev->iStepLeft     (edict+688)
//   lifetime expiry   pev->fuser1        (edict+724)
//   next attack       pev->fuser2        (edict+728)
//   next move tick    pev->fuser4        (edict+736)
//   goal position     pev->vuser1        (edict+740)
//   desired velocity  pev->vuser2        (edict+752)
//   next pain sound   pev->pain_finished (edict+640)
//   next speech       pev->teleport_time (edict+564)
// ---------------------------------------------------------------------------
#define HGRUNT_DEATH_THRESHOLD  999600.0

#define HGRUNT_STATE_NORMAL     0
#define HGRUNT_STATE_REPEL      1
#define HGRUNT_STATE_BARNACLED  2

// Blocked-probe bits built by the movement code.
#define HGRUNT_BLOCKED_FEET     1
#define HGRUNT_BLOCKED_STEP     2

extern bool  NTF_HGruntThink(edict_t *pEntity);                                  // 000e5184

// ---------------------------------------------------------------------------
// Tentacle.
//
// entvars_t remap (CTentacle members -> pev fields):
//   m_flInitialYaw   pev->fov            (edict+660)
//   m_iGoalAnim      Anim[i].iGoalAnim
//   m_iDir           Anim[i].iDir
//   m_iSoundLevel    pev->iuser1         (edict+708)
//   think state      pev->iuser2         (edict+712)
//   m_iTapSound      pev->iuser3         (edict+716)
//   m_flHitTime      pev->fuser1         (edict+724)
//   m_flSoundYaw     pev->fuser2         (edict+728)
//   m_flTapRadius    pev->fuser3         (edict+732)
//   m_flMaxYaw       pev->fuser4         (edict+736)
//   m_vecPrevSound   pev->vuser1         (edict+740)
//   spawn delay      pev->vuser2.x       (edict+752)
//   pit-respawn timer pev->vuser2.y      (edict+756)
//   last-seen health pev->vuser2.z       (edict+760)
//   m_flFramerateAdj pev->armortype      (edict+568)
//   m_flSoundTime    pev->teleport_time  (edict+564)
//   m_flNextSong     pev->pain_finished  (edict+640)
//   m_flPrevSoundTime pev->radsuit_finished (edict+644)
//   m_iHitDmg        pev->dmg            (edict+608)
//   invulnerable     pev->button         (edict+512)
//   owner player     pev->euser1         (edict+788)
//   map-spawned flag pev->playerclass    (edict+652)
// ---------------------------------------------------------------------------
extern edict_t *NTF_CreateTentacle(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                                   int iTapSound, float flSweepArc, bool bInvulnerable);   // 000da784
extern bool  NTF_CTentacleThink              (edict_t *pEntity);                 // 000dacfc
extern void  CTentacle_HitTouch              (edict_t *pEntity, edict_t *pOther);// 000dc710
extern void  CTentacle_SetObjectCollisionBox (edict_t *pEntity);                 // 000da6d0
extern int   CTentacle_Level                 (edict_t *pEntity, float dz);       // 000dac10
extern float CTentacle_MyHeight               (edict_t *pEntity);                // 000dac70
extern int   CTentacle_MyLevel                (edict_t *pEntity);                // 000dacb8
extern CBaseEntity *CTentacleSoundEnt         (edict_t *pEntity);                // 000dcca8
extern void  CTentacle_PlayHitSiloSndArray (edict_t *pEntity, const Vector &vecOrigin, int iRadius); // 000dc300
extern void  CTentacle_PlayHitDirtSndArray (edict_t *pEntity, const Vector &vecOrigin, int iUnused); // 000dc34c
extern void  CTentacle_PlayHitWaterSndArray(edict_t *pEntity, const Vector &vecOrigin, int iUnused); // 000dc3cc

// ---------------------------------------------------------------------------
// Barnacle.
//
// entvars_t remap (CBarnacle members -> pev fields):
//   m_hEnemy          pev->enemy         (edict+528)
//   m_fTongueExtended pev->impulse       (edict+516)
//   m_cGibs           pev->iuser1        (edict+708)
//   think state       pev->iuser2        (edict+712)
//   m_fLiftingPrey    pev->iuser3        (edict+716)
//   m_flTongueAdj     pev->fuser1        (edict+724)
//   m_flKillVictimTime pev->fuser2       (edict+728)
//   m_flAltitude      pev->fuser3        (edict+732)
//   spawn delay       pev->fuser4        (edict+736)
//   spawn origin      pev->vuser1        (edict+740)
//   prey hold origin  pev->vuser2        (edict+752)
//   next gib time     pev->pain_finished (edict+640)
//   m_flFieldOfView   pev->fov           (edict+660)
//   chew damage       pev->dmg           (edict+608)
// ---------------------------------------------------------------------------
extern edict_t *NTF_CreateBarnacle(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles); // 000cc784
extern bool  NTF_BarnacleThink(edict_t *pEntity);                                // 000ccb3c
extern CBaseEntity *CBarnacleTongueTouchEnt(CBaseEntity *pBarnacle, float *pflLength); // 000ce0e0

// ---------------------------------------------------------------------------
// Cycler / clip brush / xen trees.
// ---------------------------------------------------------------------------
extern edict_t *NTF_CreateCycler(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                                 const Vector &vecVelocity, int iModel);         // 000dfc84
extern edict_t *NTF_CreateClipBrush(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                                    const Vector &vecVelocity);                  // 000de65c
extern bool  NTF_ClipBrushThink(edict_t *pEntity);                               // 000de800

// ---------------------------------------------------------------------------
// Tanks. NTF_CreateTank and NTF_CreateHGrunt are DEAD in 1.9.0 -- both compile
// to a bare "return 0" in the shipped .so (see the .cpp).
// ---------------------------------------------------------------------------
extern edict_t *NTF_CreateTank  (edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                                 const Vector &vecVelocity, int iType);          // 000eb1f0
extern edict_t *NTF_CreateHGrunt(edict_t *pOwner, const Vector &vecOrigin, const Vector &vecAngles,
                                 const Vector &vecVelocity, int iType);          // 000e5178
extern bool   NTF_CreateTankGroup(edict_t *pOwner, const Vector &vecOrigin,
                                  int iTeam, bool bTakeDamage);                  // 000e0140
extern bool   NTF_CreateTankLaserGroup(edict_t *pOwner, const Vector &vecOrigin,
                                       int iTeam, bool bTakeDamage);             // 000e0f78
extern bool   NTF_TankThink             (edict_t *pEntity);                      // 000eb1fc
extern void   NTF_RunTankPhysics        (edict_t *pEntity);                      // 000edcdc
extern void   NTF_TankTouch             (edict_t *pEntity, edict_t *pOther);     // 000edb34
extern Vector NTF_MoveTankTurret        (edict_t *pEntity);                      // 000ed938
extern void   SetTurretAnim             (edict_t *pEntity, int iAnim);           // 000cac84
// NTF_TankAdjPlayerRocketAmmo @ 000edc0c is now ported, in ntf_admin.cpp,
// along with the infotfgoal_t descriptor and NTF_Init_ITG / NTF_SetUseITG it
// depends on. The extern above is unchanged.

// ---------------------------------------------------------------------------
// Tank state, all in otherwise-unused entvars_t fields.
//   pev->euser1     builder / owning player       (edict+788)
//   pev->euser3     current driver                (edict+796)
//   pev->euser4     the ntf_view_ent camera       (edict+800)
//   pev->playerclass control state, TANKCTRL_*    (edict+652)
//   pev->iuser2     seat mode, TANKMODE_*         (edict+712)
//   pev->iuser3     MG muzzle attachment toggle, +-1 (edict+716)
//   pev->button     reserve rocket ammo           (edict+512)
//   pev->oldbuttons rockets loaded in the clip    (edict+700)
//   pev->speed      current drive speed           (edict+632)
//   pev->weapons    "physics disabled" flag       (edict+488)
//   pev->weaponanim pending muzzle-flash bits     (edict+664)
//   pev->dmg        |horizontal velocity|, clamped 50..300 (edict+608)
//   pev->fuser1     last-seen health              (edict+724)
//   pev->fuser2     next rocket time              (edict+728)
//   pev->fuser3     re-solidify time              (edict+732)
//   pev->fuser4     next "press USE" hint time    (edict+736)
//   pev->vuser1     respawn origin                (edict+740)
//   pev->dmgtime    enter/exit lockout            (edict+612)
//   pev->pain_finished    next MG bullet time     (edict+640)
//   pev->radsuit_finished next reload tick        (edict+644)
//   pev->teleport_time    seat-switch debounce    (edict+564)
// ---------------------------------------------------------------------------
#define TANKCTRL_NODRIVER       0
#define TANKCTRL_NEWDRIVER      1
#define TANKCTRL_DRIVERREADY    2

#define TANKMODE_DRIVER         1
#define TANKMODE_GUNNER         2
#define TANKMODE_TRANSDRIVER    3
#define TANKMODE_TRANSGUNNER    4

#define TANK_DEATH_THRESHOLD    999500.0    // 500 damage taken
#define TANK_MAX_HEALTH         500         // for the health-percent readout

#define TANK_SEQ_IDLE           1
#define TANK_SEQ_MGFIRE         10
#define TANK_SEQ_ROCKETFIRE     11

// The func_tank group's colormap. topcolor 100 / bottomcolor 110 == the green
// remap; this is the 1.9.0 changelog's "func_tank colour is now green", and
// the same mechanism behind "all NeoTF buildables support colour-mapped
// models".
#define NTF_TANK_COLORMAP   28260   // 100 + 110 * 256

// ---------------------------------------------------------------------------
// Shared.
// ---------------------------------------------------------------------------
extern int NTF_Classify(edict_t *pEntity);                                       // 000c7ee4

#endif // NTF_MONSTERS_H
