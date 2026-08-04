//=============================================================================
// ntf_admin.h -- NeoTF 1.9.0 admin / authorisation / messaging subsystem.
//
// Recovered from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004). Binary
// addresses of the functions each declaration corresponds to are given next
// to the prototype. The admin system does not exist at all in 1.1 -- it
// arrived in 1.6 -- so everything in this header is new code.
//=============================================================================

#ifndef NTF_ADMIN_H
#define NTF_ADMIN_H

// ---------------------------------------------------------------------------
// AUTH levels.
//
// Values read verbatim out of the shipped ntf_users.ini category table and
// cross-checked against every NeoTFIsAuthorized(pEntity, N) call site inside
// NeoTF_AdminCommands @ 0009dd3c and NeoTFClientCommand @ 0009a5ec.
//
// A user's auth is the sum of the categories they hold; NeoTFIsAuthorized()
// ORs in the "ntf_auth_default" cvar and requires (user | default) & required
// == required, i.e. ALL bits of the requirement must be present.
//
// NOTE the ini file warns these were re-organised between 1.6.x and 1.9.
// ---------------------------------------------------------------------------
#define AUTH_LOWLEVEL   1       // trailme*, neotf_checkdev*, neotf_timeleft
#define AUTH_LLAMACAGE  2       // llamacage*, llamafy*, llamaport
#define AUTH_SAY        4       // admin say commands + the messaging system
#define AUTH_NOCLIP     8       // toggleclip / neotf_noclip
#define AUTH_ADD        16      // addarmor / addhealth
#define AUTH_GIVE       32      // neotf_give* commands            (NEW in 1.9)
#define AUTH_GODMODE    64      // togglegod / neotf_godmode
#define AUTH_NUKE       128     // apachenuke
#define AUTH_ELVIS      256     // ntf_elvis / gargantua
#define AUTH_DEVSTUFF   512     // misc development commands, ntf_reload
#define AUTH_MAPENT     1024    // triggerhurt / triggerteleport / ammopack
#define AUTH_FUN        2048    // misc fun commands
#define AUTH_KICKBAN    4096    // kick / ban players
#define AUTH_EXEC       8192    // execute console commands on players
#define AUTH_PASS       16384   // password / map / teamplay / neotf_cvar
#define AUTH_LLAMACTRL  32768   // llama control / torture commands

#define NTF_AUTHFILE    "tfc/addons/NeoTF/ntf_users.ini"
#define NTF_MSGFILE     "tfc/addons/NeoTF/data/ntf_messages.dat"

// ---------------------------------------------------------------------------
// Auth list node. malloc(0x48) == 72 bytes in NeoTFReadAuthList @ 00088c50:
//   +0   char id[64]      SteamID, WONID or IP, verbatim from the ini line
//   +64  int  auth        the numeric auth total
//   +68  next
// ---------------------------------------------------------------------------
typedef struct authlist_s
{
    char                id[64];
    int                 auth;
    struct authlist_s   *next;
} authlist_t;

// ---------------------------------------------------------------------------
// Stored private message. malloc(0x4C4) == 1220 bytes in NeoTFStoreMsg
// @ 00089520:
//   +0     char to[64]        recipient id ("0" == the console administrator)
//   +64    char fromid[64]    sender's auth id ("0" for the console)
//   +128   char fromname[64]  sender's netname ("ConsoleAdmin" for the console)
//   +192   char text[1024]
//   +1216  next
// ---------------------------------------------------------------------------
typedef struct ntfmsg_s
{
    char                to[64];
    char                fromid[64];
    char                fromname[64];
    char                text[1024];
    struct ntfmsg_s     *next;
} ntfmsg_t;

extern authlist_t *ntf_authlist;
extern ntfmsg_t   *ntf_msglist;

