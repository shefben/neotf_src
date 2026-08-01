//=============================================================================
// ntf_anim.h -- NeoTF 1.9.0 studio-model animation layer.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). Binary
// addresses are given next to each prototype.
//
// This is the Half-Life SDK's CBaseAnimating / CBaseMonster animation code
// (dlls/animation.cpp + dlls/monsters.cpp), rewritten from C++ member
// functions into flat C functions that take an edict_t*. NeoTF is a
// server-side-only Metamod plugin, so it cannot call through the game DLL's
// CBaseEntity vtable; all per-monster state that the SDK kept in class members
// lives either in unused entvars_t fields or in the Anim[] parallel array
// below.
//
// The functions read the CBaseAnimating members m_flFrameRate,
// m_flGroundSpeed, m_flLastEventCheck, m_fSequenceFinished and m_fSequenceLoops
// straight out of the game DLL's private data (edict->pvPrivateData), exactly
// as the binary does -- in the shipped .so these are the dwords at
// pvPrivateData +44/+48/+52/+56/+60.
//=============================================================================

#ifndef NTF_ANIM_H
#define NTF_ANIM_H

// ---------------------------------------------------------------------------
// anim_t / Anim[NTF_MAX_ENTS] now live in neotf.h alongside the other
// per-entity tables (util.cpp's FNeoFlagged / NEOFLAG need Anim[i].NeoFlags).
// The array itself is still defined in ntf_anim.cpp.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Monster type ids returned by NTF_GetMonsterType @ 000c45e4.
// ---------------------------------------------------------------------------
#define NTF_MONSTER_NONE        0
#define NTF_MONSTER_HGRUNT      1
#define NTF_MONSTER_BARNACLE    2
#define NTF_MONSTER_TENTACLE    3

// ---------------------------------------------------------------------------
// Animation layer.
// ---------------------------------------------------------------------------
extern void  NTF_InitAnimVars          (edict_t *pEntity);                          // 000c469c
extern int   NTF_GetMonsterType        (edict_t *pEntity);                          // 000c45e4
extern float NTF_ChangeYaw             (edict_t *pEntity, int yawSpeed);            // 000c47b8
extern float NTF_SetYawSpeed           (edict_t *pEntity);                          // 000c491c
extern void  NTF_SetActivity           (edict_t *pEntity, int NewActivity);         // 000c498c
extern int   NTF_LookupActivity        (edict_t *pEntity, int activity);            // 000c4acc
extern int   NTF_LookupActivityHeaviest(edict_t *pEntity, int activity);            // 000c4b68
extern int   LookupSequence            (edict_t *pEntity, const char *label);       // 000c4c54
extern void  NTF_SetSequenceByName     (edict_t *pEntity, char *label);             // 000c4cc8
extern float NTF_StudioFrameAdvance    (edict_t *pEntity, float flInterval);        // 000c4d54
extern int   NTF_GetSequenceFlags      (edict_t *pEntity);                          // 000c4ecc
extern void  NTF_GetSequenceInfo       (edict_t *pEntity);                          // 000c4f1c
extern void  NTF_ResetSequenceInfo     (edict_t *pEntity);                          // 000c5000
extern void  NTF_DispatchAnimEvents    (edict_t *pEntity, float flInterval);        // 000c508c
extern int   GetAnimationEvent         (edict_t *pEntity, MonsterEvent_t *pMonsterEvent,
                                        float flStart, float flEnd, int index);     // 000c5188
extern int   NTF_FindTransition        (edict_t *pEntity, int iEndingAnim,
                                        int iGoalAnim, int *piDir);                 // 000c52f4
extern int   FindTransition            (edict_t *pEntity, int iEndingAnim,
                                        int iGoalAnim, int *piDir);                 // 000c5334
extern float NTF_SetController         (edict_t *pEntity, int iController, float flValue); // 000c54a8
extern void  NTF_InitBoneControllers   (edict_t *pEntity);                          // 000c5688
extern float NTF_SetBlending           (edict_t *pEntity, int iBlender, float flValue);    // 000c56d8
extern void  SetBodygroup              (edict_t *pEntity, int iGroup, int iValue);  // 000c583c
extern int   GetBodygroup              (edict_t *pEntity, int iGroup);              // 000c58b4

#endif // NTF_ANIM_H
