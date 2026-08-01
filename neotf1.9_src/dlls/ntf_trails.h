//=============================================================================
// ntf_trails.h -- NeoTF 1.9.0 entity trail / marker effect helpers.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004).
//
// The trail system spawns a swarm of small "ntf_trail" / "ntf_skulltrail"
// entities parented to a player and keyed by pev->euser1 == the player, then
// kills them by classname + euser1 match. Six creator functions exist:
//
//     NeoTFAddDHelixTrailToEntity  @ 001090cc  (edict_t*, Vector, Vector,
//     NeoTFAddDHelixTrailToEntity2 @ 001099ec   Vector, int, bool, float)
//     NeoTFAddDHelixTrailToEntity3 @ 0010a2fc
//     NeoTFAddDHelixTrailToEntity4 @ 0010ac0c
//     NeoTFAddDHelixTrailToEntity5 @ 0010b51c
//     NeoTFAddTHelixTrailToEntity  @ 0010be2c  (edict_t*, Vector, Vector,
//                                               Vector, int, bool, int, float)
//
// (the trailing "2".."5" variants use the classnames "ntf_trail2".."ntf_trail5"
// -- those five literals sit consecutively in .rodata next to "ntf_trail").
//
// All six FAILED TO DECOMPILE (Hex-Rays "Failed to decompile function at
// 0x...") -- they are among the densest x87 code in the binary -- and were
// recovered from raw x86 disassembly instead. See the ntf_trails.cpp header
// for the method and for the table of what differs between the six.
//
// The Vector arguments are BY VALUE at source level even though the
// disassembly dereferences them (`mov edx,[ebp+0xc]; mov eax,[edx]`): the `G`
// prefix in the mangled `G6Vector` is g++ 2.x's marker for "class passed by
// value but handed over as an invisible reference", which is how GCC 2.95
// implements by-value passing of a class with a copy constructor. This matches
// the declaration ntf_multigun.h already carries, and it is what lets its call
// site pass Vector(127,64,0) temporaries.
//=============================================================================

#ifndef NTF_TRAILS_H
#define NTF_TRAILS_H

// Owned by another subsystem; declared here so this TU builds standalone.
extern void m_DispatchSpawn(edict_t *pEntity);

extern void NeoTFKillTrail(edict_t *pEntity);                       // 0010e568
extern void NeoTFKillSkullTrail(edict_t *pEntity);                  // 0010c854
extern void NeoTFAddSkullTrail(edict_t *pEntity);                   // 0010c7e0

// The strand animators. One per builder variant; NeoTFDispatchThink picks by
// the "ntf_trail".."ntf_trail5" classname.
extern bool NeoTFTrailThink(edict_t *pEntity);                      // 0010c890
extern bool NeoTFTrailThink2(edict_t *pEntity);                     // 0010ce48
extern bool NeoTFTrailThink3(edict_t *pEntity);                     // 0010d40c
extern bool NeoTFTrailThink4(edict_t *pEntity);                     // 0010d9d8
extern bool NeoTFTrailThink5(edict_t *pEntity);                     // 0010df9c

// The free-floating "super trail" beacon. ntf_admin.cpp's trailme command is
// the only caller; the signature already in ntf_admin.h is correct.
extern void NeoTFSuperTrail(edict_t *pEntity, int iRadius, bool bGlow,
                            bool bWhite, bool bFollow);             // 000b1488
extern bool NeoTFSuperTrailThink(edict_t *pEntity);                 // 000b170c

// Owned by another subsystem; declared here so this TU builds standalone.
extern void NEOFLAG(edict_t *pEntity, int iFlag);
extern void UTIL_KillEntityByOwner(edict_t *pOwner, int iMode,
                                   char *pszClassname);

extern void NeoTFAddDHelixTrailToEntity(edict_t *pEntity, Vector vecCol1,
                                        Vector vecCol2, Vector vecCol3,
                                        int iRadius, bool bGlow,
                                        float flSpeed);             // 001090cc
extern void NeoTFAddDHelixTrailToEntity2(edict_t *pEntity, Vector vecCol1,
                                         Vector vecCol2, Vector vecCol3,
                                         int iRadius, bool bGlow,
                                         float flSpeed);            // 001099ec
extern void NeoTFAddDHelixTrailToEntity3(edict_t *pEntity, Vector vecCol1,
                                         Vector vecCol2, Vector vecCol3,
                                         int iRadius, bool bGlow,
                                         float flSpeed);            // 0010a2fc
extern void NeoTFAddDHelixTrailToEntity4(edict_t *pEntity, Vector vecCol1,
                                         Vector vecCol2, Vector vecCol3,
                                         int iRadius, bool bGlow,
                                         float flSpeed);            // 0010ac0c
extern void NeoTFAddDHelixTrailToEntity5(edict_t *pEntity, Vector vecCol1,
                                         Vector vecCol2, Vector vecCol3,
                                         int iRadius, bool bGlow,
                                         float flSpeed);            // 0010b51c
extern void NeoTFAddTHelixTrailToEntity(edict_t *pEntity, Vector vecCol1,
                                        Vector vecCol2, Vector vecCol3,
                                        int iRadius, bool bGlow, int iSkull,
                                        float flSpeed);             // 0010be2c

#endif // NTF_TRAILS_H