// ---------------------------------------------------------------------------
// "ITG" -- the info_tfgoal descriptor, 0x1460 == 5216 bytes.
//
// NeoTF never hand-rolls the TFC bonus items; it fills one of these in, then
// hands it to CREATE_NAMED_ENTITY("info_tfgoal") + NTF_Set_ITG_KeyVal(), which
// replays every field as a TFC keyvalue through NeoTFSetEntKeyValue(). The
// field NAMES below are the literal TFC keyvalue strings pushed by
// NTF_Set_ITG_KeyVal @ 0011486c; the OFFSETS come from the zero-fill in
// NTF_Init_ITG @ 0011472c and from the ebp-relative stores in the callers
// (NeoTF_AdminCommands' ITG base is ebp-0x3e80, NTF_TankAdjPlayerRocketAmmo's
// is ebp-0x1460).
//
// The float/int split is settled by the disassembly: fields written with
// `fld` + `fistp` before UTIL_dtos1 are floats, fields loaded straight into
// eax are ints, and ammo_detpack is a single zero-extended byte.
//
// The three char[256]/char[512] blocks are only replayed when their first
// byte is non-zero, so leaving them empty means "do not set this key".
// ---------------------------------------------------------------------------
typedef struct infotfgoal_s
{
    float   armortype;              // 0x0000
    char    netname[256];           // 0x0004
    float   wait;                   // 0x0104
    float   delay_time;             // 0x0108
    int     maxammo_shells;         // 0x010C
    int     maxammo_nails;          // 0x0110
    int     t_length;               // 0x0114
    char    noise[256];             // 0x0118
    float   health;                 // 0x0218
    int     armorvalue;             // 0x021C
    int     armorclass;             // 0x0220
    int     ammo_shells;            // 0x0224
    int     ammo_nails;             // 0x0228
    int     ammo_rockets;           // 0x022C
    int     ammo_cells;             // 0x0230
    int     ammo_medikit;           // 0x0234
    unsigned char ammo_detpack;     // 0x0238  byte-wide in the binary
    int     no_grenades_1;          // 0x023C
    int     no_grenades_2;          // 0x0240
    float   invincible_finished;    // 0x0244
    float   invisible_finished;     // 0x0248
    float   super_damage_finished;  // 0x024C
    int     owned_by;               // 0x0250
    char    deathtype[512];         // 0x0254
    char    b_b[512];               // 0x0454
    char    message[512];           // 0x0654
    char    b_t[512];               // 0x0854
    char    b_n[512];               // 0x0A54
    char    speak[512];             // 0x0C54
    char    AP_speak[512];          // 0x0E54
    char    team_speak[512];        // 0x1054
    char    non_team_speak[512];    // 0x1254
    int     goal_activation;        // 0x1454
    int     goal_effects;           // 0x1458
    int     goal_result;            // 0x145C
} infotfgoal_t;                     // 0x1460 == 5216

// ---------------------------------------------------------------------------
// Per-player admin state.
//
// In the binary these are FIELDS of the big shared per-entity tables rather
// than tables of their own:
//
//   NTF_PlayerIP[]    lives in EntChar[NTF_MAX_ENTS][546]  (IDA renders the
//                     base as the synthetic symbol `s1`; the byte offset
//                     inside the 546-byte record is NOT yet resolved).
//   NTF_MsgReplyTo[]  ditto, IDA symbol `dest`.
//   NTF_MsgReceived[] is EntBool[i][2]  (EntBool base 0027d460, the code
//                     reads byte_27D462[19 * ENTINDEX]).
//
// They are kept here as separate arrays so this translation unit compiles and
// links standalone. Fold them into EntChar/EntBool once that table lands.
// NTF_PlayerIP must be filled in by ClientConnect for IP-based auth to work.
// ---------------------------------------------------------------------------
extern char NTF_PlayerIP[NTF_MAX_ENTS][64];
extern char NTF_MsgReplyTo[NTF_MAX_ENTS][64];
extern bool NTF_MsgReceived[NTF_MAX_ENTS];

// ---------------------------------------------------------------------------
// EntInfo2[NTF_MAX_ENTS][84] int-field indices used by the admin commands.
// EntInfo2 base is 002ec460; the 84-byte record is 21 ints.
//     [ 0] gag flag              EntInfo2[21*i]           (neotf_gag)
//     [ 1] llama flag            dword_2EC464[21*i]       (neotf_llama)
//     [20] locked class number   dword_2EC480[21*i + 12]  (neotf_classlock)
// ---------------------------------------------------------------------------



// ---------------------------------------------------------------------------
// Owner-match modes for NTF_RemoveEntByOwner @ 000b1ce4.
// ---------------------------------------------------------------------------
#define REMOVE_BY_OWNER         0   // pev->owner  == admin
#define REMOVE_BY_EUSER1        1   // pev->euser1 == admin
#define REMOVE_BY_EUSER2        2   // pev->euser2 == admin
#define REMOVE_BY_EUSER3        3   // pev->euser3 == admin
#define REMOVE_BY_EUSER4        4   // pev->euser4 == admin
#define REMOVE_BY_OWNER_EUSER1  5   // pev->owner OR pev->euser1 == admin

// ---------------------------------------------------------------------------
// Auth system.
// ---------------------------------------------------------------------------
extern void NeoTFReadAuthList(void);                                // 00088c50
extern bool NeoTFIsAuthorized(edict_t *pEntity, int iRequired);     // 00088f40

// ---------------------------------------------------------------------------
// Support helpers.
// ---------------------------------------------------------------------------
extern bool NTF_IsBadExecCmd(char *pszCmd);                   // 00114318
extern void NeoTFExecClientCommand(edict_t *pEntity, char *pszCmd);
                                                                    // 00113188
extern void NeoTFLogCommand(edict_t *pEntity, char *pszCmd);  // 000b1110
extern void NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCmd,
                                   edict_t *pTarget);               // 000b1178
extern void NTF_ServerLogCommand(edict_t *pEntity, char *pszCmd);
                                                                    // 000b21a4
extern int  NTF_RemoveEnt(edict_t *pEntity, char *pszName,
                          char *pszCmd);                      // 000b1874
extern int  NTF_RemoveEntByOwner(edict_t *pEntity, char *pszName,
                                 char *pszCmd, int iMode);    // 000b1ce4
extern bool NTF_FKillByNetname(const char *pszName);                // 00116e60
extern int  GetPlayerIndex(const char *pszName);                    // 000b0f24
extern edict_t *FindPlayerByName(const char *pszName);              // 000b10d0
extern int  NTF_GetDevIndex(const char *pszAuthID);                 // 00113a90
extern bool NeoTFIsValidNeoCvar(char *pszCvar, bool bAllowRestricted);
                                                                    // 00087278

// ---------------------------------------------------------------------------
// info_tfgoal (ITG) spawn helpers.
//
// NTF_Init_ITG zeroes a descriptor, NTF_Set_ITG_KeyVal replays it onto a live
// entity, and the three Create/SetUse/SetTouch wrappers do the whole
// create -> keyvalue -> spawn -> fire -> dress dance. Every entity-spawn
// command in the mod (and NTF_SVConCreate) is built out of these.
// ---------------------------------------------------------------------------
extern void  NTF_Init_ITG(infotfgoal_t *pITG);                      // 0011472c
extern void  NTF_Set_ITG_KeyVal(edict_t *pEntity,
                                const infotfgoal_t &itg);           // 0011486c
extern edict_t *NTF_CreateITG(const Vector &vecOrigin,
                              const infotfgoal_t &itg);             // 000deed4
extern void  NTF_SetUseITG(edict_t *pEntity, const infotfgoal_t &itg,
                           bool bKillMe);                           // 000cfd6c
extern void  NTF_SetTouchITG(edict_t *pEntity, const infotfgoal_t &itg,
                             bool bKillMe);                         // 000cfed0

// Restocks the tank driver's rocket ammo through a one-shot ITG. Also declared
// in ntf_monsters.h (NTF_TankThink calls it in four places); the definition
// lives here because the ITG descriptor does.
extern int   NTF_TankAdjPlayerRocketAmmo(edict_t *pEntity, int iAmount);
                                                                    // 000edc0c

// ---------------------------------------------------------------------------
// Shared entity / engine utilities. These belong in util.cpp (they are in the
// util half of the binary), and NeoTFShowMenu/NeoTFClearMenu belong to the
// menu subsystem, but nothing in this tree defines them yet and the admin +
// ntfsv_create surface cannot link without them. DEFINED IN ntf_admin.cpp.
// ---------------------------------------------------------------------------
extern float UTIL_FloorZ(const Vector &vecOrigin);                  // 0012dd10
extern char *UTIL_FvoxGetTime(int iSeconds);                        // 0012d854
extern char *UTIL_VecToString(const Vector &vecIn);                 // 00114dc0
extern int   UTIL_GetEntityCount(char *pszClassname);               // 0012c280
extern int   UTIL_GetEntityCtByOwner(edict_t *pOwner, int iMode,
                                     char *pszClassname);           // 0012c19c
extern edict_t *UTIL_GetEntityByOwner(edict_t *pOwner, int iMode,
                                      char *pszClassname);          // 0012c048
extern bool  UTIL_FindEntityByOwner(edict_t *pOwner, int iMode,
                                    char *pszClassname);            // 0012c01c
extern void  UTIL_KillEntityByOwner(edict_t *pOwner, int iMode,
                                    char *pszClassname);            // 0012c0fc
extern void  NeoTFSetEntKeyValue(edict_t *pEntity, char *pszKey,
                                 char *pszValue);                   // 0011310c
extern char *NTF_RANDOM_STRING(int iLength);                        // 001138d4
extern void  NeoTF_GiveNamedItem(edict_t *pEntity, const char *pszItem);
                                                                    // 000b0c74
// The menu subsystem, such as it is -- three functions, owned here.
extern void  NeoTFShowMenu(edict_t *pEntity, int iSlots, int iTime,
                           int bNeedMore, char *pszText);           // 00111b1c
extern void  NeoTFClearMenu(edict_t *pEntity);                      // 00111c8c
extern void  NeoTFTogglemenu(edict_t *pEntity);                     // 000ba60c
extern void  NeoTFReloadMOTD(edict_t *pEntity);                     // 000ba458
extern void  NTF_PrintConEntity(edict_t *pEntity, char *pszText);   // 000eea5c
extern char *NeoTFTimeStamp(void);                                  // 00112d30
extern void  NTF_GetHLmp3(edict_t *pEntity);                        // 00115be0
extern void  NTF_PlayHLmp3(edict_t *pEntity, int iMode, int iTrack);// 00115a4c
extern void  NTF_ShowTimeleft(edict_t *pEntity);                    // 00112814
extern void  NTF_ShowDate(edict_t *pEntity);                        // 00112d88

// Both m_Dispatch* families. Wrappers over the entity entry points that pick
// between our own Dispatch*() and the game DLL's, depending on whether NeoTF
// is loaded as a Metamod plugin. DEFINED IN ntf_admin.cpp; they belong in
// dll.cpp next to the Dispatch*() they wrap.
extern void  m_DispatchBlocked(edict_t *pEntity, edict_t *pOther);  // 0011936c

// ---------------------------------------------------------------------------
// The NeoTF entity-spawn family. These are the item/ammo half of what
// ntfsv_create and the admin spawn commands drive; the monster half lives in
// ntf_monsters.cpp. DEFINED IN ntf_admin.cpp.
// ---------------------------------------------------------------------------

// NTF_ItemCreate's item selector. Values read off the switch in
// NTF_ItemCreate @ 000ddc58 and cross-checked against every call site in
// NTF_SVConCreate @ 0007b624.
typedef enum
{
    NTF_ITEM_QUAD = 0,
    NTF_ITEM_INVUL,
    NTF_ITEM_INVIS,
    NTF_ITEM_AIRTANK,
    NTF_ITEM_ANTIDOTE
} NTF_ITEM;

extern edict_t *NTF_ItemCreate(edict_t *pOwner, NTF_ITEM eItem,
                               const Vector &vecOrigin, const Vector &vecAngles,
                               int iTeam, float flRespawn, float flLifetime,
                               bool bOnFloor);                      // 000ddc58
extern edict_t *NTF_MapWeapon(edict_t *pOwner, const Vector &vecOrigin,
                              const Vector &vecAngles, int iTeam, int iWeapon,
                              float flRespawn);                     // 000dce84
extern edict_t *NTF_WeaponBox(edict_t *pOwner, const Vector &vecOrigin,
                              const Vector &vecAngles, int iTeam, int iBits,
                              float flRespawn);                     // 000dd618

// The three handlers that make the two weapon pickups live. Return types are
// not mangled; all three have a single exit returning an explicit 0 or 1, so
// they are bool "handled" flags like NTF_TankThink / NTF_BarnacleThink.
// Wire them into the NeoTF think/touch dispatchers for classnames
// "ntf_item_weapon" and netname "ntf_item_weaponbox".
extern bool  NTF_MapWeaponThink(edict_t *pEntity);                  // 000dd314
extern bool  NTF_MapWeaponTouch(edict_t *pEntity, edict_t *pOther); // 000dd41c
extern bool  NTF_WeaponBoxTouch(edict_t *pEntity, edict_t *pOther); // 000dda64
extern edict_t *NTF_CreateSpeedBall(edict_t *pOwner, const Vector &vecOrigin,
                                    const Vector &vecAngles, int iTeam,
                                    float flRespawn);               // 000df85c
extern edict_t *NTF_AmmoRestock(edict_t *pOwner, const Vector &vecOrigin,
                                int iTeam, int iKind, float flRespawn);
                                                                    // 000e26a0
// Returns true when both halves were placed; the mangled name carries no
// return type, but every path ends in `mov eax,0` / `mov eax,1`.
extern bool      NTF_CreateTeleportPair(const Vector &vecEntrance,
                                        const Vector &vecExit,
                                        const Vector &vecAngles, int iTeam);
                                                                    // 000e2170

// Owned by other modules' headers, which this TU does not include.
extern int   NTF_GetTeamColormap(int iTeam);                        // 00114578
extern void  NTF_InitBoneControllers(edict_t *pEntity);             // 000c5688
extern float NTF_StudioFrameAdvance(edict_t *pEntity, float flInterval);
                                                                    // 000c4d54
extern void      NTF_SpawnAmmopack(edict_t *pEntity, int iHealth, int iArmor,
                                   int iGren1, int iGren2, bool bDetpack);
                                                                    // 000df00c
extern edict_t  *NTF_SpawnAmmoPack(edict_t *pEntity, const Vector &vecOrigin,
                                   const Vector &vecAngles, int iHealth,
                                   int iArmor, int iGren1, int iGren2,
                                   bool bDetpack, int iShells, int iCells,
                                   int iNails, int iRockets, int iTeam,
                                   int iDelay);                     // 000df260

// ---------------------------------------------------------------------------
// AdminCam. In the binary the three command words are dispatched from
// NeoTFClientCommand @ 000f6648 rather than from NeoTF_AdminCommands, exactly
// like neotf_cvar; NeoTF_AdminCamCommand() is the block lifted out of it.
// NeoTFAdminCamThink must be wired into the NeoTF think dispatcher for the
// "ntf_admincam" classname.
// ---------------------------------------------------------------------------
extern void  NeoTFActivateAdminCam(edict_t *pEntity, edict_t *pTarget);
                                                                    // 00110a50
extern bool  NeoTFAdminCamThink(edict_t *pEntity);                  // 00110c30
extern int   NeoTF_AdminCamCommand(edict_t *pEntity);        // 000f6648 +0x8918

// The ntf_msg / ntf_getmsg / ntf_dumpmsg / ntf_deletemsg / ntf_replymsg /
// ntf_reload arm of NeoTFClientCommand, lifted out the same way.
extern int   NeoTF_AdminMsgCommand(edict_t *pEntity);        // 000f6648 +0x259C

// The caged-player command trap. Must run BEFORE any of the command words it
// lists reach their real handlers.
extern int   NeoTF_CagedCommandKill(edict_t *pEntity);       // 000f6648 +0x1F3C

// menuselect. TWO blocks in the binary with different gates -- see the
// index-base note in ntf_admin.cpp before touching either.
extern int   NeoTF_ClassMenuSelect(edict_t *pEntity);        // 000f68d0, gate MenuA
extern int   NeoTF_AdminCamMenuSelect(edict_t *pEntity);     // 000f6ff0, gate MenuB

// ---------------------------------------------------------------------------
// FoxBot .far areas (ntf_areas.cpp). Signatures come off the mangled symbols:
//   AreaInside__FP7edict_si            -- edict_s *, NOT const
//   AreaInsideClosest__FP7edict_s      -- edict_s *, NOT const
//   AreaDefPointFindNearest__FP7edict_sfi
//   AreaDefPrintInfo__FP7edict_s
// NOTE FOR THE neotf.h OWNER: neotf.h:552-553 still declares the first two
// with a const edict_t *, which mangles differently and is what makes
// AreaInsideClosest show up in the LNK2019 manifest. Those two lines need the
// const dropped; ntf_areas.cpp now defines the non-const forms.
// ---------------------------------------------------------------------------
extern bool  AreaInside(edict_t *pEntity, int i);                   // 0009b1a4
extern int   AreaInsideClosest(edict_t *pEntity);                   // 0009b600
extern int   AreaDefPointFindNearest(edict_t *pEntity, float flRadius,
                                     int iCorner);                  // 0009b740
extern void  AreaDefPrintInfo(edict_t *pEntity);                    // 0009bf54
extern char *NeoTFGetAreaByTeam(int iTeam, int iArea);              // 0009c238

// ---------------------------------------------------------------------------
// The remaining tail arms of NeoTFClientCommand, lifted the same way as the
// admin/cvar/cam/msg blocks above. See the block comment in ntf_admin.cpp for
// the return-value convention: 1 means "the caller must stop processing".
//
//   NeoTF_ImpulseCommand           "ntf_impulse"                   000f67df
//   NeoTF_SayGagCheck              "say" / "say_team"              000f71cd
//                                  -> 1 means NeoTFClientCommand returns 1
//   NeoTF_DevInfoCommands          "area"/"entinfo"/"entinfo2"     000f80b0
//                                  -> 1 means NeoTFClientCommand returns 0
//   NeoTF_ToggleClipAnglesCommands "toggleclip"/"angles"/"ntf_status"
//                                                                 000ff67e
//                                  -> 1 means NeoTFClientCommand returns 0
// ---------------------------------------------------------------------------
extern void  NeoTF_ImpulseCommand(edict_t *pEntity);
extern int   NeoTF_SayGagCheck(edict_t *pEntity);
extern int   NeoTF_DevInfoCommands(edict_t *pEntity);
extern int   NeoTF_ToggleClipAnglesCommands(edict_t *pEntity);

// Callees of the four wired-but-unported arms in NeoTF_AdminMsgCommand.
extern void  NeoTFUndisguiseSpy(edict_t *pEntity);           // specials
extern void  UTIL_DumpEntity(edict_t *pEntity, int iMode);   // util
extern void  NeoTFBuildTime(edict_t *pEntity);               // 001118ac

// ---------------------------------------------------------------------------
// Welcome message. welcomeMsg @ 006cfbc0 is 3520 bytes == 40 * 88, and the
// 88 is confirmed twice over: the stride in NeoTFWelcomeMsg's print loop
// (00102ec9 `add ebx,58h`) and the memset length in NeoTFReadWelcomeMsg
// (00102da3 `push 58h`).
// ---------------------------------------------------------------------------
#define NTF_MAX_WELCOME_LINES 40
#define NTF_WELCOME_LINE_LEN  88

extern char  welcomeMsg[NTF_MAX_WELCOME_LINES][NTF_WELCOME_LINE_LEN];
extern void  NeoTFReadWelcomeMsg(void);                      // 00102d8c
extern void  NeoTFWelcomeMsg(edict_t *pEntity);              // 00102e94

// neotf_mp3_playlist -- also dispatched from NeoTFClientCommand.
extern int   NTF_MP3Playlist(edict_t *pEntity);                     // 00115ee0

// ---------------------------------------------------------------------------
// Messaging / dev-chat system.
// ---------------------------------------------------------------------------
extern void NeoTFConsoleOutput(edict_t *pEntity, char *pszText);
                                                                    // 0008918c
extern void NeoTFStoreMsg(const char *pszTo, const char *pszText,
                          edict_t *pFrom);                          // 00089520
extern void NeoTFReadMsg(void);                                     // 00089290
extern void NeoTFWriteMsg(void);                                    // 000891d8
extern bool NeoTFHasMsg(edict_t *pEntity);                          // 000897a0
extern void NeoTFNotifyMsg(edict_t *pEntity);                       // 00089900
extern void NeoTFCheckForMsg(edict_t *pEntity);                     // 0008986c
extern void NeoTFGetMsg(edict_t *pEntity);                          // 00089964
extern void NeoTFDumpMsg(edict_t *pEntity);                         // 00089b4c
extern void NeoTFDeleteMsg(edict_t *pEntity, int iIndex);           // 00089c14
extern void NeoTFReplyMsg(edict_t *pEntity);                        // 000896d8
extern void NeoTFMsg(edict_t *pEntity);                             // 00089a5c
extern void NTF_DevPSay(edict_t *pEntity);                          // 000b23f8
extern void NTF_DevSSay(edict_t *pEntity);                          // 000b2230

// ---------------------------------------------------------------------------
// The dispatcher itself, plus the neotf_cvar tool (which the binary dispatches
// from NeoTFClientCommand @ 0009a5ec rather than from NeoTF_AdminCommands).
// ---------------------------------------------------------------------------
extern int  NeoTF_AdminCommands(edict_t *pEntity);                  // 0009dd3c
extern int  NeoTF_AdminCvarCommand(edict_t *pEntity);               // 0009a5ec

// ===========================================================================
// EXTERNAL DEPENDENCIES
//
// Everything below belongs to some OTHER NeoTF 1.9 subsystem. They are
// declared here only so this translation unit compiles standalone; move each
// one to neotf.h (or the owning module's header) as it lands and delete it
// from this block. Signatures were read off the mangled symbol names in
// NeoTF_i486.so, so they should already match.
// ===========================================================================
// The engine/eiface.h shipped in this tree is the 1.1-era SDK and predates
// pfnGetPlayerAuthId, which the 1.9 binary calls directly (jump slot 6F0D7C).
// Route through a helper so the admin module builds against either header.
extern const char *NTF_GetPlayerAuthID(edict_t *pEntity);

// Beam sprite index used by the admin "point at it" effects. In the binary
// this is a global short at 006c5804+8, filled in at precache time.
extern int       ntf_sprBeam;

// NTF_SetPlayerVars__FP7edict_s @ 00117470 -- the "ntf_impulse" callee. No
// path sets eax before the epilogue at its call site (000f67f8 just restores
// the stack and falls through), so it is void.
extern void      NTF_SetPlayerVars(edict_t *pEntity);               // 00117470

extern void      NeoTFTalkEntity(edict_t *pEntity, char *pszText);
extern char     *NeoTFGetTeamName(int iTeam);
extern bool      NeoTFIsPlayerBot(edict_t *pEntity);
extern bool      NeoTFIsPlayer(edict_t *pEntity);
extern bool      NeoTFIsFlagCarrier(edict_t *pEntity);
extern bool      NeoTFIsInvulnerable(edict_t *pEntity);
extern edict_t  *UTIL_FindPlayer(const char *pszName);
extern edict_t  *UTIL_FindEntityByString2(edict_t *pentStart,
                                          const char *szKeyword,
                                          const char *szValue);
extern bool      UTIL_IsInputNumber(const char *pszInput);
extern bool      FNeoFlagged(edict_t *pEntity, int iFlag);
extern void      NEOFLAG(edict_t *pEntity, int iFlag);
extern float NTF_SetInputLimits(float value, float min, float max);
extern void      NeoTFMaxspeedRestore(edict_t *pEntity, int flSpeed);
extern void      NeoTFKillThisPlayer(edict_t *pEntity, int iType);
extern void      NeoTFBioCannonInfect(edict_t *pEntity, edict_t *pOwner);
extern bool      NeoTFHasMgInfection(edict_t *pEntity);
extern void      NeoTFNoSpamTalkEntity(edict_t *pEntity, char *pszText);
                                                                    // 000ee9d0
extern bool      NTF_IsInfected(edict_t *pEntity);
extern int       NeoTFGetIFF(edict_t *pOne, edict_t *pTwo);         // 001127c0
// The number->vox-word half of UTIL_FvoxGetTime. Util-owned, still unported.
extern char     *UTIL_FvoxGetNumber(int iValue, bool bLeadingZero);
                                                                    // 0012d63c
extern void      NeoTFSuperTrail(edict_t *pEntity, int iRadius, bool bGlow,
                                 bool bWhite, bool bFollow);
extern void      NeoTFInvulnerableMarker(edict_t *pEntity, float flTime);
extern edict_t  *NeoTFFindEntityForward(edict_t *pEntity, float flRange);
extern bool      NTF_ClassLock(edict_t *pEntity);
extern void      UTIL_ClientSpeak(edict_t *pEntity, const char *pszSentence);
// Second parameter is int, not float: the shipped symbol is
// UTIL_SpeakSound__FRC6VectoriiPCc -- `i`, `i`, and g++ 2.x would have mangled
// a float as `f`. ntf_multigun.h and ntf_monsters.h had this right.
extern void      UTIL_SpeakSound(const Vector &vecOrigin, int iRange,
                                 int iPitch, const char *pszSentence);
extern void      UTIL_SpeakSoundPlayer(edict_t *pEntity, const char *pszSentence);
extern void      UTIL_EmitPlayerPainSound(edict_t *pEntity);

// Flat array of 5-pointer records, one per TFC class; element [5*n] is the
// class-change console command ("civilian", "scout", ...). Indexed as
// TFC_Classes[5 * classnumber] by NeoTF_AdminCommands.
extern const char *TFC_Classes[];

// szTFCWeapons @ 0014d3e0 -- 18 tf_weapon_* classnames, indexed 1..18 by
// neotf_give_weapon. szMP3List @ 0014d960 -- 27 { path, title } pairs, of
// which only the titles are used here; NTF_PlayHLmp3() (not yet in this tree)
// is the consumer of the paths. Both tables are DEFINED in ntf_admin.cpp for
// now; move them next to NTF_PlayHLmp3 / the weapon subsystem when those land.
extern char      *szTFCWeapons[18];
extern char      *szMP3List[54];
extern void      NeoTFReload(void);
extern void      m_DispatchUse(edict_t *pEntity, edict_t *pOther);
extern void      m_DispatchSpawn(edict_t *pEntity);
extern void      m_DispatchTouch(edict_t *pEntity, edict_t *pOther);
extern void      m_DispatchKeyValue(edict_t *pEntity, KeyValueData *pkvd);
                                                                    // 0011942c

// Per-entity tables owned by the core; the admin commands only read/write a
// couple of fields in each.
// EntInfo2 is declared in neotf.h as entinfo2_t[NTF_MAX_ENTS] -- the named
// struct supersedes the raw int-index form this header used to declare.
extern int  MapStart;           // mp_teamplay value captured at map start

// User message ids registered by NeoTFRegisterUserMessages().
extern int  ntfMsgIdConcuss;
extern int  ntfMsgIdDeathMsg;

#endif // NTF_ADMIN_H
