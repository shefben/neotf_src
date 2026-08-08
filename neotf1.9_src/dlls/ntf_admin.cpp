//=============================================================================
// ntf_admin.cpp -- NeoTF 1.9.0 admin / authorisation / messaging subsystem.
//
// Ported from the shipped NeoTF_i486.so (1.9.0, 16 Dec 2004, ELF32, not
// stripped). Every function carries the binary address it was recovered from.
// Where behaviour could only be taken from docs/ntf_admin_commands.txt rather
// than from the disassembly that is called out explicitly in a comment.
//
// 1.1 has no admin system at all (it arrived in 1.6), so none of this is a
// port-forward of existing source.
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

// The m_Dispatch* family below needs gpGamedllFuncs->dllapi_table.
//
// meta_api.h cannot be included here: it re-includes Metamod's own util.h,
// which redefines ENT/OFFSET/FIND_ENTITY_BY_* against the SDK's util.h that
// this TU already has (every one of them "already has a body").
//
// !!! DO NOT "TIDY" THIS INTO A NAMED STRUCT. !!!
//
// This is a mirror of the anonymous struct in metamod/meta_api.h, and it has
// to stay anonymous-with-this-exact-typedef-name. MSVC decorates a global of
// an unnamed-struct-with-typedef using the TYPEDEF name, so
//     ?gpGamedllFuncs@@3PAUgamedll_funcs_t@@A
// here matches the definition in meta_api.cpp. Giving the struct a tag, or
// renaming the typedef, silently produces a DIFFERENT decorated symbol: it
// still compiles, and it fails only at link time. The compile-only build
// cannot see it; scratchpad\linkcheck.bat is the only thing that can.
//
// If Metamod's meta_api.h ever gains a struct tag, copy it verbatim.
typedef struct {
	DLL_FUNCTIONS		*dllapi_table;
	NEW_DLL_FUNCTIONS	*newapi_table;
} gamedll_funcs_t;

extern bool mr_meta;						// meta_api.cpp
extern gamedll_funcs_t *gpGamedllFuncs;		// meta_api.cpp

// Defined in neotf.cpp, declared in ntf_monsters.h which this TU does not
// include; signature settled against FVectorEq__FRC6VectorT0 @ 0011439c.
extern bool FVectorEq(const Vector &a, const Vector &b);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>			// NeoTFTimeStamp

#ifdef _WIN32
#define ntf_stricmp _stricmp
#else
#define ntf_stricmp strcasecmp
#endif

authlist_t *ntf_authlist = NULL;
ntfmsg_t   *ntf_msglist  = NULL;

char NTF_PlayerIP[NTF_MAX_ENTS][64];
char NTF_MsgReplyTo[NTF_MAX_ENTS][64];
bool NTF_MsgReceived[NTF_MAX_ENTS];

int MapStart = 0;       // 0x602460 (.bss) mp_teamplay captured at map start
int ntf_sprBeam = 0;    // sprite model index for admin beams; set at precache

// TFC_Classes @0x14D7C0. In the binary this is a 5-field-per-class record
// { cmd, DisplayName, alias/model, health, armor }; the port's committed
// interface is a flat const char*[] read only at [5*classnumber], so the two
// trailing floats per group (health/armor) are dropped to NULL -- never read.
// [5*n] gives the 9 selectable classes: scout, sniper, soldier, demoman,
// medic, hwguy, pyro, spy, engineer.
const char *TFC_Classes[] = {
	"spectate", "SPECTATOR", "models/player/scout/scout.mdl", NULL, NULL,	//  0 observer
	"scout",    "Scout",    "scout",     NULL, NULL,	//  5
	"sniper",   "Sniper",   "sniper",    NULL, NULL,	// 10
	"soldier",  "Soldier",  "soldier",   NULL, NULL,	// 15
	"demoman",  "Demoman",  "demo",      NULL, NULL,	// 20
	"medic",    "Medic",    "medic",     NULL, NULL,	// 25
	"hwguy",    "Hwguy",    "hvyweapon", NULL, NULL,	// 30
	"pyro",     "Pyro",     "pyro",      NULL, NULL,	// 35
	"spy",      "Spy",      "spy",       NULL, NULL,	// 40
	"engineer", "Engineer", "engineer",  NULL, NULL,	// 45
	"randompc", "RandomPC", "models/player/scout/scout.mdl", NULL, NULL,	// 50 (not selectable via [5*1..9])
	"civilian", "Civilian", "civilian",  NULL, NULL,	// 55
};

// The binary tests the issued command word with a small inlined helper; every
// call site is FStrEq(Cmd_Argv(0), x). Named ComW in the Hex-Rays output.
static bool ComW(const char *pszCmd)
{
	return FStrEq(Cmd_Argv(0), pszCmd) ? true : false;
}


//=============================================================================
//  AUTH SYSTEM
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFReadAuthList @ 00088c50
//
// Rebuilds ntf_authlist from ntf_users.ini. One "id:auth" entry per line; the
// id half may be a STEAM id, a WON id or an IP address. Lines opening with
// '#', '/', LF or CR are skipped. The id half is capped at 80 characters
// (the scan aborts at column 80 or at the first CR/LF). The auth half must be
// entirely numeric or the line is rejected with an error to the log.
//
// The path is spelt out at all three uses rather than taken from NTF_AUTHFILE,
// for the same reason as NeoTFWriteMsg below: the binary carries the literal in
// this function's own .rodata references (00088ca2 fopen, 00088cb8 the "unable
// to open" log, 00088f20 the "read N entries" log).
//-----------------------------------------------------------------------------
void NeoTFReadAuthList(void)
{
	authlist_t	*current;
	authlist_t	*newp;
	FILE		*fp;
	char		authentry[256];
	char		*p, *colon, *v;
	int			count, len;
	bool		bValid;

	// Free the old list
	current = ntf_authlist;
	while(current)
	{
		newp = current->next;
		free(current);
		current = newp;
	}
	ntf_authlist = NULL;

	fp = fopen("tfc/addons/NeoTF/ntf_users.ini", "r");
	if(!fp)
	{
		UTIL_LogPrintf("[NEOTF] Unable to open %s.  No authentication will be performed.\n",
		               "tfc/addons/NeoTF/ntf_users.ini");
		return;
	}

	count = 0;
	current = NULL;

	while(fgets(authentry, sizeof(authentry), fp))
	{
		if(authentry[0] == '#' || authentry[0] == '\n' || authentry[0] == '/' || authentry[0] == '\r')
			continue;

		len = 0;
		p = authentry;
		colon = NULL;
		bValid = true;

		while(*p)
		{
			p++;
			len++;
			if(*p == '\n' || *p == '\r')
				len = 80;
			if(len == 80)
				break;
			if(*p == ':')
				colon = p;
		}

		if(!colon)
			continue;

		*colon = 0;
		v = colon + 1;

		for(p = v; *p; p++)
		{
			if((*p < '0' || *p > '9') && *p != '\r' && *p != '\n')
			{
				UTIL_LogPrintf("[NEOTF] ERROR: ID '%s' has non-numeric auth level: %s\n", authentry, v);
				bValid = false;
				break;
			}
		}

		if(!bValid)
			continue;

		newp = (authlist_t *)malloc(sizeof(authlist_t));
		if(!newp)
		{
			UTIL_LogPrintf("[NEOTF] Failed to allocate memory for authlist!\n");
			break;
		}

		strcpy(newp->id, authentry);
		newp->auth = strtol(v, NULL, 10);
		newp->next = NULL;

		if(ntf_authlist)
			current->next = newp;
		else
			ntf_authlist = newp;

		current = newp;
		count++;
	}

	fclose(fp);

	if(Features & FEAT_DEVMODE)
	{
		bool bHeader = false;
		for(current = ntf_authlist; current; current = current->next)
		{
			if(!bHeader)
			{
				UTIL_LogPrintf("[NEOTF] % 16s || % 8s\n", "AuthID/IP", "Auth");
				UTIL_LogPrintf("[NEOTF] ----------------------------\n");
				bHeader = true;
			}
			UTIL_LogPrintf("[NEOTF] % 16s || % 8d\n", current->id, current->auth);
		}
	}

	UTIL_LogPrintf("[NEOTF] Read %d entries from %s\n", count, "tfc/addons/NeoTF/ntf_users.ini");
}

//-----------------------------------------------------------------------------
// NeoTFIsAuthorized @ 00088f40
//
// Returns true only when EVERY bit of iRequired is present in the user's auth
// (or in the ntf_auth_default cvar). The user is matched on their auth id
// first, then on their stored IP. A NULL pEntity is the console administrator
// and is matched on neither -- it falls straight through to auth_default.
//-----------------------------------------------------------------------------
bool NeoTFIsAuthorized(edict_t *pEntity, int iRequired)
{
	authlist_t	*current;
	const char	*pszAuthID;
	int			iDefault;
	int			iAuthed;
	int			index;

	iDefault = (int)CVAR_GET_FLOAT("ntf_auth_default");
	pszAuthID = NTF_GetPlayerAuthID(pEntity);
	index = ENTINDEX(pEntity);
	iAuthed = 0;

	// NOTE: the auth trace is gated on ntf_feature_devmode > 1, not merely on
	// FEAT_DEVMODE. That matches ntf_users.ini's advice to "set
	// ntf_feature_devmode 2 ... and review your log files after reproducing
	// authorization failures".
	if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
	{
		UTIL_LogPrintf("[NEOTF] AUTH Checking auth on \"%s<%d><%s><%s>\" (IP \"%s\")\n",
			STRING(pEntity->v.netname), GETPLAYERUSERID(pEntity), pszAuthID,
			NeoTFGetTeamName(pEntity->v.team), NTF_PlayerIP[index]);
	}

	for(current = ntf_authlist; current; current = current->next)
	{
		if(strcmp(pszAuthID, current->id) && strcmp(NTF_PlayerIP[index], current->id))
			continue;

		iAuthed = iRequired & (current->auth | iDefault);

		if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
		{
			UTIL_LogPrintf("[NEOTF] AUTH User's auth level is %d\n", current->auth);
			UTIL_LogPrintf("[NEOTF] AUTH This command requires auth level of %d.  Authed flag is %d\n", iRequired, iAuthed);
		}
		break;
	}

	if(!iAuthed)
	{
		iAuthed = iDefault & iRequired;

		if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
		{
			UTIL_LogPrintf("[NEOTF] AUTH User has no auth level (or not authorized for this command)\n");
			UTIL_LogPrintf("[NEOTF] AUTH This command requires auth level of %d.  Authed flag is %d after applying auth_default.\n", iRequired, iAuthed);
		}

		if(!iAuthed && !FNullEnt(pEntity))
			ClientPrint(&pEntity->v, HUD_PRINTTALK, "> [NEOTF] You aren't authorized for this command.\n");
	}

	return (iAuthed == iRequired);
}


//=============================================================================
//  SUPPORT HELPERS
//=============================================================================

//-----------------------------------------------------------------------------
// NTF_IsBadExecCmd @ 00114318
//
// The forbidden list for the neotf_exec* / ntfsv_exec* families.
//-----------------------------------------------------------------------------
bool NTF_IsBadExecCmd(char *pszCmd){
	return UTIL_IsSubstring(pszCmd, "unbind", 1)
		|| UTIL_IsSubstring(pszCmd, "unbindall", 1)
		|| UTIL_IsSubstring(pszCmd, "cl_timeout", 1)
		|| UTIL_IsSubstring(pszCmd, "record", 1);
}

//-----------------------------------------------------------------------------
// NeoTFExecClientCommand @ 00113188
//
// Never issues a client command to a bot -- doing so wedges most bot DLLs.
//-----------------------------------------------------------------------------
void NeoTFExecClientCommand(edict_t *pEntity, char *pszCmd){
	char tString[256];

	if(!NeoTFIsPlayerBot(pEntity))
	{
		CLIENT_COMMAND(pEntity, "%s", pszCmd);
		return;
	}

	if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
	{
		sprintf(tString, "[NEOTF] Refusing to execute '%s' on '%s': client is a bot.\n",
			pszCmd, STRING(pEntity->v.netname));
		UTIL_LogPrintf(tString);
	}
}

//-----------------------------------------------------------------------------
// NeoTFLogCommand @ 000b1110
//-----------------------------------------------------------------------------
void NeoTFLogCommand(edict_t *pEntity, char *pszCmd){
	UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"%s\"\n",
		STRING(pEntity->v.netname),
		GETPLAYERUSERID(pEntity),
		NTF_GetPlayerAuthID(pEntity),
		NeoTFGetTeamName(pEntity->v.team),
		pszCmd);
}

//-----------------------------------------------------------------------------
// NeoTFLogTriggerCommand @ 000b1178  (NeoTFLogTriggerCommand__FP7edict_sPcT0)
//
// Three arms, selected at 000b11a5 and 000b1202:
//   ENTINDEX(pEntity) == ENTINDEX(pTarget)  -> "World triggered ... against"
//   pTarget == NULL                         -> plain "<player> triggered"
//   otherwise                               -> "<player> triggered ... against"
// The index compare (not a pointer compare) is what the binary does, and every
// self-directed call site -- NeoTFLogTriggerCommand(pEntity, "...", pEntity) --
// therefore lands on the World arm. The third format really does carry a space
// before its trailing \n (rodata 0013abc0); the other two do not.
// This is not a wrapper around NeoTFLogCommand: 1.9 inlines all three prints.
//-----------------------------------------------------------------------------
void NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCmd, edict_t *pTarget){
	if(ENTINDEX(pEntity) == ENTINDEX(pTarget))
	{
		// 000b11f6
		UTIL_LogPrintf("World triggered \"%s\" against \"%s<%d><%s><%s>\"\n",
			pszCmd,
			STRING(pEntity->v.netname),
			GETPLAYERUSERID(pEntity),
			NTF_GetPlayerAuthID(pEntity),
			NeoTFGetTeamName(pEntity->v.team));
		return;
	}

	if(pTarget == NULL)
	{
		// 000b1254
		UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"%s\"\n",
			STRING(pEntity->v.netname),
			GETPLAYERUSERID(pEntity),
			NTF_GetPlayerAuthID(pEntity),
			NeoTFGetTeamName(pEntity->v.team),
			pszCmd);
		return;
	}

	// 000b12f1
	UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"%s\" against \"%s<%d><%s><%s>\" \n",
		STRING(pEntity->v.netname),
		GETPLAYERUSERID(pEntity),
		NTF_GetPlayerAuthID(pEntity),
		NeoTFGetTeamName(pEntity->v.team),
		pszCmd,
		STRING(pTarget->v.netname),
		GETPLAYERUSERID(pTarget),
		NTF_GetPlayerAuthID(pTarget),
		NeoTFGetTeamName(pTarget->v.team));
}

//-----------------------------------------------------------------------------
// NTF_ServerLogCommand @ 000b21a4  (NTF_ServerLogCommand__FP7edict_sPc)
//
// Two arms, selected by the plain NULL test at 000b21b2 (not FNullEnt):
//   no target entity -> "Server triggered \"%s\" \n"  (the trailing space
//                       before the newline is in rodata at 0013ae1c)
//   target           -> "Server triggered \"%s\" against \"%s<%d><%s><%s>\"\n"
// The target arm is gated on UTIL_IsValidEntity (000b21ca) and prints inline;
// it does not delegate to NeoTFLogCommand.
//-----------------------------------------------------------------------------
void NTF_ServerLogCommand(edict_t *pEntity, char *pszCmd){
	if(pEntity == NULL)
	{
		// 000b21bf
		UTIL_LogPrintf("Server triggered \"%s\" \n", pszCmd);
		return;
	}

	if(!UTIL_IsValidEntity(pEntity))
		return;

	// 000b2220
	UTIL_LogPrintf("Server triggered \"%s\" against \"%s<%d><%s><%s>\"\n",
		pszCmd,
		STRING(pEntity->v.netname),
		GETPLAYERUSERID(pEntity),
		NTF_GetPlayerAuthID(pEntity),
		NeoTFGetTeamName(pEntity->v.team));
}

//-----------------------------------------------------------------------------
// NTF_FKillByNetname @ 00116e60
//
// These entity types are all spawned as item_tfgoal / info_tfgoal and are
// therefore identified by netname rather than by classname.
//-----------------------------------------------------------------------------
bool NTF_FKillByNetname(const char *pszName)
{
	return !strcmp(pszName, "ntf_ammopack")
		|| !strcmp(pszName, "ntf_teleport_pair")
		|| !strcmp(pszName, "ntf_item_weaponbox")
		|| !strcmp(pszName, "ntf_speedball")
		|| !strcmp(pszName, "ntf_tanklaser")
		|| !strcmp(pszName, "ntf_tank")
		|| !strcmp(pszName, "Biosuit")
		|| !strcmp(pszName, "ntf_item_quad")
		|| !strcmp(pszName, "ntf_item_invis")
		|| !strcmp(pszName, "ntf_item_invul")
		|| !strcmp(pszName, "ntf_item_antidote")
		|| !strcmp(pszName, "ntf_item_airtank");
}

//-----------------------------------------------------------------------------
// Shared tail of NTF_RemoveEnt / NTF_RemoveEntByOwner. Both functions contain
// a byte-for-byte identical copy of this block in the binary.
//
// Marks one NeoTF-owned entity for death, dragging its support entities with
// it:
//   * anything flagged neo-class 12 is killed by nextthink instead of
//     FL_KILLME (it needs its own Think to tear itself down)
//   * info_teleport_destination also kills everything targeting it
//   * xen_tree also kills the matching xen_ttrigger
//   * a speedball being carried kills its carrier (and restores maxspeed first)
//-----------------------------------------------------------------------------
static void NTF_RemoveOneEnt(edict_t *pEnt, int *piCount, bool *pbSupport)
{
	edict_t	*pTemp;
	edict_t	*pOwner;
	float	flMaxSpeed;

	if(!FNeoFlagged(pEnt, 1))
		return;

	if(FNeoFlagged(pEnt, 12))
	{
		pEnt->v.health = -1;
		pEnt->v.nextthink = gpGlobals->time;
		(*piCount)++;
		return;
	}

	if(FStrEq(STRING(pEnt->v.classname), "info_teleport_destination"))
	{
		pTemp = NULL;
		while((pTemp = UTIL_FindEntityByString2(pTemp, "target", STRING(pEnt->v.targetname))) != NULL)
		{
			if(FNullEnt(pTemp))
				break;
			pTemp->v.flags |= FL_KILLME;
			*pbSupport = true;
			(*piCount)++;
		}
	}
	else if(FStrEq(STRING(pEnt->v.classname), "xen_tree"))
	{
		pTemp = NULL;
		while((pTemp = UTIL_FindEntityByString2(pTemp, "classname", "xen_ttrigger")) != NULL)
		{
			if(FNullEnt(pTemp))
				break;
			if(pTemp->v.enemy == pEnt)
			{
				pTemp->v.flags |= FL_KILLME;
				*pbSupport = true;
				(*piCount)++;
			}
		}
	}
	else if(FStrEq(STRING(pEnt->v.classname), "item_tfgoal")
		 && FStrEq(STRING(pEnt->v.netname), "ntf_speedball"))
	{
		pOwner = pEnt->v.owner;
		if(pOwner && !FNullEnt(pOwner) && NeoTFIsPlayer(pOwner))
		{
			flMaxSpeed = CVAR_GET_FLOAT("sv_maxspeed");
			NTF_SetInputLimits(flMaxSpeed, 400, 500);
			NeoTFMaxspeedRestore(pOwner, flMaxSpeed);
			ClientKill(pOwner);
		}
	}

	pEnt->v.flags |= FL_KILLME;
	(*piCount)++;
}

//-----------------------------------------------------------------------------
// NTF_RemoveEnt @ 000b1874
//
// The "killall" half of every removal command, and the whole of
// ntfsv_removeent. pEntity is NULL when the HLDS console issued it. Only
// entities NeoTF itself created (neo flag 1) are ever touched.
//-----------------------------------------------------------------------------
int NTF_RemoveEnt(edict_t *pEntity, char *pszName, char *pszCmd){
	CBaseEntity	*pCEntity;
	const char	*pszKey;
	char		tString[600];
	char		tName[512];
	int			iCount;
	bool		bSupport;

	if(pEntity)
	{
		if(FStrEq(pszCmd, ""))
			NeoTFLogCommand(pEntity, "neotf_removeent");
		else
			NeoTFLogCommand(pEntity, pszCmd);
	}
	else
	{
		NTF_ServerLogCommand(NULL, "ntfsv_removeent");
	}

	iCount = 0;
	bSupport = false;

	strncpy(tName, pszName, 511);
	tName[511] = 0;

	sprintf(tString, "Removing (neotf-only) %s from map...\n", tName);
	UTIL_LogPrintf(tString);
	if(pEntity)
		NeoTFTalkEntity(pEntity, tString);

	pszKey = NTF_FKillByNetname(pszName) ? "netname" : "classname";

	pCEntity = NULL;
	while((pCEntity = UTIL_FindEntityByString(pCEntity, pszKey, tName)) != NULL)
	{
		NTF_RemoveOneEnt(ENT(pCEntity->pev), &iCount, &bSupport);
	}

	tString[0] = 0;
	if(bSupport)
		sprintf(tString, "Removed (neotf-only) %d (target + support) entities from map\n", iCount);
	else
		sprintf(tString, "Removed (neotf-only) %d entities from map\n", iCount);

	UTIL_LogPrintf(tString);
	if(pEntity)
		NeoTFTalkEntity(pEntity, tString);

	return iCount;
}

//-----------------------------------------------------------------------------
// NTF_RemoveEntByOwner @ 000b1ce4
//
// The "kill" half of every removal command: only entities this admin spawned.
// iMode selects which pev pointer identifies the spawner -- see the
// REMOVE_BY_* constants in ntf_admin.h.
//-----------------------------------------------------------------------------
int NTF_RemoveEntByOwner(edict_t *pEntity, char *pszName, char *pszCmd, int iMode){
	CBaseEntity	*pCEntity;
	edict_t		*pEnt;
	const char	*pszKey;
	char		tString[600];
	char		tName[512];
	int			iCount;
	bool		bSupport;
	bool		bMatch;

	if(!FStrEq(pszCmd, ""))
		NeoTFLogCommand(pEntity, pszCmd);

	iCount = 0;
	bSupport = false;

	strncpy(tName, pszName, 511);
	tName[511] = 0;

	sprintf(tString, "Removing (neotf-only) %s (spawned by %s) from map...\n",
		tName, STRING(pEntity->v.netname));
	UTIL_LogPrintf(tString);
	NeoTFTalkEntity(pEntity, tString);

	pszKey = NTF_FKillByNetname(pszName) ? "netname" : "classname";

	pCEntity = NULL;
	while((pCEntity = UTIL_FindEntityByString(pCEntity, pszKey, tName)) != NULL)
	{
		pEnt = ENT(pCEntity->pev);
		bMatch = false;

		switch(iMode)
		{
			case REMOVE_BY_OWNER:
				bMatch = (pCEntity->pev->owner == pEntity);
				break;
			case REMOVE_BY_EUSER1:
				bMatch = (pCEntity->pev->euser1 == pEntity);
				break;
			case REMOVE_BY_EUSER2:
				bMatch = (pCEntity->pev->euser2 == pEntity);
				break;
			case REMOVE_BY_EUSER3:
				bMatch = (pCEntity->pev->euser3 == pEntity);
				break;
			case REMOVE_BY_EUSER4:
				bMatch = (pCEntity->pev->euser4 == pEntity);
				break;
			case REMOVE_BY_OWNER_EUSER1:
				bMatch = (pCEntity->pev->owner == pEntity) || (pCEntity->pev->euser1 == pEntity);
				break;
			default:
				break;
		}

		if(bMatch)
			NTF_RemoveOneEnt(pEnt, &iCount, &bSupport);
	}

	tString[0] = 0;
	if(bSupport)
		sprintf(tString, "Removed (neotf-only) %d (target + support) player-owned entities from map\n", iCount);
	else
		sprintf(tString, "Removed (neotf-only) %d player-owned entities from map\n", iCount);

	UTIL_LogPrintf(tString);
	NeoTFTalkEntity(pEntity, tString);

	return iCount;
}

//-----------------------------------------------------------------------------
// GetPlayerIndex @ 000b0f24
//
// Accepts either a userid or a (case-insensitive, exact) netname.
//-----------------------------------------------------------------------------
int GetPlayerIndex(const char *pszName)
{
	edict_t	*pPlayer;
	int		iUserID;
	int		i;

	iUserID = 0;
	if(strtol(pszName, NULL, 10))
		iUserID = strtol(pszName, NULL, 10);

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(!pPlayer)
			continue;

		if((iUserID && GETPLAYERUSERID(pPlayer) == iUserID)
			|| !ntf_stricmp(STRING(pPlayer->v.netname), pszName))
			return i;
	}

	return 0;
}

//-----------------------------------------------------------------------------
// FindPlayerByName @ 000b10d0
//-----------------------------------------------------------------------------
edict_t *FindPlayerByName(const char *pszName)
{
	int index = GetPlayerIndex(pszName);

	if(index <= 0 || index > gpGlobals->maxClients)
		return NULL;

	return INDEXENT(index);
}

//-----------------------------------------------------------------------------
// NTF_GetDevIndex @ 00113a90
//
// Returns the row in the NeoTF dev-team table matching this auth id, or -1.
// The table is a 4-entry array of {authid, name, position} triples (the
// binary walks off_14D924 in strides of 3 pointers for indices 0..3).
//
// The binary's table is the OBJECT symbol szSteamDev_Team @ 0014d920, size 48
// == 4 rows of {name, authid, position} char*. It is split into three parallel
// arrays here; the row order and the contents are verbatim from .rodata. (The
// six-row WONID table szDev_Team @ 0014d8c0 is only reachable from the 1.6-era
// neotf_checkdev command, which 1.9.0 no longer registers.)
//-----------------------------------------------------------------------------
#define NTF_DEV_TEAM_SIZE 4

const char *szNTFDevTeamID[NTF_DEV_TEAM_SIZE] =
{
	"STEAM_0:0:121291", "STEAM_0:1:100830", "STEAM_0:1:852390", "STEAM_0:0:4303594"
};
const char *szNTFDevTeamName[NTF_DEV_TEAM_SIZE] =
{
	"[NeoTF|DEV]TFCNMuskrat ", "[NeoTF|DEV]SpannerSpammer-[AoE]-",
	"[NeoTF|DEV]Tman", "[NeoTF|DEV]Maelstrom"
};
const char *szNTFDevTeamPos[NTF_DEV_TEAM_SIZE] =
{
	"Help System Designer / FAQ Author", "Senior Game Designer / Coder",
	"Game Designer / Coder", "Senior Game Designer / Coder"
};

int NTF_GetDevIndex(const char *pszAuthID)
{
	int i;

	for(i = 0; i < NTF_DEV_TEAM_SIZE; i++)
	{
		if(!strcmp(pszAuthID, szNTFDevTeamID[i]))
			return i;
	}

	return -1;
}

//-----------------------------------------------------------------------------
// NeoTFIsValidNeoCvar @ 00087278
//
// Whitelist for the neotf_cvar admin tool. bAllowRestricted is true for the
// query path and false for the set path; the ten cvars at the bottom of the
// list may be read but never written by an admin without rcon.
//-----------------------------------------------------------------------------
static const char *szNeoCvars[] =
{
	"ntf_logengmsg", "ntf_feature_spychat", "ntf_feature_radar",
	"ntf_feature_glyphs", "ntf_feature_flashgren", "ntf_feature_noplayerscores",
	"ntf_feature_sgcamera", "ntf_feature_laserrocket", "ntf_feature_aquaspy",
	"ntf_feature_antimissile", "ntf_feature_devmode", "ntf_feature_multigun",
	"ntf_feature_flamegun", "ntf_feature_teslacoil", "ntf_feature_location",
	"ntf_feature_meddisp", "ntf_feature_airstrike", "ntf_feature_grenlaunch",
	"ntf_feature_rocklaunch", "ntf_feature_lrlaunch", "ntf_feature_share_spy",
	"ntf_feature_share_hwguy", "ntf_feature_funkytrails", "ntf_feature_exclusive",
	"ntf_feature_custommodels", "ntf_flashgren_hurt_team", "ntf_feature_landmine",
	"ntf_feature_antigren", "ntf_feature_crowbarmg", "ntf_feature_undisguise",
	"ntf_feature_sensormines", "ntf_feature_jetpack", "ntf_max_remotes",
	"ntf_max_multiguns", "ntf_max_antimissile", "ntf_max_landmines",
	"ntf_max_sensormines", "ntf_airstrike_interval", "ntf_mg_armor",
	"ntf_landmine_armor", "ntf_cage_armor", "ntf_antigren_armor",
	"ntf_antimissile_armor", "ntf_sensormine_armor", "ntf_jetpack_armor",
	"ntf_flashgren_ammo", "ntf_ag_destroys_ng", "ntf_ag_destroys_missile",
	"ntf_ag_destroys_misc", "ntf_old_remotes", "ntf_apache_ammo",
	"ntf_feature_tripmine", "ntf_max_tripmines", "ntf_tripmine_armor",
	"ntf_capture_mg", "ntf_feature_admin", "ntf_max_cages", "ntf_cage_recage",
	"ntf_cage_torture1", "ntf_cage_torture2", "ntf_cage_torture3",
	"ntf_cage_cmdkill", "ntf_feature_teledisk", "ntf_disk_malfunction",
	"ntf_disk_telefrag", "ntf_disk_charges", "ntf_feature_statusbar",
	"ntf_feature_freezethrower", "ntf_max_cryogen", "ntf_feature_shadowring",
	"ntf_shadowring_time", "ntf_shadowring_noflag", "ntf_feature_bouncepad",
	"ntf_bouncepad_armor", "ntf_usebounce_armor", "ntf_feature_displacer",
	"ntf_feature_biocannon", "ntf_feature_samlauncher", "ntf_samlauncher_armor",
	"ntf_feature_hoverboard", "ntf_hoverboard_speed", "ntf_hoverboard_armordrain",
	"ntf_hoverboard_armor", "ntf_feature_mortar", "ntf_mortar_interval",
	"ntf_mortar_armor", "ntf_llamasounds", "ntf_disabled",
	"ntf_feature_hudtarget", "ntf_feature_snarks", "ntf_snark_armor",
	"ntf_max_snarks", "ntf_feature_saberdisc", "ntf_saberdisc_charge",
	"ntf_saberdisc_range", "ntf_feature_beamladder", "ntf_beamladder_armor",
	"ntf_feature_voxtime", "ntf_vox_interval", "ntf_feature_airpod",
	"ntf_airpod_armor", "ntf_feature_flare", "ntf_feature_hlmp3",
	"ntf_feature_powerup", "ntf_feature_tentacle", "ntf_feature_barnacle",
	"ntf_feature_mapweapon", "ntf_feature_mappowerup", "ntf_feature_xentree",
	NULL
};

// Query-only: an admin may read these but only rcon may write them.
static const char *szNeoCvarsReadOnly[] =
{
	"ntf_auth_default", "ntf_helptype", "ntf_feature_togglemenu",
	"ntf_feature_admintools", "ntf_beamladder_autodisable", "ntf_nailgren_fix",
	"ntf_hudtextpro_fix", "ntf_feature_loadconfig", "ntf_hudhelp_interval",
	"ntf_version",
	NULL
};

bool NeoTFIsValidNeoCvar(char *pszCvar, bool bAllowRestricted){
	int i;

	for(i = 0; szNeoCvars[i]; i++)
	{
		if(!strcmp(pszCvar, szNeoCvars[i]))
			return true;
	}

	if(bAllowRestricted)
	{
		for(i = 0; szNeoCvarsReadOnly[i]; i++)
		{
			if(!strcmp(pszCvar, szNeoCvarsReadOnly[i]))
				return true;
		}
	}

	return false;
}


//=============================================================================
//  SHARED ENTITY / ENGINE UTILITIES
//
//  Most of these live in the util.cpp half of the binary, not in the admin
//  code, but nothing in this tree defines them yet and the admin +
//  ntfsv_create command surface cannot link without them. Move them to
//  util.cpp when that file is brought up to 1.9.
//
//  NeoTFShowMenu / NeoTFClearMenu / NeoTFTogglemenu are NOT in that category:
//  they are the whole of the menu subsystem and this module owns them.
//=============================================================================

//=============================================================================
//  THE m_Dispatch* FAMILY
//
//  001190cc / 001191ec / 001192ac / 0011936c / 0011942c.
//
//  NeoTF runs either as a Metamod plugin or as the game DLL itself, and every
//  place in the mod that has to fire an entity entry point goes through one of
//  these five shims rather than calling the entry point directly:
//
//    standalone (mr_meta == false)  -> our own Dispatch*() in dll.cpp, which
//                                      already chains to other_gFunctionTable
//    under Metamod (mr_meta == true) -> NeoTFDispatch*() first, and only if
//                                      that returns 0 ("not handled") chain
//                                      to the real game DLL through
//                                      gpGamedllFuncs->dllapi_table
//
//  The dllapi_table slot each one uses is fixed by the DLL_FUNCTIONS layout
//  and matches the binary exactly: +4 pfnSpawn, +12 pfnUse, +16 pfnTouch,
//  +20 pfnBlocked, +24 pfnKeyValue.
//
//  Return types are not mangled. m_DispatchSpawn's binary form really does
//  carry an int back (both of its callees return int), but the other four
//  chain to void functions so their eax is leftover, and no call site in the
//  mod reads any of the five. All four headers that declare them -- this one,
//  ntf_monsters.h, ntf_multigun.h, ntf_specials.h -- say void, so void is what
//  they are here; changing that would mean touching four headers for a value
//  nothing consumes.
//
//  These belong in dll.cpp next to the Dispatch*() they wrap. They are here
//  because dll.cpp is not in this agent's scope and nothing else defines them.
//=============================================================================
void m_DispatchSpawn(edict_t *pEntity)
{
	if(!mr_meta)
	{
		DispatchSpawn(pEntity);
		return;
	}

	if(!NeoTFDispatchSpawn(pEntity))
		(*gpGamedllFuncs->dllapi_table->pfnSpawn)(pEntity);
}

void m_DispatchUse(edict_t *pEntity, edict_t *pOther)
{
	if(!mr_meta)
	{
		DispatchUse(pEntity, pOther);
		return;
	}

	if(!NeoTFDispatchUse(pEntity, pOther))
		(*gpGamedllFuncs->dllapi_table->pfnUse)(pEntity, pOther);
}

void m_DispatchTouch(edict_t *pEntity, edict_t *pOther)
{
	if(!mr_meta)
	{
		DispatchTouch(pEntity, pOther);
		return;
	}

	if(!NeoTFDispatchTouch(pEntity, pOther))
		(*gpGamedllFuncs->dllapi_table->pfnTouch)(pEntity, pOther);
}

void m_DispatchBlocked(edict_t *pEntity, edict_t *pOther)
{
	if(!mr_meta)
	{
		DispatchBlocked(pEntity, pOther);
		return;
	}

	if(!NeoTFDispatchBlocked(pEntity, pOther))
		(*gpGamedllFuncs->dllapi_table->pfnBlocked)(pEntity, pOther);
}

void m_DispatchKeyValue(edict_t *pEntity, KeyValueData *pkvd)
{
	if(!mr_meta)
	{
		DispatchKeyValue(pEntity, pkvd);
		return;
	}

	if(!NeoTFDispatchKeyValue(pEntity, pkvd))
		(*gpGamedllFuncs->dllapi_table->pfnKeyValue)(pEntity, pkvd);
}


//-----------------------------------------------------------------------------
// UTIL_FloorZ @ 0012dd10
//
// Traces 4096 units straight down and returns the z the trace landed on. If
// nothing was hit the far end of the trace is returned, i.e. origin.z - 4096.
//-----------------------------------------------------------------------------
float UTIL_FloorZ(const Vector &vecOrigin)
{
	TraceResult	tr;
	Vector		vecEnd;

	vecEnd.x = vecOrigin.x;
	vecEnd.y = vecOrigin.y;
	vecEnd.z = vecOrigin.z - 4096;

	UTIL_TraceLine(vecOrigin, vecEnd, ignore_monsters, NULL, &tr);

	if(tr.flFraction != 1.0)
		return tr.vecEndPos.z;
	return vecEnd.z;
}

//-----------------------------------------------------------------------------
// UTIL_VecToString @ 00114dc0
//
// Formats a vector the way the engine's keyvalue parser wants it. Returns a
// pointer to a static buffer, so two live results cannot coexist -- every
// call site in the binary hands the result straight to NeoTFSetEntKeyValue.
//-----------------------------------------------------------------------------
char *UTIL_VecToString(const Vector &vecIn)
{
	static char	tString[128];

	tString[0] = 0;
	_snprintf(tString, 0x7F, "%d %d %d", (int)vecIn.x, (int)vecIn.y, (int)vecIn.z);
	tString[127] = 0;
	return tString;
}

//-----------------------------------------------------------------------------
// UTIL_GetEntityCount @ 0012c280
//
// Counts live entities of one classname. The walk stops early (rather than
// skipping) on the first entity whose pev has no containing edict.
//-----------------------------------------------------------------------------
int UTIL_GetEntityCount(char *pszClassname)
{
	CBaseEntity	*pEnt;
	char		tString[256];
	int			iCount;

	iCount = 0;
	pEnt = NULL;
	while((pEnt = UTIL_FindEntityByClassname(pEnt, pszClassname)) != NULL)
	{
		if(FNullEnt(pEnt->pev))
			break;
		iCount++;
	}

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "In UTIL_GetEntityCount( \"%s\" ), returning %d.\n", pszClassname, iCount);
		UTIL_LogPrintf(tString);
	}

	return iCount;
}

//-----------------------------------------------------------------------------
// UTIL_GetEntityCtByOwner @ 0012c19c
//
// As above, but only counts the ones owned by pOwner. iMode selects which
// entvars_t field carries the ownership -- the same REMOVE_BY_* encoding
// NTF_RemoveEntByOwner uses.
//-----------------------------------------------------------------------------
int UTIL_GetEntityCtByOwner(edict_t *pOwner, int iMode, char *pszClassname)
{
	CBaseEntity	*pEnt;
	int			iCount;

	iCount = 0;
	pEnt = NULL;
	while((pEnt = UTIL_FindEntityByClassname(pEnt, pszClassname)) != NULL)
	{
		if(FNullEnt(pEnt->pev))
			return iCount;

		switch(iMode)
		{
		case REMOVE_BY_OWNER:
			if(pEnt->pev->owner == pOwner) iCount++;
			break;
		case REMOVE_BY_EUSER1:
			if(pEnt->pev->euser1 == pOwner) iCount++;
			break;
		case REMOVE_BY_EUSER2:
			if(pEnt->pev->euser2 == pOwner) iCount++;
			break;
		case REMOVE_BY_EUSER3:
			if(pEnt->pev->euser3 == pOwner) iCount++;
			break;
		case REMOVE_BY_EUSER4:
			if(pEnt->pev->euser4 == pOwner) iCount++;
			break;
		case REMOVE_BY_OWNER_EUSER1:
			if(pEnt->pev->owner == pOwner || pEnt->pev->euser1 == pOwner) iCount++;
			break;
		default:
			break;
		}
	}

	return iCount;
}

//-----------------------------------------------------------------------------
// UTIL_GetEntityByOwner @ 0012c048
//
// Same iMode encoding as UTIL_GetEntityCtByOwner, but returns the first hit.
// NOTE the walk here does NOT stop on a pev with no containing edict the way
// the counting twin does -- it just keeps going.
//-----------------------------------------------------------------------------
edict_t *UTIL_GetEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname)
{
	CBaseEntity	*pEnt;

	pEnt = NULL;
	while((pEnt = UTIL_FindEntityByClassname(pEnt, pszClassname)) != NULL)
	{
		switch(iMode)
		{
		case REMOVE_BY_OWNER:
			if(pEnt->pev->owner == pOwner) return ENT(pEnt->pev);
			break;
		case REMOVE_BY_EUSER1:
			if(pEnt->pev->euser1 == pOwner) return ENT(pEnt->pev);
			break;
		case REMOVE_BY_EUSER2:
			if(pEnt->pev->euser2 == pOwner) return ENT(pEnt->pev);
			break;
		case REMOVE_BY_EUSER3:
			if(pEnt->pev->euser3 == pOwner) return ENT(pEnt->pev);
			break;
		case REMOVE_BY_EUSER4:
			if(pEnt->pev->euser4 == pOwner) return ENT(pEnt->pev);
			break;
		case REMOVE_BY_OWNER_EUSER1:
			if(pEnt->pev->owner == pOwner || pEnt->pev->euser1 == pOwner)
				return ENT(pEnt->pev);
			break;
		default:
			break;
		}
	}

	return NULL;
}

//-----------------------------------------------------------------------------
// UTIL_FindEntityByOwner @ 0012c01c
//-----------------------------------------------------------------------------
bool UTIL_FindEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname)
{
	return UTIL_GetEntityByOwner(pOwner, iMode, pszClassname) != NULL;
}

//-----------------------------------------------------------------------------
// UTIL_KillEntityByOwner @ 0012c0fc
//
// Kills EVERY match, not just the first. It does not set FL_KILLME -- it
// drops pev->health to -1 and leaves the entity's own think/damage code to
// tear it down, which is what NTF_RemoveOneEnt's neo-class-12 arm also does.
//
// NOTE the `default:` arm returns instead of breaking, so an out-of-range
// iMode ends the walk after the first entity rather than before it.
// Reproduced.
//-----------------------------------------------------------------------------
void UTIL_KillEntityByOwner(edict_t *pOwner, int iMode, char *pszClassname)
{
	CBaseEntity	*pEnt;

	pEnt = NULL;
	while((pEnt = UTIL_FindEntityByClassname(pEnt, pszClassname)) != NULL)
	{
		switch(iMode)
		{
		case REMOVE_BY_OWNER:
			if(pEnt->pev->owner == pOwner) pEnt->pev->health = -1;
			break;
		case REMOVE_BY_EUSER1:
			if(pEnt->pev->euser1 == pOwner) pEnt->pev->health = -1;
			break;
		case REMOVE_BY_EUSER2:
			if(pEnt->pev->euser2 == pOwner) pEnt->pev->health = -1;
			break;
		case REMOVE_BY_EUSER3:
			if(pEnt->pev->euser3 == pOwner) pEnt->pev->health = -1;
			break;
		case REMOVE_BY_EUSER4:
			if(pEnt->pev->euser4 == pOwner) pEnt->pev->health = -1;
			break;
		case REMOVE_BY_OWNER_EUSER1:
			if(pEnt->pev->owner == pOwner || pEnt->pev->euser1 == pOwner)
				pEnt->pev->health = -1;
			break;
		default:
			return;
		}
	}
}

//-----------------------------------------------------------------------------
// NeoTFSetEntKeyValue @ 0011310c
//
// Pushes one keyvalue at a live entity through the game DLL's own KeyValue
// handler. The classname is copied into a local because KeyValueData wants a
// writable char *.
//-----------------------------------------------------------------------------
void NeoTFSetEntKeyValue(edict_t *pEntity, char *pszKey, char *pszValue)
{
	KeyValueData	kvd;
	char			tClassname[1024];

	strncpy(tClassname, STRING(pEntity->v.classname), 0x3FF);
	tClassname[1023] = 0;

	kvd.szClassName = tClassname;
	kvd.szKeyName = pszKey;
	kvd.szValue = pszValue;
	kvd.fHandled = 0;

	m_DispatchKeyValue(pEntity, &kvd);
}

//-----------------------------------------------------------------------------
// NTF_RANDOM_STRING @ 001138d4
//
// Builds a random lowercase string of iLength (clamped to 1..16) characters
// out of the 26 eight-byte entries of the "a".."z" table @ 0x14597c.
//
// BUG (reproduced as far as C allows): the binary returns `lea eax,[ebp-0x150]`
// at 00113949 -- a pointer to its own stack frame, dangling the moment it
// returns. Every call site consumes it immediately in the next sprintf, which
// is why it survives in practice. Evidently intended: a static buffer, which
// is what it gets here, because a genuinely dangling return is not something
// this port can reproduce meaningfully.
//-----------------------------------------------------------------------------
char *NTF_RANDOM_STRING(int iLength)
{
	static char		tString[128];
	static char		szLetters[26][8] =
	{
		"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
		"n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z"
	};
	int				i;

	if(iLength > 16)
		iLength = 16;
	if(iLength <= 0)
		iLength = 1;

	tString[0] = 0;
	for(i = iLength; i; i--)
		strcat(tString, szLetters[RANDOM_LONG(0, 25)]);

	return tString;
}

//-----------------------------------------------------------------------------
// NeoTF_GiveNamedItem @ 000b0c74
//
// Spawns a weapon/item entity on top of the player and touches them with it.
//-----------------------------------------------------------------------------
void NeoTF_GiveNamedItem(edict_t *pEntity, const char *pszItem)
{
	edict_t	*pEnt;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING(pszItem));
	if(!pEnt)
		return;

	pEnt->v.origin = pEntity->v.origin;
	pEnt->v.spawnflags |= 0x40000000;		// "NeoTF made this" bit
	m_DispatchSpawn(pEnt);
	NEOFLAG(pEnt, 3);
	m_DispatchTouch(pEnt, pEntity);
}

//-----------------------------------------------------------------------------
// NTF_PrintConEntity @ 000eea5c
//
// Console-prints to one player. The binary reaches pev the long way round
// (CBaseEntity::Instance(pEntity)->pev), which reduces to &pEntity->v.
//-----------------------------------------------------------------------------
void NTF_PrintConEntity(edict_t *pEntity, char *pszText)
{
	if(FNullEnt(pEntity) || pEntity->free)
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return;

	ClientPrint(&pEntity->v, HUD_PRINTCONSOLE, pszText);
}

//-----------------------------------------------------------------------------
// NeoTFTimeStamp @ 00112d30
//
// Returns a static buffer, unlike NTF_RANDOM_STRING -- IDA renders the
// destination as a data symbol, not an ebp-relative slot.
//-----------------------------------------------------------------------------
char *NeoTFTimeStamp(void)
{
	static char	tString[512];
	time_t		timer;

	tString[0] = 0;
	time(&timer);
	sprintf(tString, "[NeoTF] Current date and time: %s\n", asctime(localtime(&timer)));
	return tString;
}

//-----------------------------------------------------------------------------
// NTF_ShowDate @ 00112d88
//
// neotf_serverdate / ntfsv_command neodate_all.
//-----------------------------------------------------------------------------
void NTF_ShowDate(edict_t *pEntity)
{
	char	tString[512];

	if(FNullEnt(pEntity) || FStrEq(STRING(pEntity->v.netname), ""))
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player") || NeoTFIsPlayerBot(pEntity))
		return;

	tString[0] = 0;
	sprintf(tString, "%s", NeoTFTimeStamp());

	UTIL_ClientSpeak(pEntity, "fvox/bell._period.time_is_now");
	NeoTFTalkEntity(pEntity, tString);
	NTF_PrintConEntity(pEntity, tString);
}

//-----------------------------------------------------------------------------
// NTF_ShowTimeleft @ 00112814
//
// neotf_timeleft / ntfsv_command neotime_all. Speaks the remaining time as a
// vox sentence and puts the digits on the HUD.
//-----------------------------------------------------------------------------
void NTF_ShowTimeleft(edict_t *pEntity)
{
	hudtextparms_t	tHud;
	char			tString[512];
	char			tText[512];
	int				iLeft;
	int				iHours, iMins, iSecs;
	bool			bHasLimit;

	if(FNullEnt(pEntity) || FStrEq(STRING(pEntity->v.netname), ""))
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player") || NeoTFIsPlayerBot(pEntity))
		return;

	iLeft = (int)CVAR_GET_FLOAT("mp_timeleft");
	bHasLimit = (CVAR_GET_FLOAT("mp_timelimit") != 0);

	// Spoken first, from the raw second count, whether or not there is a
	// timelimit -- so a limitless map still says something.
	sprintf(tString, UTIL_FvoxGetTime(iLeft));
	UTIL_ClientSpeak(pEntity, tString);

	if(!bHasLimit)
	{
		// NOTE the binary only reaches "No Timelimit set." when the second
		// count is ALSO under 24 hours; with no limit set and a huge
		// mp_timeleft it falls through to the 24hr line instead.
		if((unsigned int)iLeft < 86401)
			sprintf(tText, " No Timelimit set.");
		else
			sprintf(tText, " Timeleft greater than 24hrs.");
	}
	else if((unsigned int)iLeft >= 86401)
	{
		sprintf(tText, " Timeleft greater than 24hrs.");
	}
	else
	{
		iHours = 0;
		iMins = iLeft / 60;
		iSecs = iLeft % 60;

		if(iLeft / 3600)
		{
			iHours = iLeft / 3600;
			iMins = (iLeft % 3600) / 60;
			iSecs = (iLeft % 3600) % 60;
		}

		sprintf(tText, " Neo Timeleft %d h: %d m: %d s\n", iHours, iMins, iSecs);
	}

	tHud.x = -1;
	tHud.y = -1;
	tHud.effect = 0;
	tHud.r1 = 255; tHud.g1 = 255; tHud.b1 = 255; tHud.a1 = 50;
	tHud.r2 = 255; tHud.g2 = 255; tHud.b2 = 0;   tHud.a2 = 50;
	tHud.fadeinTime = 2;
	tHud.fadeoutTime = 2;
	tHud.holdTime = 5;
	tHud.fxTime = 0;
	tHud.channel = 1;

	// 1.9's UTIL_HudMessage takes a fourth int (0 here, 1 in NTF_PlayHLmp3);
	// this tree's SDK copy is the three-argument form, so it is dropped.
	UTIL_HudMessage(CBaseEntity::Instance(pEntity), tHud, tText);
	NTF_PrintConEntity(pEntity, tText);
}

//-----------------------------------------------------------------------------
// NTF_PlayHLmp3 @ 00115a4c
//
// Drives the client's "mp3" console command. iMode 1 = play, 2 = loop,
// anything else = stop.
//-----------------------------------------------------------------------------
void NTF_PlayHLmp3(edict_t *pEntity, int iMode, int iTrack)
{
	hudtextparms_t	tHud;
	char			tString[512];
	char			*pszMode;

	if(NeoTFIsPlayerBot(pEntity))
		return;

	if(iMode == 1)
		pszMode = "play";
	else if(iMode == 2)
		pszMode = "loop";
	else
		pszMode = "stop";

	if(!strcmp(pszMode, "stop") || !iTrack)
	{
		NeoTFExecClientCommand(pEntity, "mp3 stop;");
		return;
	}

	if((unsigned int)(iTrack - 1) > 26)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> ERROR: HL MP3 tracks are 1 to 27 in range.\n");
		return;
	}

	tString[0] = 0;
	sprintf(tString, "mp3 %s %s;", pszMode, szMP3List[2 * (iTrack - 1)]);
	NeoTFExecClientCommand(pEntity, tString);

	tString[0] = 0;
	sprintf(tString, "Playing Track %d: \"%s\"\n", iTrack, szMP3List[2 * (iTrack - 1) + 1]);

	tHud.x = -1;
	tHud.y = 0.25;
	tHud.effect = 0;
	tHud.r1 = 255; tHud.g1 = 128; tHud.b1 = 0; tHud.a1 = 120;
	tHud.r2 = 255; tHud.g2 = 128; tHud.b2 = 0; tHud.a2 = 128;
	tHud.fadeinTime = 2;
	tHud.fadeoutTime = 2;
	tHud.holdTime = 4;
	tHud.fxTime = 0;
	tHud.channel = 1;

	UTIL_HudMessage(CBaseEntity::Instance(pEntity), tHud, tString);
	NTF_PrintConEntity(pEntity, tString);
}

//-----------------------------------------------------------------------------
// NTF_GetHLmp3 @ 00115be0
//
// neotf_mp3 play|loop <track|random> | stop -- the per-player twin of
// neotf_mp3_all. Dispatched from NeoTFClientCommand @ 000f765d, immediately
// before NTF_MP3Playlist, under the same ntf_feature_hlmp3 gate.
//
// NOTE there is no NeoTFIsAuthorized() check anywhere in this one: the mp3
// commands are open to every player, unlike neotf_mp3_all.
//-----------------------------------------------------------------------------
void NTF_GetHLmp3(edict_t *pEntity)
{
	int	iTrack;

	if(!ComW("neotf_mp3") || Cmd_Argc() <= 1)
		return;

	NeoTFLogCommand(pEntity, "neotf_mp3");

	if(FStrEq(Cmd_Argv(1), "play") && Cmd_Argc() == 3)
	{
		if(FStrEq(Cmd_Argv(2), "random") || FStrEq(Cmd_Argv(2), "RANDOM"))
			iTrack = RANDOM_LONG(1, 27);
		else
			iTrack = strtol(Cmd_Argv(2), NULL, 10);
		NTF_PlayHLmp3(pEntity, 1, iTrack);
		return;
	}

	if(FStrEq(Cmd_Argv(1), "loop") && Cmd_Argc() == 3)
	{
		if(FStrEq(Cmd_Argv(2), "random") || FStrEq(Cmd_Argv(2), "RANDOM"))
			iTrack = RANDOM_LONG(1, 27);
		else
			iTrack = strtol(Cmd_Argv(2), NULL, 10);
		NTF_PlayHLmp3(pEntity, 2, iTrack);
		return;
	}

	if(FStrEq(Cmd_Argv(1), "stop"))
		NeoTFExecClientCommand(pEntity, "mp3 stop;");
}

//-----------------------------------------------------------------------------
// UTIL_FvoxGetTime @ 0012d854
//
// Builds the vox sentence NTF_ShowTimeleft speaks. Anything outside 1 second
// .. 24 hours collapses to a single blip. Returns a static buffer.
//
// UTIL_FvoxGetNumber caps at 199 (its entry guard is (unsigned)(n-1) <= 0xC6,
// and the hundreds table's only word is "onehundred"). That is not reachable
// from here for minutes or seconds, which this function always hands over
// already reduced below 60 -- only the hours value can exceed that, so it
// would take a timelimit above 200 HOURS to make any part of the sentence
// blip. Consistent, not broken.
//-----------------------------------------------------------------------------
char *UTIL_FvoxGetTime(int iSeconds)
{
	static char	tSentence[512];
	static char	tPart[256];
	int			iHours, iMins, iSecs, iRemain;
	bool		bHours, bMins;

	tSentence[0] = 0;
	tPart[0] = 0;

	iRemain = iSeconds;
	iHours  = iSeconds / 3600;
	iMins   = iSeconds / 60;
	iSecs   = iSeconds % 60;
	bHours  = false;
	bMins   = false;

	if((unsigned int)(iSeconds - 1) > 86399)
	{
		sprintf(tSentence, "fvox/blip\n");
		return tSentence;
	}

	strcpy(tSentence, "fvox/time_remaining._period.");

	if(iHours)
	{
		sprintf(tPart, UTIL_FvoxGetNumber(iHours, true));
		strcat(tSentence, tPart);
		strcat(tSentence, ".hours");
		iRemain = iSeconds % 3600;
		bHours = true;
		iMins = (iSeconds % 3600) / 60;
		iSecs = (iSeconds % 3600) % 60;
	}

	if(iMins)
	{
		if(bHours)
			strcat(tSentence, ".");
		sprintf(tPart, UTIL_FvoxGetNumber(iMins, true));
		strcat(tSentence, tPart);
		strcat(tSentence, ".minutes");
		bMins = true;
		iSecs = iRemain % 60;
	}

	if(iSecs)
	{
		if(bHours || bMins)
			strcat(tSentence, ".");
		sprintf(tPart, UTIL_FvoxGetNumber(iSecs, true));
		strcat(tSentence, tPart);
		strcat(tSentence, ".seconds");
	}

	return tSentence;
}

//-----------------------------------------------------------------------------
// NeoTFShowMenu @ 00111b1c
//
// The raw ShowMenu user message.
//-----------------------------------------------------------------------------
void NeoTFShowMenu(edict_t *pEntity, int iSlots, int iTime, int bNeedMore, char *pszText)
{
	char	tString[128];
	int		iLen;

	iLen = strlen(pszText);

	if(iLen <= 191)
	{
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdShowMenu, NULL, pEntity);
			WRITE_SHORT(iSlots);
			WRITE_CHAR(iTime);
			WRITE_BYTE(bNeedMore);
			WRITE_STRING(pszText);
		MESSAGE_END();
		return;
	}

	sprintf(tString, "[NEOTF] Got %d bytes in NeoTFShowMenu. Max string length must be less than %d bytes.\n",
		iLen, 192);
	UTIL_LogPrintf(tString);

	if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1.0)
		ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
}

//-----------------------------------------------------------------------------
// NeoTFClearMenu @ 00111c8c
//-----------------------------------------------------------------------------
void NeoTFClearMenu(edict_t *pEntity)
{
	NeoTFShowMenu(pEntity, 0, 1, 0, "");
}

//-----------------------------------------------------------------------------
// NeoTFTogglemenu @ 000ba60c
//
// Two independent blocks that both fall through, not an if/else:
//
//   togglemenu / specialmenu   -> the per-class action menu, EntBool.MenuA
//   cammenu / admincammenu     -> the admincam view menu,    EntBool.MenuB
//
// Opening the class menu force-closes the admincam menu first, but not the
// other way round -- the admincam block refuses while MenuA is open and just
// shuts MenuA instead. Both are refused while dead or on SPECTATOR.
//
// The slot mask handed to NeoTFShowMenu is a bitfield of the digits that are
// live: 7 = 1..3, 15 = 1..4, 31 = 1..5, 63 = 1..6, 511 = 1..9.
//-----------------------------------------------------------------------------
void NeoTFTogglemenu(edict_t *pEntity)
{
	char	tMenu[1024];
	char	tString[256];
	bool	bOldRemotes;
	int		i;

	bOldRemotes = (CVAR_GET_FLOAT("ntf_old_remotes") != 0);

	if((ComW("togglemenu") || ComW("specialmenu"))
		&& Cmd_Argc() == 1 && !pEntity->v.deadflag
		&& !FStrEq(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))
	{
		i = ENTINDEX(pEntity);

		// An open admincam menu always loses to the class menu.
		if(EntBool[i].MenuB)
		{
			NeoTFClearMenu(pEntity);
			EntBool[i].MenuB = 0;
			NeoTFLogTriggerCommand(pEntity, "admincam_menu_off", pEntity);
		}

		if(EntBool[i].MenuA)
		{
			NeoTFClearMenu(pEntity);
			EntBool[ENTINDEX(pEntity)].MenuA = 0;
			NeoTFLogCommand(pEntity, "togglemenu_off");
		}
		else
		{
			int iSlots = 0;
			bool bShow = true;

			switch(pEntity->v.playerclass)
			{
			case CLASS_SCOUT:
				NeoTFLogCommand(pEntity, "scout_togglemenu_on");
				strcpy(tMenu, "NeoTF Scout Menu\n\n");
				strcat(tMenu, "1. Activate Radar\n");
				strcat(tMenu, "2. Activate Ring of Shadows\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_teleporter"))
					strcat(tMenu, "3. Warpjump to Disk\n");
				else
					strcat(tMenu, "3. Build Teleport Disk\n");
				strcat(tMenu, "4. Detonate Teleport Disk\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_mortarmarker"))
					strcat(tMenu, "5. Call Mortar Strike.\n");
				else
					strcat(tMenu, "5. Build Mortarmarker.\n");
				strcat(tMenu, "6. Detonate Mortarmarker.\n");
				iSlots = 63;
				break;

			case CLASS_SNIPER:
				NeoTFLogCommand(pEntity, "sniper_togglemenu_on");
				strcpy(tMenu, "NeoTF Sniper Menu\n\n");
				strcat(tMenu, "1. Build Anti-Missile Launcher\n");
				strcat(tMenu, "2. Launch Laser Rocket\n");
				strcat(tMenu, "3. Build/Dismantle Beam Ladder\n");
				strcat(tMenu, "4. Detonate AM Launcher\n");
				strcat(tMenu, "5. Detonate Beam Ladder\n");
				strcat(tMenu, "6. Toss unprimed Flashgren\n");
				iSlots = 63;
				break;

			case CLASS_SOLDIER:
				NeoTFLogCommand(pEntity, "soldier_togglemenu_on");
				strcpy(tMenu, "NeoTF Soldier Menu\n\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_samlauncher"))
					strcat(tMenu, "1. SAM Launcher Health\n");
				else
					strcat(tMenu, "1. Build SAM Launcher\n");
				strcat(tMenu, "2. Detonate SAM\n");

				if(bOldRemotes)
				{
					strcat(tMenu, "3. Launch Remote\n");
					strcat(tMenu, "4. Destroy Remote\n");
					strcat(tMenu, "5. Set Tripmine\n");
					iSlots = 31;
					break;
				}

				// "Aircaft" is the binary's own spelling.
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_reconremote"))
					strcat(tMenu, "3. Launch Missile\n");
				else
					strcat(tMenu, "3. Launch Aircaft\n");
				strcat(tMenu, "4. Destroy Remote\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_reconremote"))
					strcat(tMenu, "5. Drop a Bomb\n");
				else
					strcat(tMenu, "5. Set Tripmine\n");
				strcat(tMenu, "6. Call for Upgrade\n");
				strcat(tMenu, "7. Togglehover\n");
				strcat(tMenu, "8. Toggleview\n");
				strcat(tMenu, "9. Toggleboost\n");

				// The soldier menu is the only one long enough to be worth
				// measuring against NeoTFShowMenu's 192-byte ceiling.
				if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
				{
					sprintf(tString, "> Got %d bytes. Max string length must be less than %d.\n",
						strlen(tMenu) + 1, 192);
					ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
				}
				iSlots = 511;
				break;

			case CLASS_DEMOMAN:
				NeoTFLogCommand(pEntity, "demoman_togglemenu_on");
				strcpy(tMenu, "NeoTF Demoman Menu\n\n");
				strcat(tMenu, "1. Deploy Land Mine\n");
				strcat(tMenu, "2. Deploy Sensor Mine\n");
				strcat(tMenu, "3. Detonate all Mines\n");
				strcat(tMenu, "4. Toss SaberDisc\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_mortarmarker"))
					strcat(tMenu, "5. Call Mortar Strike.\n");
				else
					strcat(tMenu, "5. Build Mortarmarker.\n");
				strcat(tMenu, "6. Detonate Mortarmarker.\n");
				iSlots = 63;
				break;

			case CLASS_MEDIC:
				NeoTFLogCommand(pEntity, "medic_togglemenu_on");
				strcpy(tMenu, "NeoTF Medic Menu\n\n");
				strcat(tMenu, "1. Deploy Anti-Gren Pod\n");
				strcat(tMenu, "2. Detonate Anti-Gren Pod\n");
				strcat(tMenu, "3. Spawn a Snark\n");
				strcat(tMenu, "4. Detonate Snarks\n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_mortarmarker"))
					strcat(tMenu, "5. Call Mortar Strike.\n");
				else
					strcat(tMenu, "5. Build Mortarmarker.\n");
				strcat(tMenu, "6. Detonate Mortarmarker.\n");
				iSlots = 63;
				break;

			case CLASS_HWGUY:
				NeoTFLogCommand(pEntity, "hwguy_togglemenu_on");
				strcpy(tMenu, "NeoTF HWGuy Menu\n\n");
				strcat(tMenu, "1. Deploy Mortar\n");
				strcat(tMenu, "2. Detonate Mortar\n");
				strcat(tMenu, "3. Deploy Airpod\n");
				strcat(tMenu, "4. Destroy Airpod\n");
				strcat(tMenu, "5. Toss PowerUp\n");
				iSlots = 31;
				break;

			case CLASS_PYRO:
				NeoTFLogCommand(pEntity, "pyro_togglemenu_on");
				strcpy(tMenu, "NeoTF Pyro Menu\n\n");
				strcat(tMenu, "1. Jetpack Boost\n");
				strcat(tMenu, "2. Activate Freeze (Point at Enemy first!) \n");
				if(UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_mortarmarker"))
					strcat(tMenu, "3. Call Mortar Strike.\n");
				else
					strcat(tMenu, "3. Build Mortarmarker.\n");
				strcat(tMenu, "4. Detonate Mortarmarker.\n");
				iSlots = 15;
				break;

			case CLASS_SPY:
				NeoTFLogCommand(pEntity, "spy_togglemenu_on");
				strcpy(tMenu, "NeoTF Spy Menu\n\n");
				strcat(tMenu, "1. Call Airstrike (Point at sky first!)\n");
				strcat(tMenu, "2. Deploy Hoverboard\n");
				strcat(tMenu, "3. Destroy Hoverboard\n");
				iSlots = 7;
				break;

			case CLASS_ENGINEER:
				NeoTFLogCommand(pEntity, "engineer_togglemenu_on");
				strcpy(tMenu, "NeoTF Engineer Menu\n\n");
				strcat(tMenu, "1. Build MultiGun\n");
				strcat(tMenu, "2. Build MG/Check health\n");
				strcat(tMenu, "3. Build/Dismantle BouncePad\n");
				strcat(tMenu, "4. Detonate MultiGun(s)\n");
				strcat(tMenu, "5. Detonate BouncePad\n");
				strcat(tMenu, "6. Call for Upgrade\n");
				iSlots = 63;
				break;

			default:
				// Civilian and class 0 get no menu at all, and crucially
				// MenuA is NOT set, so the next togglemenu tries again.
				bShow = false;
				break;
			}

			if(bShow)
			{
				NeoTFShowMenu(pEntity, iSlots, -1, 0, tMenu);
				EntBool[ENTINDEX(pEntity)].MenuA = 1;
			}
		}
	}

	// ---- admincam view menu, falls through from the block above ----
	if((ComW("cammenu") || ComW("admincammenu"))
		&& Cmd_Argc() == 1 && !pEntity->v.deadflag
		&& !FStrEq(NeoTFGetTeamName(pEntity->v.team), "SPECTATOR"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return;

		if(!UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_admincam"))
		{
			ClientPrint(&pEntity->v, HUD_PRINTTALK,
				"> ERROR: You need to activate an admincam first.");
			return;
		}

		i = ENTINDEX(pEntity);

		if(EntBool[i].MenuA)
		{
			ClientPrint(&pEntity->v, HUD_PRINTTALK,
				"> ERROR: You already have an open menu, closing it..");
			NeoTFClearMenu(pEntity);
			EntBool[ENTINDEX(pEntity)].MenuA = 0;
			return;
		}

		if(EntBool[i].MenuB)
		{
			NeoTFClearMenu(pEntity);
			EntBool[ENTINDEX(pEntity)].MenuB = 0;
			NeoTFLogCommand(pEntity, "admincam_menu_off");
			return;
		}

		NeoTFLogCommand(pEntity, "admincam_menu_on");
		strcpy(tString, "NeoTF Admin Camera Menu\n\n");
		strcat(tString, "1. Eve level View\n");		// "Eve" is the binary's
		strcat(tString, "2. Overhead View\n");
		strcat(tString, "3. Origin View\n");
		strcat(tString, "4. Third Person Offset View\n");
		strcat(tString, "5. Toggle Camera Views\n");
		strcat(tString, "6. Deactivate AdminCam\n");
		NeoTFShowMenu(pEntity, 63, -1, 0, tString);
		EntBool[ENTINDEX(pEntity)].MenuB = 1;
	}
}

//-----------------------------------------------------------------------------
// NeoTFReloadMOTD @ 000ba458
//
// Re-sends the real MOTD (and the hostname) to one player. NTF_MP3Playlist
// calls it to put the panel back after the playlist has been shown; the
// paging loop below is where NTF_MP3Playlist's copy came from, including the
// FREE_FILE -- which is correct HERE, because the buffer really did come out
// of LOAD_FILE_FOR_ME.
//-----------------------------------------------------------------------------
void NeoTFReloadMOTD(edict_t *pEntity)
{
	char	*pFile;
	char	*p;
	char	tChunk[64];
	int		iLength;
	int		iSent;

	iSent = 0;
	iLength = 0;
	pFile = (char *)LOAD_FILE_FOR_ME((char *)CVAR_GET_STRING("motdfile"), &iLength);
	p = pFile;

	MESSAGE_BEGIN(MSG_ONE, ntfMsgIdServerName, NULL, pEntity);
		WRITE_STRING(CVAR_GET_STRING("hostname"));
	MESSAGE_END();

	if(pFile && *pFile)
	{
		do
		{
			if(strlen(p) > 0x3B)
			{
				strncpy(tChunk, p, 0x3C);
				tChunk[60] = 0;
			}
			else
			{
				strcpy(tChunk, p);
			}

			iSent += strlen(tChunk);
			if(iSent > 1535)
				*p = 0;
			else
				p = pFile + iSent;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdMOTD, NULL, pEntity);
				WRITE_BYTE(*p == 0);
				WRITE_STRING(tChunk);
			MESSAGE_END();
		}
		while(p && *p && iSent <= 1535);
	}

	FREE_FILE(pFile);
}


//=============================================================================
//  STATIC TABLES
//
//  Both of these live in .data in the binary and are read by code that is not
//  in this translation unit yet (NTF_PlayHLmp3 wants the szMP3List paths, the
//  weapon subsystem wants szTFCWeapons). They are defined here because the
//  only current readers -- neotf_give_weapon and neotf_mp3_playlist -- are.
//=============================================================================

// szTFCWeapons @ 0014d3e0. neotf_give_weapon indexes this 1..18.
char *szTFCWeapons[18] =
{
	"tf_weapon_medikit",		"tf_weapon_spanner",
	"tf_weapon_axe",			"tf_weapon_sniperrifle",
	"tf_weapon_autorifle",		"tf_weapon_shotgun",
	"tf_weapon_supershotgun",	"tf_weapon_ng",
	"tf_weapon_superng",		"tf_weapon_gl",
	"tf_weapon_flamethrower",	"tf_weapon_rpg",
	"tf_weapon_ic",				"tf_weapon_ac",
	"tf_weapon_tranq",			"tf_weapon_railgun",
	"tf_weapon_pl",				"tf_weapon_knife"
};

// szMP3List @ 0014d960. 27 { media path, track title } pairs; track N is at
// [2*N-2] / [2*N-1].
char *szMP3List[54] =
{
	"media/Half-Life01",	"Adrenaline Horror",
	"media/Prospero01",		"Vague Voices",
	"media/Half-Life12",	"Klaxon Beat",
	"media/Half-Life07",	"Space Ocean",
	"media/Half-Life10",	"Cavern Ambience",
	"media/Suspense01",		"Apprehensive Short",
	"media/Suspense03",		"Bass String Short",
	"media/Half-Life09",	"Hurricane Strings",
	"media/Half-Life02",	"Diabolical Adrenaline Guitar",
	"media/Half-Life13",	"Valve Theme [Long Version]",
	"media/Half-Life04",	"Nepal Monastery",
	"media/Half-Life15",	"Alien Shock",
	"media/Half-Life14",	"Sirens In The Distance",
	"media/Half-Life16",	"Nuclear Mission Jam",
	"media/Suspense02",		"Scared Confusion Short",
	"media/Half-Life03",	"Drums And Riffs",
	"media/Half-Life08",	"Hard Technology Rock",
	"media/Prospero02",		"Steam In The Pipes",
	"media/Half-Life05",	"Electric Guitar Ambience",
	"media/Prospero04",		"Dimensionless Deepness",
	"media/Half-Life11",	"Military Precision",
	"media/Half-Life06",	"Jungle Drums",
	"media/Prospero03",		"Traveling Through Limbo",
	"media/Half-Life17",	"Credits / Closing Theme",
	"media/Prospero05",		"Threatening Short",
	"media/Suspense05",		"Dark Piano Short",
	"media/Suspense07",		"Sharp Fear Short"
};


//=============================================================================
//  info_tfgoal ("ITG") SPAWN HELPERS
//
//  NeoTF builds every bonus it hands a player out of a real TFC info_tfgoal:
//  fill in an infotfgoal_t, create the entity, replay the descriptor onto it
//  as keyvalues, DispatchSpawn it, then DispatchUse/DispatchTouch the player
//  through it and let TFC's own goal code apply the effects.
//=============================================================================

//-----------------------------------------------------------------------------
// NTF_Init_ITG @ 0011472c
//
// Zeroes a descriptor. The binary writes each field individually rather than
// memset()ing, but every one of the 36 fields is covered, so this is exact.
//-----------------------------------------------------------------------------
void NTF_Init_ITG(infotfgoal_t *pITG)
{
	memset(pITG, 0, sizeof(infotfgoal_t));
}

//-----------------------------------------------------------------------------
// NTF_Set_ITG_KeyVal @ 0011486c
//
// Replays the descriptor onto a live entity as TFC keyvalues. The four string
// keys guarded on a non-empty first byte in the binary are guarded here too --
// TFC treats an explicit empty string differently from an absent key.
//-----------------------------------------------------------------------------
void NTF_Set_ITG_KeyVal(edict_t *pEntity, const infotfgoal_t &itg)
{
	NeoTFSetEntKeyValue(pEntity, "armortype", UTIL_dtos1((int)itg.armortype));
	if(itg.netname[0])
		NeoTFSetEntKeyValue(pEntity, "netname", (char *)itg.netname);

	NeoTFSetEntKeyValue(pEntity, "wait", UTIL_dtos1((int)itg.wait));
	NeoTFSetEntKeyValue(pEntity, "delay_time", UTIL_dtos1((int)itg.delay_time));
	NeoTFSetEntKeyValue(pEntity, "maxammo_shells", UTIL_dtos1(itg.maxammo_shells));
	NeoTFSetEntKeyValue(pEntity, "maxammo_nails", UTIL_dtos1(itg.maxammo_nails));
	NeoTFSetEntKeyValue(pEntity, "t_length", UTIL_dtos1(itg.t_length));
	if(itg.noise[0])
		NeoTFSetEntKeyValue(pEntity, "noise", (char *)itg.noise);

	NeoTFSetEntKeyValue(pEntity, "health", UTIL_dtos1((int)itg.health));
	NeoTFSetEntKeyValue(pEntity, "armorvalue", UTIL_dtos1(itg.armorvalue));
	NeoTFSetEntKeyValue(pEntity, "armorclass", UTIL_dtos1(itg.armorclass));
	NeoTFSetEntKeyValue(pEntity, "ammo_shells", UTIL_dtos1(itg.ammo_shells));
	NeoTFSetEntKeyValue(pEntity, "ammo_nails", UTIL_dtos1(itg.ammo_nails));
	NeoTFSetEntKeyValue(pEntity, "ammo_rockets", UTIL_dtos1(itg.ammo_rockets));
	NeoTFSetEntKeyValue(pEntity, "ammo_cells", UTIL_dtos1(itg.ammo_cells));
	NeoTFSetEntKeyValue(pEntity, "ammo_medikit", UTIL_dtos1(itg.ammo_medikit));
	NeoTFSetEntKeyValue(pEntity, "ammo_detpack", UTIL_dtos1(itg.ammo_detpack));
	NeoTFSetEntKeyValue(pEntity, "no_grenades_1", UTIL_dtos1(itg.no_grenades_1));
	NeoTFSetEntKeyValue(pEntity, "no_grenades_2", UTIL_dtos1(itg.no_grenades_2));
	NeoTFSetEntKeyValue(pEntity, "invincible_finished", UTIL_dtos1((int)itg.invincible_finished));
	NeoTFSetEntKeyValue(pEntity, "invisible_finished", UTIL_dtos1((int)itg.invisible_finished));
	NeoTFSetEntKeyValue(pEntity, "super_damage_finished", UTIL_dtos1((int)itg.super_damage_finished));
	NeoTFSetEntKeyValue(pEntity, "owned_by", UTIL_dtos1(itg.owned_by));

	if(itg.deathtype[0])
		NeoTFSetEntKeyValue(pEntity, "deathtype", (char *)itg.deathtype);
	if(itg.b_b[0])
		NeoTFSetEntKeyValue(pEntity, "b_b", (char *)itg.b_b);
	if(itg.message[0])
		NeoTFSetEntKeyValue(pEntity, "message", (char *)itg.message);
	if(itg.b_t[0])
		NeoTFSetEntKeyValue(pEntity, "b_t", (char *)itg.b_t);
	if(itg.b_n[0])
		NeoTFSetEntKeyValue(pEntity, "b_n", (char *)itg.b_n);
	if(itg.speak[0])
		NeoTFSetEntKeyValue(pEntity, "speak", (char *)itg.speak);
	if(itg.AP_speak[0])
		NeoTFSetEntKeyValue(pEntity, "AP_speak", (char *)itg.AP_speak);
	if(itg.team_speak[0])
		NeoTFSetEntKeyValue(pEntity, "team_speak", (char *)itg.team_speak);
	if(itg.non_team_speak[0])
		NeoTFSetEntKeyValue(pEntity, "non_team_speak", (char *)itg.non_team_speak);

	NeoTFSetEntKeyValue(pEntity, "goal_activation", UTIL_dtos1(itg.goal_activation));
	NeoTFSetEntKeyValue(pEntity, "goal_effects", UTIL_dtos1(itg.goal_effects));
	NeoTFSetEntKeyValue(pEntity, "goal_result", UTIL_dtos1(itg.goal_result));
}

//-----------------------------------------------------------------------------
// NTF_CreateITG @ 000deed4
//
// Drops a free-standing, touchable-later goal item at vecOrigin. Returns NULL
// if the engine could not create the entity.
//-----------------------------------------------------------------------------
edict_t *NTF_CreateITG(const Vector &vecOrigin, const infotfgoal_t &itg)
{
	edict_t	*pEnt;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	if(FNullEnt(pEnt))
		return NULL;

	NTF_Set_ITG_KeyVal(pEnt, itg);
	m_DispatchSpawn(pEnt);

	pEnt->v.angles = g_vecZero;
	pEnt->v.origin = vecOrigin;
	UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));

	// Spawnflag bit 30. NeoTF stamps it on every goal it creates itself so
	// its own code can tell them apart from map-placed ones.
	pEnt->v.spawnflags |= 0x40000000;
	NEOFLAG(pEnt, 3);

	SET_MODEL(pEnt, "models/backpack.mdl");
	pEnt->v.renderamt = 0;
	pEnt->v.rendermode = kRenderTransColor;
	pEnt->v.renderfx = kRenderFxNone;
	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_SetUseITG @ 000cfd6c
//
// Creates a throw-away goal, fires it AT the player with DispatchUse, then --
// if bKillMe -- marks it for removal on the next engine frame. This is the
// path every "give something to this player right now" command takes.
//
// NOTE the binary never null-checks CREATE_NAMED_ENTITY here (it does in
// NTF_CreateITG). Reproduced.
//-----------------------------------------------------------------------------
void NTF_SetUseITG(edict_t *pEntity, const infotfgoal_t &itg, bool bKillMe)
{
	edict_t	*pEnt;

	if(pEntity->free || !NeoTFIsPlayer(pEntity))
		return;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	NTF_Set_ITG_KeyVal(pEnt, itg);
	m_DispatchSpawn(pEnt);

	pEnt->v.euser1 = pEntity;
	pEnt->v.angles = g_vecZero;
	pEnt->v.origin = pEntity->v.origin;
	pEnt->v.solid = SOLID_NOT;
	m_DispatchUse(pEnt, pEntity);

	UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
	pEnt->v.spawnflags |= 0x40000000;
	NEOFLAG(pEnt, 3);

	SET_MODEL(pEnt, "models/nail.mdl");
	pEnt->v.renderamt = 0;
	pEnt->v.rendermode = kRenderTransColor;
	pEnt->v.renderfx = kRenderFxNone;

	if(bKillMe)
		pEnt->v.flags |= FL_KILLME;
}

//-----------------------------------------------------------------------------
// NTF_SetTouchITG @ 000cfed0
//
// The DispatchTouch twin of NTF_SetUseITG. Identical apart from the solidity
// it sets before firing (SOLID_BBOX, not SOLID_NOT) and the order of the
// first few writes; both are kept exactly as the binary has them.
//-----------------------------------------------------------------------------
void NTF_SetTouchITG(edict_t *pEntity, const infotfgoal_t &itg, bool bKillMe)
{
	edict_t	*pEnt;

	if(pEntity->free || !NeoTFIsPlayer(pEntity))
		return;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	NTF_Set_ITG_KeyVal(pEnt, itg);
	m_DispatchSpawn(pEnt);

	pEnt->v.solid = SOLID_BBOX;		// the binary stores 2, not SOLID_TRIGGER(1)
	m_DispatchTouch(pEnt, pEntity);

	pEnt->v.euser1 = pEntity;
	pEnt->v.angles = g_vecZero;
	pEnt->v.origin = pEntity->v.origin;

	UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
	pEnt->v.spawnflags |= 0x40000000;
	NEOFLAG(pEnt, 3);

	SET_MODEL(pEnt, "models/nail.mdl");
	pEnt->v.renderamt = 0;
	pEnt->v.rendermode = kRenderTransColor;
	pEnt->v.renderfx = kRenderFxNone;

	if(bKillMe)
		pEnt->v.flags |= FL_KILLME;
}

//-----------------------------------------------------------------------------
// NTF_SpawnAmmoPack @ 000df260
//
// The general ammopack: an info_tfgoal wearing the backpack model that
// restocks whatever the caller asked for. Every argument is re-clamped here
// even when the caller already clamped it.
//-----------------------------------------------------------------------------
edict_t *NTF_SpawnAmmoPack(edict_t *pEntity, const Vector &vecOrigin,
                           const Vector &vecAngles, int iHealth, int iArmor,
                           int iGren1, int iGren2, bool bDetpack, int iShells,
                           int iCells, int iNails, int iRockets, int iTeam,
                           int iDelay)
{
	infotfgoal_t	itg;
	edict_t			*pEnt;
	bool			bGrens;

	iHealth  = (int)NTF_SetInputLimits((float)iHealth,  -100, 100);
	iArmor   = (int)NTF_SetInputLimits((float)iArmor,   -300, 300);
	iGren1   = (int)NTF_SetInputLimits((float)iGren1,   -4, 4);
	iGren2   = (int)NTF_SetInputLimits((float)iGren2,   -4, 4);
	bDetpack = (int)NTF_SetInputLimits((float)bDetpack, 0, 1) != 0;
	iShells  = (int)NTF_SetInputLimits((float)iShells,  -200, 200);
	iCells   = (int)NTF_SetInputLimits((float)iCells,   -200, 200);
	iNails   = (int)NTF_SetInputLimits((float)iNails,   -200, 200);
	iRockets = (int)NTF_SetInputLimits((float)iRockets, -50, 50);
	iTeam    = (int)NTF_SetInputLimits((float)iTeam,    0, 4);
	iDelay   = (int)NTF_SetInputLimits((float)iDelay,   10, 3600);

	bGrens = true;
	if(!iGren1)
		bGrens = (iGren2 != 0);

	NTF_Init_ITG(&itg);
	itg.armortype = 0.8f;
	strcpy(itg.netname, "ntf_ammopack");
	itg.wait = (float)iDelay;
	strcpy(itg.noise, "weapons/scock1.wav");
	itg.health = (float)iHealth;
	itg.armorvalue = iArmor;
	itg.armorclass = 2;
	itg.ammo_shells = iShells;
	itg.ammo_nails = iNails;
	itg.ammo_rockets = iRockets;
	itg.ammo_cells = iCells;
	itg.ammo_medikit = 20;
	itg.ammo_detpack = (unsigned char)bDetpack;
	itg.no_grenades_1 = iGren1;
	itg.no_grenades_2 = iGren2;
	itg.goal_activation = 1;
	itg.goal_effects = 1;

	if(bGrens)
		strcpy(itg.message, "NeoTF: Restocking grenades");
	else
		strcpy(itg.message, "NeoTF: Get Ta Fraggin'");

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	NTF_Set_ITG_KeyVal(pEnt, itg);

	// BUG (reproduced): the key really is the three-character string "mdl"
	// @ 0x140b6e, so TFC never sees it and the pack keeps whatever model
	// info_tfgoal defaults to. Evidently intended: "model".
	NeoTFSetEntKeyValue(pEnt, "mdl", "models/backpack.mdl");
	NeoTFSetEntKeyValue(pEnt, "deathtype", "neotf");
	NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iTeam));
	m_DispatchSpawn(pEnt);

	if(pEntity)
	{
		pEnt->v.euser1 = pEntity;
		NeoTFLogCommand(pEntity, "ntf_spawned_ammopack");
	}
	else
	{
		// Console-spawned packs are owned by worldspawn.
		pEnt->v.euser1 = INDEXENT(0);
		NTF_ServerLogCommand(NULL, "ntf_spawned_ammopack");
	}

	pEnt->v.angles = vecAngles;
	pEnt->v.origin = vecOrigin;
	UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
	NEOFLAG(pEnt, 3);
	pEnt->v.rendercolor = Vector(0, 24, 0);
	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_SpawnAmmopack @ 000df00c
//
// The neotf_ammopack command's thin wrapper: drops a fixed 50/50/50/50 pack
// 40 units above the admin, facing their yaw. Note the second authorisation
// check -- NeoTF_AdminCommands has already tested AUTH_MAPENT for the command
// word, and this one is AUTH_FUN.
//-----------------------------------------------------------------------------
void NTF_SpawnAmmopack(edict_t *pEntity, int iHealth, int iArmor, int iGren1,
                       int iGren2, bool bDetpack)
{
	edict_t	*pEnt;
	Vector	vecOrigin;
	Vector	vecAngles;

	if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
		return;

	iHealth  = (int)NTF_SetInputLimits((float)iHealth,  0, 100);
	iArmor   = (int)NTF_SetInputLimits((float)iArmor,   0, 300);
	iGren1   = (int)NTF_SetInputLimits((float)iGren1,   0, 4);
	iGren2   = (int)NTF_SetInputLimits((float)iGren2,   0, 4);
	bDetpack = (int)NTF_SetInputLimits((float)bDetpack, 0, 1) != 0;

	vecOrigin = pEntity->v.origin + Vector(0, 0, 40);
	vecAngles = Vector(0, pEntity->v.v_angle.y, 0);

	pEnt = NTF_SpawnAmmoPack(pEntity, vecOrigin, vecAngles, iHealth, iArmor,
		iGren1, iGren2, bDetpack, 50, 50, 50, 50, 0, 10);
	if(!pEnt)
		return;

	pEnt->v.renderamt = 255;
	pEnt->v.rendermode = 8;		// out of range for kRender*; verbatim
	pEnt->v.renderfx = kRenderFxPulseFastWide;
	UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
	NEOFLAG(pEnt, 3);
}

//-----------------------------------------------------------------------------
// NTF_ItemCreate @ 000ddc58
//
// The five timed pickups (quad / invul / invis / airtank / antidote). All are
// info_tfgoals wearing the HEV-suit model; the per-item table below is the
// switch at the head of the function.
//
// NOTE the whole switch runs BEFORE the pEnt null check in the binary, so the
// airtank arm writes pev->radsuit_finished through a possibly-null pointer.
// Reproduced.
//-----------------------------------------------------------------------------
edict_t *NTF_ItemCreate(edict_t *pOwner, NTF_ITEM eItem, const Vector &vecOrigin,
                        const Vector &vecAngles, int iTeam, float flDuration,
                        float flRespawn, bool bOnFloor)
{
	infotfgoal_t	itg;
	edict_t			*pEnt;
	Vector			vecColor;
	Vector			vecSpot;
	char			*pszNetname;
	char			*pszLog;
	char			tString[256];
	int				iGoalResult;
	int				iMinRespawn;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));

	iGoalResult = 16;
	iMinRespawn = 30;
	vecColor = g_vecZero;
	NTF_Init_ITG(&itg);

	switch(eItem)
	{
	case NTF_ITEM_QUAD:
		pszNetname = "ntf_item_quad";
		pszLog = "ntf_spawned_item_quad";
		strcpy(itg.message, "You've got QUAD!!!\n");
		strcpy(itg.AP_speak, "you have quantum damage");
		strcpy(itg.noise, "items/damage.wav");
		itg.super_damage_finished = (float)(int)NTF_SetInputLimits(flDuration, 5, 30);
		vecColor = Vector(128, 128, 128);
		NeoTFSetEntKeyValue(pEnt, "n_b", "%s has Quad damage!!!\n");
		break;

	case NTF_ITEM_INVUL:
		pszNetname = "ntf_item_invul";
		pszLog = "ntf_spawned_item_invul";
		strcpy(itg.message, "You are Invulnerable!!!\n");
		strcpy(itg.AP_speak, "you have superconducting(e30) health");
		strcpy(itg.noise, "items/protect.wav");
		itg.invincible_finished = (float)(int)NTF_SetInputLimits(flDuration, 5, 30);
		vecColor = Vector(128, 128, 0);
		NeoTFSetEntKeyValue(pEnt, "n_b", "%s is Invulnerable!!!\n");
		break;

	case NTF_ITEM_INVIS:
		pszNetname = "ntf_item_invis";
		pszLog = "ntf_spawned_item_invis";
		strcpy(itg.message, "You're Invisible to SG's !!!\n");
		strcpy(itg.AP_speak, "you are in victor(e18) is six(e30) been(e22) hostile(s70)");
		strcpy(itg.noise, "items/inv1.wav");
		itg.invisible_finished = (float)(int)NTF_SetInputLimits(flDuration, 5, 30);
		vecColor = Vector(128, 0, 128);
		NeoTFSetEntKeyValue(pEnt, "n_b", "%s is Invisible!!!\n");
		break;

	case NTF_ITEM_AIRTANK:
		pszNetname = "ntf_item_airtank";
		pszLog = "ntf_spawned_item_airtank";
		strcpy(itg.message, "You have an Airtank!!!\n");
		strcpy(itg.noise, "items/airtank1.wav");
		iGoalResult = 0;
		vecColor = Vector(0, 0, 128);
		// The airtank has no ITG timer -- the duration goes straight onto the
		// goal entity's own radsuit_finished. See the null-deref note above.
		pEnt->v.radsuit_finished = (float)(int)NTF_SetInputLimits(flDuration, 5, 60);
		NeoTFSetEntKeyValue(pEnt, "n_b", "%s has an Airtank.\n");
		break;

	case NTF_ITEM_ANTIDOTE:
		pszNetname = "ntf_item_antidote";
		pszLog = "ntf_spawned_item_antidote";
		strcpy(itg.message, "You are Cured!!!\n");
		strcpy(itg.AP_speak, "you have been kill(e30) your denied(e15)");
		strcpy(itg.noise, "items/medshot4.wav");
		iMinRespawn = 5;
		itg.health = (float)(int)NTF_SetInputLimits(flDuration, 0, 100);
		itg.invincible_finished = 5;	// TFC clears an infection on invuln
		vecColor = Vector(128, 0, 0);
		NeoTFSetEntKeyValue(pEnt, "n_b", "%s has been Cured!!!\n");
		break;

	default:
		pszNetname = "";
		pszLog = "";
		pEnt = NULL;
		break;
	}

	if(FNullEnt(pEnt))
		return NULL;

	if(pOwner)
	{
		pEnt->v.euser1 = pOwner;
		NeoTFLogCommand(pOwner, pszLog);
	}
	else
	{
		pEnt->v.euser1 = INDEXENT(0);
		NTF_ServerLogCommand(NULL, pszLog);
	}

	iTeam = (int)NTF_SetInputLimits((float)iTeam, 0, 4);
	flRespawn = NTF_SetInputLimits(flRespawn, (float)iMinRespawn, 300);

	vecSpot = vecOrigin;
	if(bOnFloor)
		vecSpot.z = UTIL_FloorZ(vecOrigin);

	itg.goal_activation = 1;
	itg.goal_effects = 1;
	itg.goal_result = iGoalResult;
	itg.wait = (float)(int)flRespawn;

	NTF_Set_ITG_KeyVal(pEnt, itg);

	pEnt->v.netname = MAKE_STRING(pszNetname);
	pEnt->v.angles = vecAngles;
	pEnt->v.velocity = g_vecZero;
	pEnt->v.team = iTeam;
	NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "origin", UTIL_VecToString(vecSpot));
	NeoTFSetEntKeyValue(pEnt, "model", "models/w_suit.mdl");
	m_DispatchSpawn(pEnt);

	UTIL_SetSize(&pEnt->v, Vector(-8, -8, -16), Vector(8, 8, 16));
	pEnt->v.renderamt = 48;
	pEnt->v.rendermode = kRenderNormal;
	pEnt->v.renderfx = kRenderFxGlowShell;
	pEnt->v.rendercolor = vecColor;
	NEOFLAG(pEnt, 3);

	pEnt->v.origin = vecSpot;
	UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
	pEnt->v.frame = 0;
	pEnt->v.framerate = 0;

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] NTF_ITEM#%d, CREATE_ITEM()\n", ENTINDEX(pEnt));
		SERVER_PRINT(tString);
		UTIL_LogPrintf(tString);
	}

	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_MapWeapon @ 000dce84
//
// A single dropped TFC weapon, spinning on the spot. Runs on its own think
// (NTF_MapWeaponThink @ 000dd314, not ported) via nextthink + classname
// "ntf_item_weapon".
//-----------------------------------------------------------------------------
edict_t *NTF_MapWeapon(edict_t *pOwner, const Vector &vecOrigin,
                       const Vector &vecAngles, int iTeam, int iWeapon,
                       float flRespawn)
{
	edict_t	*pEnt;
	char	*pszWeapon;
	char	*pszModel;
	char	tString[256];
	int		iIndex;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if(FNullEnt(pEnt))
		return NULL;

	pEnt->v.origin = vecOrigin;

	iIndex = (int)NTF_SetInputLimits((float)iWeapon, 1, 18);
	iTeam  = (int)NTF_SetInputLimits((float)iTeam, 0, 4);

	// The clamped respawn is computed and thrown away -- pev->fuser1 below
	// gets the RAW flRespawn. Reproduced; evidently intended to be assigned.
	NTF_SetInputLimits(flRespawn, 10, 300);

	switch(iIndex)
	{
	case  1: pszWeapon = "tf_weapon_medikit";      pszModel = "models/p_medkit.mdl";       break;
	case  2: pszWeapon = "tf_weapon_spanner";      pszModel = "models/p_spanner.mdl";      break;
	case  4: pszWeapon = "tf_weapon_sniperrifle";  pszModel = "models/p_sniper.mdl";       break;
	case  5: pszWeapon = "tf_weapon_autorifle";    pszModel = "models/p_sniper2.mdl";      break;
	case  6: pszWeapon = "tf_weapon_shotgun";      pszModel = "models/p_smallshotgun.mdl"; break;
	case  7: pszWeapon = "tf_weapon_supershotgun"; pszModel = "models/p_shotgun.mdl";      break;
	case  8: pszWeapon = "tf_weapon_ng";           pszModel = "models/p_nailgun.mdl";      break;
	case  9: pszWeapon = "tf_weapon_superng";      pszModel = "models/p_snailgun.mdl";     break;
	case 10: pszWeapon = "tf_weapon_gl";           pszModel = "models/p_glauncher2.mdl";   break;
	case 11: pszWeapon = "tf_weapon_flamethrower"; pszModel = "models/p_egon.mdl";         break;
	case 12: pszWeapon = "tf_weapon_rpg";          pszModel = "models/p_rpg.mdl";          break;
	case 13: pszWeapon = "tf_weapon_ic";           pszModel = "models/p_rpg2.mdl";         break;
	case 14: pszWeapon = "tf_weapon_ac";           pszModel = "models/p_mini2.mdl";        break;
	case 15: pszWeapon = "tf_weapon_tranq";        pszModel = "models/p_spygun.mdl";       break;
	case 16: pszWeapon = "tf_weapon_railgun";      pszModel = "models/p_9mmhandgun.mdl";   break;
	case 17: pszWeapon = "tf_weapon_pl";           pszModel = "models/p_glauncher.mdl";    break;
	case 18: pszWeapon = "tf_weapon_knife";        pszModel = "models/p_knife.mdl";        break;
	// Case 3 falls in here with everything else -- the axe is the default.
	default: pszWeapon = "tf_weapon_axe";          pszModel = "models/w_crowbar.mdl";      break;
	}

	m_DispatchSpawn(pEnt);
	pEnt->v.solid = SOLID_TRIGGER;
	pEnt->v.movetype = MOVETYPE_NOCLIP;
	SET_MODEL(pEnt, pszModel);
	UTIL_SetSize(&pEnt->v, Vector(-16, -16, 0), Vector(16, 16, 16));
	UTIL_SetOrigin(&pEnt->v, vecOrigin);
	UTIL_MakeVectors(vecAngles);

	pEnt->v.euser1 = pOwner ? pOwner : INDEXENT(0);
	pEnt->v.team = iTeam;
	pEnt->v.max_health = 1000000;
	pEnt->v.health = 1000000;
	pEnt->v.takedamage = DAMAGE_NO;
	pEnt->v.angles = vecAngles;
	pEnt->v.weapons = iWeapon;			// the RAW id, not the clamped one
	pEnt->v.velocity = g_vecZero;
	pEnt->v.avelocity = Vector(0, 90, 0);
	pEnt->v.classname = MAKE_STRING("ntf_item_weapon");
	pEnt->v.netname = MAKE_STRING(pszWeapon);
	pEnt->v.fuser1 = flRespawn;
	NEOFLAG(pEnt, 7);
	pEnt->v.effects |= EF_NODRAW;
	pEnt->v.nextthink = gpGlobals->time + RANDOM_FLOAT(1.1, 1.5);

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] ITEM_WEAPON#%d, CREATE_WEAPON()\n", ENTINDEX(pEnt));
		UTIL_LogPrintf(tString);
	}

	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_MapWeaponThink @ 000dd314
//
// Runs on the dropped weapon every 1.1..2.4 seconds. While the weapon is
// visible it just spins; the tick after it was taken it un-hides itself,
// stops spinning and plays the recharge sound. Returns false on the tick it
// marks itself for removal.
//-----------------------------------------------------------------------------
bool NTF_MapWeaponThink(edict_t *pEntity)
{
	if(pEntity->v.health <= 999990)
	{
		pEntity->v.flags |= FL_KILLME;
		return false;
	}

	if(!(pEntity->v.effects & EF_NODRAW))
	{
		pEntity->v.avelocity.x = 0;
		pEntity->v.avelocity.y = 180;
	}
	else
	{
		EMIT_SOUND_DYN2(pEntity, CHAN_WEAPON, "items/suitchargeok1.wav", 1.0, 0.8f, 0, 150);

		// The binary masks only the LOW byte: (effects & 0x7D) | 2, i.e.
		// clear EF_NODRAW and EF_MUZZLEFLASH, then set EF_MUZZLEFLASH.
		// Bits 8..31 are untouched.
		pEntity->v.effects = (pEntity->v.effects & ~0x82) | EF_MUZZLEFLASH;
		pEntity->v.avelocity.x = 0;
		pEntity->v.avelocity.y = 0;
	}

	pEntity->v.avelocity.z = 0;
	pEntity->v.nextthink = gpGlobals->time + RANDOM_FLOAT(1.1, 2.4);
	return true;
}

//-----------------------------------------------------------------------------
// NTF_MapWeaponTouch @ 000dd41c
//
// Hands the weapon over and hides the pickup for pev->fuser1 seconds.
// Returns false only when the weapon was actually given.
//-----------------------------------------------------------------------------
bool NTF_MapWeaponTouch(edict_t *pEntity, edict_t *pOther)
{
	char	*pszWeapon;
	char	tString[256];

	if(!NeoTFIsPlayer(pOther) || pOther->v.deadflag || !pOther->v.playerclass
		|| !pOther->v.team || (pEntity->v.effects & EF_NODRAW))
		return true;

	// A team-owned pickup only answers to its own team; NeoTFGetIFF returning
	// 1 or 2 is "friendly" / "self".
	if(pEntity->v.team)
	{
		if((unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) > 1)
			return true;
	}

	switch(pEntity->v.weapons)
	{
	case  1: pszWeapon = "tf_weapon_medikit";      break;
	case  2: pszWeapon = "tf_weapon_spanner";      break;
	case  4: pszWeapon = "tf_weapon_sniperrifle";  break;
	case  5: pszWeapon = "tf_weapon_autorifle";    break;
	case  6: pszWeapon = "tf_weapon_shotgun";      break;
	case  7: pszWeapon = "tf_weapon_supershotgun"; break;
	case  8: pszWeapon = "tf_weapon_ng";           break;
	case  9: pszWeapon = "tf_weapon_superng";      break;
	case 10: pszWeapon = "tf_weapon_gl";           break;
	case 11: pszWeapon = "tf_weapon_flamethrower"; break;
	case 12: pszWeapon = "tf_weapon_rpg";          break;
	case 13: pszWeapon = "tf_weapon_ic";           break;
	case 14: pszWeapon = "tf_weapon_ac";           break;
	case 15: pszWeapon = "tf_weapon_tranq";        break;
	case 16: pszWeapon = "tf_weapon_railgun";      break;
	case 17: pszWeapon = "tf_weapon_pl";           break;
	case 18: pszWeapon = "tf_weapon_knife";        break;
	// Case 3 falls in here, as it does in NTF_MapWeapon.
	default: pszWeapon = "tf_weapon_axe";          break;
	}

	if(UTIL_FindEntityByOwner(pOther, REMOVE_BY_OWNER, pszWeapon))
		return true;

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] ITEM_WEAPON#%d, In Touch: giving player#%d \"%s\".\n",
			ENTINDEX(pEntity), ENTINDEX(pOther), pszWeapon);
		UTIL_LogPrintf(tString);
	}

	NeoTF_GiveNamedItem(pOther, pszWeapon);
	pEntity->v.effects |= EF_NODRAW;
	pEntity->v.nextthink = gpGlobals->time + pEntity->v.fuser1;
	return false;
}

//-----------------------------------------------------------------------------
// NTF_WeaponBoxTouch @ 000dda64
//
// Hands over every weapon whose bit is set in pev->weapons -- or ALL 18 when
// the field is zero. Unlike the single-weapon pickup this one neither hides
// itself nor re-thinks: the item_tfgoal's own respawn handles that.
//-----------------------------------------------------------------------------
bool NTF_WeaponBoxTouch(edict_t *pEntity, edict_t *pOther)
{
	char	tString[256];
	int		i;
	int		iBits;
	int		iGiven;

	if(!NeoTFIsPlayer(pOther) || pOther->v.deadflag || !pOther->v.playerclass
		|| !pOther->v.team || (pEntity->v.effects & EF_NODRAW))
		return true;

	if(pEntity->v.team)
	{
		if((unsigned int)(NeoTFGetIFF(pEntity, pOther) - 1) > 1)
			return true;
	}

	iGiven = 0;
	for(i = 0; i <= 17; i++)
	{
		iBits = pEntity->v.weapons;
		if(!((iBits >> i) & 1) && iBits)
			continue;
		if(UTIL_FindEntityByOwner(pOther, REMOVE_BY_OWNER, szTFCWeapons[i]))
			continue;

		if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
		{
			tString[0] = 0;
			sprintf(tString, "[NEOTF] ITEM_WEAPONBOX#%d, In Touch: giving player#%d \"%s\".\n",
				ENTINDEX(pEntity), ENTINDEX(pOther), szTFCWeapons[i]);
			UTIL_LogPrintf(tString);
		}

		NeoTF_GiveNamedItem(pOther, szTFCWeapons[i]);
		iGiven++;
	}

	if(iGiven <= 0)
		return true;

	// The binary builds this line with UTIL_VarArgs and leaves two of the
	// three arguments in whatever registers ENTINDEX happened to return in;
	// the format string wants (box, player, count) and that is what is
	// passed here.
	UTIL_LogPrintf(UTIL_VarArgs("[NEOTF] ITEM_WEAPONBOX#%d: Gave player#%d %d weapons.\n",
		ENTINDEX(pEntity), ENTINDEX(pOther), iGiven));
	return false;
}

//-----------------------------------------------------------------------------
// NTF_WeaponBox @ 000dd618
//
// A backpack that hands over a whole bitfield of weapons at once. iBits is
// rejected outright at 0x40000 and above (18 weapon bits).
//-----------------------------------------------------------------------------
edict_t *NTF_WeaponBox(edict_t *pOwner, const Vector &vecOrigin,
                       const Vector &vecAngles, int iTeam, int iBits,
                       float flRespawn)
{
	infotfgoal_t	itg;
	edict_t			*pEnt;
	char			tString[256];

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
	if(FNullEnt(pEnt) || (unsigned int)iBits >= 0x40000)
		return NULL;

	iTeam = (int)NTF_SetInputLimits((float)iTeam, 0, 4);
	flRespawn = NTF_SetInputLimits(flRespawn, 30, 300);

	pEnt->v.netname = MAKE_STRING("ntf_item_weaponbox");
	pEnt->v.angles = vecAngles;
	pEnt->v.velocity = g_vecZero;

	NTF_Init_ITG(&itg);
	itg.goal_activation = 1;
	itg.goal_effects = 1;
	itg.goal_result = 0;
	itg.wait = (float)(int)flRespawn;
	strcpy(itg.netname, "ntf_item_weaponbox");

	NTF_Set_ITG_KeyVal(pEnt, itg);
	NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "origin", UTIL_VecToString(vecOrigin));
	NeoTFSetEntKeyValue(pEnt, "model", "models/backpack.mdl");
	NeoTFSetEntKeyValue(pEnt, "avelocity", UTIL_VecToString(Vector(0, 90, 0)));
	m_DispatchSpawn(pEnt);

	pEnt->v.team = iTeam;
	UTIL_SetSize(&pEnt->v, Vector(-8, -8, -16), Vector(8, 8, 16));
	pEnt->v.renderamt = 36;
	pEnt->v.rendermode = kRenderNormal;
	pEnt->v.renderfx = kRenderFxGlowShell;
	pEnt->v.rendercolor = Vector(64, 64, 0);
	NEOFLAG(pEnt, 3);

	pEnt->v.origin = vecOrigin;
	UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
	pEnt->v.euser1 = pOwner ? pOwner : INDEXENT(0);
	pEnt->v.weapons = iBits;

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] ITEM_WEAPONBOX#%d, CREATE_WEAPON()\n", ENTINDEX(pEnt));
		UTIL_LogPrintf(tString);
	}

	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_CreateSpeedBall @ 000df85c
//
// The speedball is an item_tfgoal wearing the civilian player model, which is
// why it needs the studio bone-controller setup that a normal goal does not.
//-----------------------------------------------------------------------------
edict_t *NTF_CreateSpeedBall(edict_t *pOwner, const Vector &vecOrigin,
                             const Vector &vecAngles, int iTeam, float flRespawn)
{
	edict_t	*pEnt;
	char	tString[256];

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("item_tfgoal"));
	if(FNullEnt(pEnt))
		return NULL;

	iTeam = (int)NTF_SetInputLimits((float)iTeam, 0, 4);
	flRespawn = NTF_SetInputLimits(flRespawn, 10, 300);

	pEnt->v.netname = MAKE_STRING("ntf_speedball");
	pEnt->v.angles = vecAngles;
	pEnt->v.velocity = g_vecZero;
	UTIL_SetSize(&pEnt->v, g_vecZero, g_vecZero);
	SET_MODEL(pEnt, "models/player/civilian/civilian.mdl");
	pEnt->v.effects = 0;

	NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "goal_activation", UTIL_dtos1(4789));
	NeoTFSetEntKeyValue(pEnt, "goal_effects", UTIL_dtos1(1));
	NeoTFSetEntKeyValue(pEnt, "goal_result", UTIL_dtos1(16));
	NeoTFSetEntKeyValue(pEnt, "origin", UTIL_VecToString(vecOrigin));
	NeoTFSetEntKeyValue(pEnt, "items", UTIL_dtos1(0x1000000));
	NeoTFSetEntKeyValue(pEnt, "pausetime", UTIL_dtos1((int)flRespawn));
	NeoTFSetEntKeyValue(pEnt, "speed_reduction", "200");
	NeoTFSetEntKeyValue(pEnt, "AP_speak", "plats/ttrain_start1");
	NeoTFSetEntKeyValue(pEnt, "message", "You picked up\na SpeedBall!!\n");

	NTF_InitBoneControllers(pEnt);
	m_DispatchSpawn(pEnt);
	NEOFLAG(pEnt, 3);

	pEnt->v.origin = vecOrigin;
	UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
	pEnt->v.frame = 0;
	pEnt->v.framerate = 1;
	pEnt->v.renderamt = 128;
	pEnt->v.sequence = 0;
	pEnt->v.team = iTeam;
	pEnt->v.colormap = NTF_GetTeamColormap(iTeam);
	NTF_StudioFrameAdvance(pEnt, 0.1f);
	pEnt->v.nextthink = gpGlobals->time + 0.5f;
	if(pEnt->v.effects & EF_NODRAW)
		pEnt->v.effects &= ~EF_NODRAW;

	pEnt->v.euser1 = pOwner ? pOwner : INDEXENT(0);

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] SPEEDBALL#%d, CREATE_SPEEDBALL()\n", ENTINDEX(pEnt));
		UTIL_LogPrintf(tString);
	}

	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_AmmoRestock @ 000e26a0
//
// The "ntf_restock" backpack. iKind is a 7-bit mask of what it restocks and
// is rejected outright at 0x80 and above.
//-----------------------------------------------------------------------------
edict_t *NTF_AmmoRestock(edict_t *pOwner, const Vector &vecOrigin, int iTeam,
                         int iKind, float flRespawn)
{
	edict_t	*pEnt;
	char	tString[256];
	int		iKindClamped;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if(FNullEnt(pEnt) || (unsigned int)iKind >= 0x80)
		return NULL;

	pEnt->v.origin = vecOrigin;

	iKindClamped = (int)NTF_SetInputLimits((float)iKind, 0, 127);
	iTeam = (int)NTF_SetInputLimits((float)iTeam, 0, 4);

	// As NTF_MapWeapon: the clamped respawn is discarded and pev->fuser1
	// below gets the raw value. Reproduced.
	NTF_SetInputLimits(flRespawn, 10, 300);

	NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEnt, "origin", UTIL_VecToString(vecOrigin));
	NeoTFSetEntKeyValue(pEnt, "model", "models/backpack.mdl");
	NeoTFSetEntKeyValue(pEnt, "avelocity", UTIL_VecToString(Vector(0, 90, 0)));
	m_DispatchSpawn(pEnt);

	pEnt->v.team = iTeam;
	UTIL_SetSize(&pEnt->v, Vector(-8, -8, -16), Vector(8, 8, 16));
	pEnt->v.renderamt = 36;
	pEnt->v.rendermode = kRenderNormal;
	pEnt->v.renderfx = kRenderFxGlowShell;
	pEnt->v.rendercolor = Vector(0, 0, 128);

	pEnt->v.origin = vecOrigin;
	UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
	pEnt->v.euser1 = pOwner ? pOwner : INDEXENT(0);

	pEnt->v.solid = SOLID_TRIGGER;
	pEnt->v.movetype = MOVETYPE_NOCLIP;
	SET_MODEL(pEnt, "models/backpack.mdl");
	pEnt->v.max_health = 1000000;
	pEnt->v.health = 1000000;
	pEnt->v.takedamage = DAMAGE_NO;
	pEnt->v.angles = g_vecZero;
	pEnt->v.weapons = iKindClamped;
	pEnt->v.velocity = g_vecZero;
	pEnt->v.avelocity = Vector(0, 180, 0);
	pEnt->v.classname = MAKE_STRING("ntf_restock");
	pEnt->v.netname = MAKE_STRING("ntf_restock");
	pEnt->v.fuser1 = flRespawn;
	NEOFLAG(pEnt, 7);
	pEnt->v.effects |= EF_NODRAW;
	pEnt->v.nextthink = gpGlobals->time + RANDOM_FLOAT(1.1, 1.5);

	if((int)CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
	{
		tString[0] = 0;
		sprintf(tString, "[NEOTF] NTF_RESTOCK#%d, CREATE_ITEM()\n", ENTINDEX(pEnt));
		UTIL_LogPrintf(tString);
	}

	return pEnt;
}

//-----------------------------------------------------------------------------
// NTF_CreateTeleportPair @ 000e2170
//
// Drops an info_teleport_destination at vecExit and a trigger_teleport
// pointing at it at vecEntrance. Both spots are box-checked first and the
// whole thing is refused if either is blocked. Returns true on success.
//-----------------------------------------------------------------------------
bool NTF_CreateTeleportPair(const Vector &vecEntrance, const Vector &vecExit,
                            const Vector &vecAngles, int iTeam)
{
	edict_t	*pExit;
	edict_t	*pEntrance;
	char	tName[128];
	char	tTarget[256];
	char	tString[256];
	int		iBlocked;

	iBlocked = 0;
	if(UTIL_CheckBox(vecEntrance, Vector(36, 36, 72)) != 1)
		iBlocked += 1;
	if(UTIL_CheckBox(vecExit, Vector(36, 36, 72)) != 1)
		iBlocked += 2;

	if(iBlocked == 1)
		UTIL_LogPrintf("[NEOTF] CreateTeleportPair(): No room to create teleport entrance.\n");
	else if(iBlocked == 2)
		UTIL_LogPrintf("[NEOTF] CreateTeleportPair(): No room to create teleport exit.\n");
	else if(iBlocked == 3)
		UTIL_LogPrintf("[NEOTF] CreateTeleportPair(): No room to create teleport entrance/exit.\n");

	if(iBlocked)
		return false;

	tTarget[0] = 0;
	tString[0] = 0;

	// ---- the exit ----
	pExit = CREATE_NAMED_ENTITY(MAKE_STRING("info_teleport_destination"));
	pExit->v.origin = vecExit;
	pExit->v.angles = vecAngles;
	pExit->v.team = iTeam;

	sprintf(tName, "%s", NTF_RANDOM_STRING(8));
	NeoTFSetEntKeyValue(pExit, "netname", "ntf_teleport_pair");
	sprintf(tTarget, "NTF-TELEPORT-%s", tName);
	NeoTFSetEntKeyValue(pExit, "targetname", tTarget);
	NeoTFSetEntKeyValue(pExit, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pExit, "team_no", UTIL_dtos1(iTeam));

	UTIL_SetSize(&pExit->v, Vector(-16, -16, -36), Vector(16, 16, 36));
	pExit->v.spawnflags |= 0x40000000;
	SET_MODEL(pExit, "sprites/laserdot.spr");
	m_DispatchSpawn(pExit);
	pExit->v.renderamt = 255;
	pExit->v.scale = 8;
	pExit->v.effects |= EF_BRIGHTFIELD;
	pExit->v.rendermode = kRenderGlow;
	pExit->v.renderfx = kRenderFxNoDissipation;
	NEOFLAG(pExit, 3);

	sprintf(tString, "[NEOTF] Created %s, Targetname: \"%s\"\n",
		STRING(pExit->v.classname), tTarget);
	UTIL_LogPrintf(tString);

	// ---- the entrance ----
	pEntrance = CREATE_NAMED_ENTITY(MAKE_STRING("trigger_teleport"));
	pEntrance->v.origin = vecEntrance;
	pEntrance->v.angles = vecAngles;
	pEntrance->v.team = iTeam;

	NeoTFSetEntKeyValue(pEntrance, "netname", "ntf_teleport_entrance");
	tTarget[0] = 0;
	sprintf(tTarget, "%s", STRING(pExit->v.targetname));
	NeoTFSetEntKeyValue(pEntrance, "target", tTarget);
	NeoTFSetEntKeyValue(pEntrance, "owned_by", UTIL_dtos1(iTeam));
	NeoTFSetEntKeyValue(pEntrance, "team_no", UTIL_dtos1(iTeam));

	UTIL_SetSize(&pEntrance->v, Vector(-16, -16, -36), Vector(16, 16, 36));
	pEntrance->v.spawnflags |= 0x40000000;
	SET_MODEL(pEntrance, "sprites/exit1.spr");
	m_DispatchSpawn(pEntrance);

	pEntrance->v.team = iTeam;
	pEntrance->v.renderamt = 255;
	pEntrance->v.frame = 0;
	pEntrance->v.framerate = 1;
	pEntrance->v.scale = 2;
	pEntrance->v.rendermode = kRenderGlow;
	pEntrance->v.renderfx = kRenderFxNoDissipation;
	pEntrance->v.sequence = 0;
	pEntrance->v.animtime = gpGlobals->time;
	NEOFLAG(pEntrance, 3);
	if(pEntrance->v.effects & EF_NODRAW)
		pEntrance->v.effects &= ~EF_NODRAW;

	sprintf(tString, "[NEOTF] Created %s, Target: \"%s\"\n",
		STRING(pEntrance->v.classname), tTarget);
	UTIL_LogPrintf(tString);

	return true;
}

//-----------------------------------------------------------------------------
// NTF_TankAdjPlayerRocketAmmo @ 000edc0c
//
// Tops the tank driver's rocket ammo up (or down -- NTF_TankThink passes
// negative amounts when the tank fires). Silent: noise is common/null.wav so
// TFC's goal-pickup sound is suppressed.
//
// Returns 1 when the goal was handed over, 0 when pEntity is not a live
// player. NTF_TankThink tests the result in the +reload path.
//-----------------------------------------------------------------------------
int NTF_TankAdjPlayerRocketAmmo(edict_t *pEntity, int iAmount)
{
	infotfgoal_t	itg;

	if(FNullEnt(pEntity) || pEntity->free || !NeoTFIsPlayer(pEntity))
		return 0;

	NTF_Init_ITG(&itg);
	itg.wait = 10;
	itg.ammo_rockets = iAmount;
	itg.goal_activation = 0;
	itg.goal_effects = 1;
	itg.goal_result = 1;
	strcpy(itg.noise, "common/null.wav");

	NTF_SetUseITG(pEntity, itg, true);
	return 1;
}


//=============================================================================
//  MESSAGING / DEV-CHAT SYSTEM
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFConsoleOutput @ 0008918c
//
// A NULL pEntity means the console administrator, so the text goes to the log.
//-----------------------------------------------------------------------------
void NeoTFConsoleOutput(edict_t *pEntity, char *pszText){
	if(!pEntity)
	{
		UTIL_LogPrintf((char *)pszText);
		return;
	}

	if(!FNullEnt(pEntity))
		ClientPrint(&pEntity->v, HUD_PRINTCONSOLE, pszText);
}

//-----------------------------------------------------------------------------
// NeoTFWriteMsg @ 000891d8
//
// Two lines per message: "to,fromid,fromname" then the body.
//
// The path is spelt out here rather than taken from NTF_MSGFILE because the
// binary carries the literal inside this function's own .rodata references
// (000891F5 pushes "tfc/addons/NeoTF/data/ntf_messages.dat", 000891FA "w").
// It is a forward-slash path on both platforms: NeoTFReadAuthList @ 00088c50
// right above opens "tfc/addons/NeoTF/ntf_users.ini" the same way, and unlike
// h_export.cpp's config loader there is no __linux__ split anywhere near it.
//-----------------------------------------------------------------------------
void NeoTFWriteMsg(void)
{
	FILE		*fp;
	ntfmsg_t	*msg;
	char		tString[1024];

	fp = fopen("tfc/addons/NeoTF/data/ntf_messages.dat", "w");
	if(!fp)
	{
		UTIL_LogPrintf("[NEOTF] Failed to open '%s' for writing!\n",
		               "tfc/addons/NeoTF/data/ntf_messages.dat");
		return;
	}

	for(msg = ntf_msglist; msg; msg = msg->next)
	{
		sprintf(tString, "%s,%s,%s\n", msg->to, msg->fromid, msg->fromname);
		fputs(tString, fp);
		sprintf(tString, "%s\n", msg->text);
		fputs(tString, fp);
	}

	fclose(fp);
}

//-----------------------------------------------------------------------------
// NeoTFReadMsg @ 00089290
//-----------------------------------------------------------------------------
void NeoTFReadMsg(void)
{
	FILE		*fp;
	ntfmsg_t	*msg;
	ntfmsg_t	*prev;
	char		tString[1024];
	char		*p;
	char		*tok;
	int			field;
	bool		bBody;

	msg = ntf_msglist;
	while(msg)
	{
		prev = msg->next;
		free(msg);
		msg = prev;
	}
	ntf_msglist = NULL;

	// 000892FF / 00089304 -- same literal path as NeoTFWriteMsg, mode "r".
	fp = fopen("tfc/addons/NeoTF/data/ntf_messages.dat", "r");
	if(!fp)
	{
		if(Features & FEAT_DEVMODE)
			UTIL_LogPrintf("[NEOTF] Failed to open '%s' for reading!\n",
			               "tfc/addons/NeoTF/data/ntf_messages.dat");
		return;
	}

	bBody = false;
	prev = NULL;
	msg = NULL;

	while(fgets(tString, sizeof(tString), fp))
	{
		for(p = tString; *p && *p != '\n'; p++)
			;
		*p = 0;

		if(bBody)
		{
			if(msg)
				strcpy(msg->text, tString);
			bBody = false;
			continue;
		}

		msg = (ntfmsg_t *)malloc(sizeof(ntfmsg_t));
		if(!msg)
		{
			UTIL_LogPrintf("[NEOTF] Failed to allocate memory for message!\n");
			fclose(fp);
			return;
		}

		field = 0;
		tok = strtok(tString, ",");
		while(tok && field <= 3)
		{
			if(field == 0)
				strcpy(msg->to, tok);
			else if(field == 1)
				strcpy(msg->fromid, tok);
			else if(field == 2)
				strcpy(msg->fromname, tok);

			tok = strtok(NULL, ",");
			field++;
		}

		msg->text[0] = 0;
		msg->next = NULL;

		if(ntf_msglist)
			prev->next = msg;
		else
			ntf_msglist = msg;

		prev = msg;
		bBody = true;
	}

	fclose(fp);

	if(Features & FEAT_DEVMODE)
		NeoTFDumpMsg(NULL);
}

//-----------------------------------------------------------------------------
// NeoTFStoreMsg @ 00089520
//
// Appends to the tail of the list and immediately re-writes the .dat, so
// messages survive a crash.
//-----------------------------------------------------------------------------
void NeoTFStoreMsg(const char *pszTo, const char *pszText, edict_t *pFrom)
{
	ntfmsg_t *msg;
	ntfmsg_t *tail;

	msg = (ntfmsg_t *)malloc(sizeof(ntfmsg_t));
	if(!msg)
	{
		UTIL_LogPrintf("[NEOTF] Failed to allocate memory for message!\n");
		return;
	}

	if(ntf_msglist)
	{
		tail = ntf_msglist;
		while(tail->next)
			tail = tail->next;
		tail->next = msg;
	}
	else
	{
		ntf_msglist = msg;
	}

	strncpy(msg->to, pszTo, 64);

	if(pFrom)
	{
		strncpy(msg->fromid, NTF_GetPlayerAuthID(pFrom), 64);
		strncpy(msg->fromname, STRING(pFrom->v.netname), 64);
	}
	else
	{
		strncpy(msg->fromid, "0", 64);
		strncpy(msg->fromname, "ConsoleAdmin", 64);
	}

	strncpy(msg->text, pszText, 1024);
	msg->next = NULL;

	NeoTFWriteMsg();
}

//-----------------------------------------------------------------------------
// NeoTFHasMsg @ 000897a0
//
// A NULL pEntity is the console administrator, whose messages are addressed
// to the literal string "0".
//-----------------------------------------------------------------------------
bool NeoTFHasMsg(edict_t *pEntity)
{
	ntfmsg_t *msg;
	int		 index;

	index = pEntity ? ENTINDEX(pEntity) : 0;

	for(msg = ntf_msglist; msg; msg = msg->next)
	{
		if(!strcmp(msg->to, "0"))
		{
			if(!pEntity)
				return true;
			continue;
		}

		if(pEntity)
		{
			if(!strcmp(msg->to, NTF_GetPlayerAuthID(pEntity)))
				return true;
			if(!strcmp(msg->to, NTF_PlayerIP[index]))
				return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// NeoTFNotifyMsg @ 00089900
//-----------------------------------------------------------------------------
void NeoTFNotifyMsg(edict_t *pEntity)
{
	if(pEntity)
	{
		NeoTFTalkEntity(pEntity, "> Someone has left you a private message.\n");
		NeoTFTalkEntity(pEntity, "> Type 'ntf_getmsg' in your console to retrieve it.\n");
		NeoTFLogTriggerCommand(pEntity, "ntf_has_message_waiting", pEntity);
	}
	else
	{
		UTIL_LogPrintf("[NEOTF] Console administrator has messages waiting!\n");
		UTIL_LogPrintf("[NEOTF] Type 'ntf_getmsg' in console to retrieve.\n");
	}
}

//-----------------------------------------------------------------------------
// NeoTFCheckForMsg @ 0008986c
//
// pEntity == NULL sweeps every connected player plus the console.
//-----------------------------------------------------------------------------
void NeoTFCheckForMsg(edict_t *pEntity)
{
	CBaseEntity *pCEntity;

	if(pEntity)
	{
		if(NeoTFHasMsg(pEntity))
			NeoTFNotifyMsg(pEntity);
		return;
	}

	pCEntity = NULL;
	while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "player")) != NULL)
	{
		if(NeoTFHasMsg(ENT(pCEntity->pev)))
			NeoTFNotifyMsg(ENT(pCEntity->pev));
	}

	if(NeoTFHasMsg(NULL))
		NeoTFNotifyMsg(NULL);
}

//-----------------------------------------------------------------------------
// NeoTFDumpMsg @ 00089b4c
//
// Console/admin listing of the whole queue. AUTH_SAY.
//-----------------------------------------------------------------------------
void NeoTFDumpMsg(edict_t *pEntity)
{
	ntfmsg_t *msg;
	char	 tString[2048];
	int		 i;

	if(pEntity)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_SAY))
			return;
		NeoTFLogTriggerCommand(pEntity, "ntf_dumpmsg", NULL);
	}

	if(!ntf_msglist)
	{
		NeoTFConsoleOutput(pEntity, "No messages in queue.\n");
		return;
	}

	i = 1;
	for(msg = ntf_msglist; msg; msg = msg->next)
	{
		sprintf(tString, "Msg #%d for <%s> from <%s><%s>: <%s>\n",
			i, msg->to, msg->fromname, msg->fromid, msg->text);
		NeoTFConsoleOutput(pEntity, tString);
		i++;
	}
}

//-----------------------------------------------------------------------------
// NeoTFDeleteMsg @ 00089c14
//
// iIndex != 0 deletes that 1-based slot directly (used by NeoTFGetMsg after
// it hands a message over). iIndex == 0 is the "ntf_deletemsg <msg#>" command
// path, which is AUTH_SAY.
//-----------------------------------------------------------------------------
void NeoTFDeleteMsg(edict_t *pEntity, int iIndex)
{
	ntfmsg_t *msg;
	ntfmsg_t *prev;
	int		 i;

	if(!iIndex)
	{
		if(pEntity)
		{
			if(!NeoTFIsAuthorized(pEntity, AUTH_SAY))
				return;
			NeoTFLogTriggerCommand(pEntity, "ntf_deletemsg", NULL);
		}

		if(Cmd_Argc() != 2)
		{
			NeoTFConsoleOutput(pEntity, "Usage: ntf_deletemsg <msg#>\n");
			NeoTFConsoleOutput(pEntity, "(Get msg# from ntf_dumpmsg)\n");
			return;
		}

		iIndex = strtol(Cmd_Argv(1), NULL, 10);

		if(!iIndex)
		{
			NeoTFConsoleOutput(pEntity, "Bad msg id.\n");
			NeoTFConsoleOutput(pEntity, "Usage: ntf_deletemsg <msg#>\n");
			return;
		}
	}

	i = 1;
	prev = ntf_msglist;
	for(msg = ntf_msglist; msg; msg = msg->next)
	{
		if(i == iIndex)
		{
			if(prev == msg)
				ntf_msglist = msg->next;
			else
				prev->next = msg->next;

			free(msg);
			NeoTFConsoleOutput(pEntity, "The selected message was deleted.\n");
			NeoTFWriteMsg();
			return;
		}
		prev = msg;
		i++;
	}

	NeoTFConsoleOutput(pEntity, "Couldn't find a message with the specified id.\n");
	NeoTFConsoleOutput(pEntity, "Use 'ntf_dumpmsg' for a list of messages.\n");
}

//-----------------------------------------------------------------------------
// NeoTFGetMsg @ 00089964
//
// Hands over every message addressed to this player (or, for a NULL pEntity,
// every message addressed to "0") and deletes each as it goes. Remembers who
// the last sender was so ntf_replymsg has a target.
//-----------------------------------------------------------------------------
void NeoTFGetMsg(edict_t *pEntity)
{
	ntfmsg_t	*msg;
	char		tString[2048];
	int			index;
	int			i;
	bool		bAny;

	if(pEntity)
		NeoTFLogTriggerCommand(pEntity, "ntf_retrieved_messages", NULL);

	index = pEntity ? ENTINDEX(pEntity) : 0;
	bAny = false;
	i = 1;
	msg = ntf_msglist;

	while(msg)
	{
		bool bMine = false;

		if(!pEntity)
			bMine = (strcmp(msg->to, "0") == 0);
		else
			bMine = (strcmp(msg->to, NTF_GetPlayerAuthID(pEntity)) == 0)
				 || (strcmp(msg->to, NTF_PlayerIP[index]) == 0);

		if(!bMine)
		{
			msg = msg->next;
			i++;
			continue;
		}

		sprintf(tString, "%s<%s>: %s\n", msg->fromname, msg->fromid, msg->text);

		if(!bAny)
		{
			bAny = true;
			NeoTFConsoleOutput(pEntity, "> Your messages:\n");
		}
		NeoTFConsoleOutput(pEntity, tString);

		strncpy(NTF_MsgReplyTo[index], msg->fromid, 64);

		NeoTFDeleteMsg(NULL, i);
		msg = ntf_msglist;
		i = 1;
	}

	if(bAny && pEntity)
	{
		NeoTFConsoleOutput(pEntity, "> Type 'ntf_replymsg' to reply.\n");
		NeoTFConsoleOutput(pEntity, "> If you want to reply, you must do it before the map changes.\n");
		NTF_MsgReceived[index] = true;
	}
}

//-----------------------------------------------------------------------------
// NeoTFReplyMsg @ 000896d8
//
// No auth check: you may only reply if you have actually received something.
//-----------------------------------------------------------------------------
void NeoTFReplyMsg(edict_t *pEntity)
{
	int index = ENTINDEX(pEntity);

	if(!NTF_MsgReceived[index])
	{
		NeoTFConsoleOutput(pEntity, "> You're not allowed to reply to messages unless you've received one.\n");
		return;
	}

	if(FStrEq(NTF_MsgReplyTo[index], ""))
	{
		NeoTFConsoleOutput(pEntity, "> You're not allowed to reply to messages unless you've received one.\n");
		return;
	}

	if(Cmd_Argc() != 2)
	{
		NeoTFConsoleOutput(pEntity, "Usage: ntf_replymsg \"<message>\"\n");
		return;
	}

	NeoTFStoreMsg(NTF_MsgReplyTo[index], Cmd_Argv(1), pEntity);
}

//-----------------------------------------------------------------------------
// NeoTFMsg @ 00089a5c
//
// "ntf_msg <id> <text>" -- leave a message for an offline (or online) player.
// AUTH_SAY. Read out of the disassembly; the previous body was INFERRED from
// the sibling ntf_deletemsg / ntf_replymsg handlers and was wrong three ways:
// the usage string omitted "wonid|", and the trailing "Message stored."
// output and NeoTFCheckForMsg call do not exist -- the function's whole call
// set is Cmd_Argc, Cmd_Argv, NeoTFConsoleOutput, NeoTFIsAuthorized,
// NeoTFLogTriggerCommand and NeoTFStoreMsg, and it is only 121 bytes.
//-----------------------------------------------------------------------------
void NeoTFMsg(edict_t *pEntity)
{
	if(pEntity)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_SAY))
			return;
		NeoTFLogTriggerCommand(pEntity, "ntf_msg", NULL);
	}

	if(Cmd_Argc() != 3)
	{
		NeoTFConsoleOutput(pEntity,
		                   "Usage: ntf_msg <wonid|steamid|ip> \"<message>\"\n");
		return;
	}

	NeoTFStoreMsg(Cmd_Argv(1), Cmd_Argv(2), pEntity);
}

//-----------------------------------------------------------------------------
// NTF_DevPSay @ 000b23f8
//
// "neotf_dev_psay <player> <text>". Dedicated servers only, and only for an
// auth id that appears in the dev-team table. No AUTH level is consulted.
//-----------------------------------------------------------------------------
void NTF_DevPSay(edict_t *pEntity)
{
	edict_t	*pTarget;
	char	tString[8192];
	char	tText[7168];

	if(FStrEq(STRING(pEntity->v.netname), ""))
		return;
	if(pEntity->free)
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return;
	if(!IS_DEDICATED_SERVER())
		return;
	if(!ComW("neotf_dev_psay") || Cmd_Argc() <= 2)
		return;
	if(FStrEq(Cmd_Argv(1), "") || FStrEq(Cmd_Argv(2), ""))
		return;

	if(NTF_GetDevIndex(NTF_GetPlayerAuthID(pEntity)) < 0)
	{
		NeoTFTalkEntity(pEntity, "ERROR: You are not Authorized for this.\n");
		return;
	}

	pTarget = UTIL_FindPlayer(Cmd_Argv(1));
	if(!pTarget || FStrEq(STRING(pTarget->v.netname), "") || NeoTFIsPlayerBot(pTarget))
		return;

	strncpy(tText, Cmd_Argv(2), 7167);
	tText[7167] = 0;

	tString[0] = 0;
	sprintf(tString, "[NEOTF|DEV-PRIV] %s: %s\n", STRING(pEntity->v.netname), tText);
	NeoTFLogCommand(pEntity, tString);
	NeoTFTalkEntity(pTarget, tString);

	tString[0] = 0;
	sprintf(tString, "[NEOTF|DEV] msg to %s: %s\n", STRING(pTarget->v.netname), tText);
	NeoTFTalkEntity(pEntity, tString);
}

//-----------------------------------------------------------------------------
// NTF_DevSSay @ 000b2230
//
// "neotf_dev_ssay <text>" -- server-wide dev broadcast.
//-----------------------------------------------------------------------------
void NTF_DevSSay(edict_t *pEntity)
{
	edict_t	*pPlayer;
	char	tString[8192];
	char	tText[7168];
	int		i;

	if(FStrEq(STRING(pEntity->v.netname), ""))
		return;
	if(pEntity->free)
		return;
	if(!FStrEq(STRING(pEntity->v.classname), "player"))
		return;
	if(!IS_DEDICATED_SERVER())
		return;
	if(!ComW("neotf_dev_ssay") || Cmd_Argc() <= 1)
		return;
	if(FStrEq(Cmd_Argv(1), ""))
		return;

	if(NTF_GetDevIndex(NTF_GetPlayerAuthID(pEntity)) < 0)
	{
		NeoTFTalkEntity(pEntity, "ERROR: You are not Authorized for this.\n");
		return;
	}

	strncpy(tText, Cmd_Argv(1), 7167);
	tText[7167] = 0;

	tString[0] = 0;
	sprintf(tString, "[NEOTF|DEV-SAY] %s: %s\n", STRING(pEntity->v.netname), tText);
	NeoTFLogCommand(pEntity, tString);

	for(i = 1; i <= gpGlobals->maxClients; i++)
	{
		pPlayer = INDEXENT(i);
		if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
			NeoTFTalkEntity(pPlayer, tString);
	}
}


//=============================================================================
//  ADMINCAM
//
//  neotf_admincam spawns an "ntf_admincam" -- an info_target renamed at
//  runtime -- parented to the watched player, and points the admin's view at
//  it with SET_VIEW. Its state lives entirely in entvars_t:
//
//    pev->owner    the admin watching                     (edict+536)
//    pev->euser1   the player being watched               (edict+788)
//    pev->iuser1   non-zero == self-destruct on next tick (edict+708)
//    pev->iuser2   HUD refresh counter, fires at 150      (edict+712)
//    pev->iuser3   view mode 0..3, bumped by togglecam    (edict+716)
//    pev->vuser1   the watched player's view_ofs at spawn (edict+740)
//    pev->health   1000000 sentinel; the Think kills the cam if it drops
//=============================================================================

//-----------------------------------------------------------------------------
// NeoTFActivateAdminCam @ 00110a50
//-----------------------------------------------------------------------------
void NeoTFActivateAdminCam(edict_t *pEntity, edict_t *pTarget)
{
	edict_t	*pEnt;

	if(!FStrEq(STRING(pTarget->v.classname), "player"))
		return;

	pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	m_DispatchSpawn(pEnt);

	pEnt->v.origin = pTarget->v.origin + pTarget->v.view_ofs;
	pEnt->v.vuser1 = pTarget->v.view_ofs;
	pEnt->v.angles = pTarget->v.angles;
	pEnt->v.velocity = pTarget->v.velocity;

	pEnt->v.takedamage = DAMAGE_NO;
	pEnt->v.health = 1000000;
	pEnt->v.solid = SOLID_NOT;
	pEnt->v.owner = pEntity;
	pEnt->v.euser1 = pTarget;
	pEnt->v.iuser1 = 0;
	pEnt->v.iuser2 = 150;		// fire the "Target: ..." HUD line immediately
	pEnt->v.iuser3 = 0;
	pEnt->v.movetype = MOVETYPE_NOCLIP;
	pEnt->v.classname = MAKE_STRING("ntf_admincam");
	pEnt->v.nextthink = gpGlobals->time;
	pEnt->v.renderamt = 0;
	pEnt->v.rendermode = kRenderTransColor;
	pEnt->v.renderfx = kRenderFxNone;

	SET_MODEL(pEnt, "models/nail.mdl");
	NEOFLAG(pEnt, 5);
	SET_VIEW(pEntity, pEnt);
}

//-----------------------------------------------------------------------------
// NeoTFAdminCamThink @ 00110c30
//
// Runs every frame. Returns true while the cam is alive, false on the tick it
// tears itself down (the NeoTF think dispatcher uses the same convention as
// NTF_TankThink / NTF_BarnacleThink).
//-----------------------------------------------------------------------------
bool NeoTFAdminCamThink(edict_t *pEntity)
{
	edict_t			*pTarget;
	edict_t			*pOwner;
	hudtextparms_t	tHud;
	Vector			vecView;
	Vector			vecOrigin;
	char			tView[128];
	char			tString[96];
	float			flYaw;
	int				iPitch;

	pTarget = pEntity->v.euser1;
	pOwner  = pEntity->v.owner;

	// One long short-circuited chain in the binary; the order is preserved
	// because the later tests dereference what the earlier ones validate.
	if(FNullEnt(pTarget) || pTarget->free
		|| FNullEnt(pOwner) || pOwner->free
		|| FStrEq(STRING(pTarget->v.netname), "")
		|| GETPLAYERUSERID(pTarget) == -1
		|| FStrEq(STRING(pOwner->v.netname), "")
		|| GETPLAYERUSERID(pOwner) == -1
		|| FStrEq(NeoTFGetTeamName(pTarget->v.team), "SPECTATOR")
		|| pTarget->v.playerclass <= 0
		|| pEntity->v.health <= 999990
		|| pEntity->v.iuser1
		|| pOwner->v.deadflag)
	{
		if(!FNullEnt(pOwner) && !pOwner->free)
		{
			if(EntBool[ENTINDEX(pOwner)].MenuB)
			{
				NeoTFClearMenu(pOwner);
				EntBool[ENTINDEX(pOwner)].MenuB = 0;
			}
			SET_VIEW(pOwner, pOwner);
		}
		pEntity->v.flags |= FL_KILLME;
		return false;
	}

	if(pEntity->v.angles.y >= 360)
		pEntity->v.angles.y -= 360;
	if(pEntity->v.angles.y < 0)
		pEntity->v.angles.y += 360;

	// NOTE: neither of these is initialised in the binary. A yaw of exactly
	// -178, or an iuser3 above 3, leaves both reading uninitialised stack.
	// Zeroed here.
	vecView = g_vecZero;
	tView[0] = 0;

	if(!pEntity->v.iuser3)
	{
		strcpy(tView, "View: Eye level");

		// The eye-level offset is picked off the WATCHED PLAYER'S YAW
		// (pev->angles.y), not their pitch. Evidently intended: v_angle.x --
		// the four thresholds (0 / 90 / -90 / -178) are pitch ranges.
		flYaw = pTarget->v.angles.y;

		if(flYaw > 0)
		{
			if(flYaw < 90)
				vecView = pEntity->v.vuser1 + Vector(0, 8, 0);
			else
				vecView = pEntity->v.vuser1 + Vector(0, 16, 0);
		}
		if(flYaw > -178 && flYaw < 0)
		{
			if(flYaw > -90)
				vecView = pEntity->v.vuser1 - Vector(0, 8, 0);
			else
				vecView = pEntity->v.vuser1 - Vector(0, 16, 0);
		}
		if(flYaw == 0 || flYaw < -178)
			vecView = pEntity->v.vuser1;
	}

	switch(pEntity->v.iuser3)
	{
	case 1:
		vecView = Vector(0, 0, 108);
		strcpy(tView, "View: Overhead");
		break;
	case 2:
		vecView = g_vecZero;
		strcpy(tView, "View: Player Origin");
		break;
	case 3:
		vecView = Vector(0, pTarget->v.angles.y < 0 ? 32 : -32, 56);
		strcpy(tView, "View: 3rd Person");
		break;
	default:
		if(pEntity->v.iuser3 > 3)
			pEntity->v.iuser3 = 0;
		break;
	}

	if(pTarget->v.flags & FL_DUCKING)
	{
		vecOrigin = pTarget->v.origin;
		UTIL_SetOrigin(&pEntity->v, vecOrigin);
		strcpy(tView, "View: Player Ducking");
	}
	else
	{
		vecOrigin = pTarget->v.origin + vecView;
		UTIL_SetOrigin(&pEntity->v, vecOrigin);
	}

	if(UTIL_PointContents(pEntity->v.origin) == CONTENTS_SOLID
		|| UTIL_PointContents(pEntity->v.origin) == CONTENTS_SKY)
	{
		pEntity->v.origin.x = pTarget->v.origin.x;
		pEntity->v.origin.y = pTarget->v.origin.y;
		pEntity->v.origin.z = pTarget->v.origin.z + 40;
	}

	if(pEntity->v.iuser2 == 150)
	{
		tString[0] = 0;
		sprintf(tString, "Target: %s.\n", STRING(pTarget->v.netname));
		ClientPrint(&pOwner->v, HUD_PRINTCENTER, tString);
		pEntity->v.iuser2 = 0;

		tHud.x = 0.25;
		tHud.y = -1;
		tHud.effect = 0;
		tHud.r1 = 255; tHud.g1 = 255; tHud.b1 = 255; tHud.a1 = 50;
		tHud.r2 = 255; tHud.g2 = 255; tHud.b2 = 0;   tHud.a2 = 50;
		tHud.fadeinTime = 0.15f;
		tHud.fadeoutTime = 0.15f;
		tHud.holdTime = 1;
		tHud.fxTime = 0;
		tHud.channel = 1;
		UTIL_HudMessage(CBaseEntity::Instance(pOwner), tHud, tView);
	}
	else
	{
		pEntity->v.iuser2++;
	}

	pEntity->v.v_angle = pTarget->v.v_angle;
	pEntity->v.angles = pTarget->v.v_angle;

	if(pEntity->v.iuser3 == 1 && !(pTarget->v.flags & FL_DUCKING))
	{
		iPitch = (int)(pOwner->v.angles.x * 25);
		if(iPitch < 0)
			iPitch = 0;
		if(iPitch > 85)
			iPitch = 85;
		pEntity->v.angles.x = (float)iPitch;
	}

	UTIL_MakeVectors(pEntity->v.angles);
	pEntity->v.velocity = pTarget->v.velocity;
	pEntity->v.nextthink = gpGlobals->time;
	return true;
}

//-----------------------------------------------------------------------------
// neotf_admincam <player> / togglecam / neotf_admincamoff
//
// Lifted out of NeoTFClientCommand @ 000f6648 (+0x8918 .. +0x8ac1), where they
// sit immediately before the neotf_cvar block that is already
// NeoTF_AdminCvarCommand() here. Call this from NeoTFClientCommand.
//
// NOT PORTED from the same function: the "menuselect" arm that also drives
// pev->iuser3 when the admin picks a view off the admincam menu. It belongs
// to the menu subsystem, not to this one.
//-----------------------------------------------------------------------------
int NeoTF_AdminCamCommand(edict_t *pEntity)
{
	edict_t		*pTarget;
	CBaseEntity	*pCEnt;

	if(ComW("neotf_admincam") && Cmd_Argc() == 2 && (Features2 & FEAT2_ADMINTOOLS))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(pTarget && IsAlive(pTarget)
			&& !UTIL_FindEntityByOwner(pEntity, 0, "ntf_reconremote")
			&& !UTIL_FindEntityByOwner(pEntity, 0, "ntf_remote")
			&& !UTIL_FindEntityByOwner(pEntity, 0, "ntf_elvis")
			&& !UTIL_FindEntityByOwner(pEntity, 0, "massive_anal_enlargement"))
		{
			if(UTIL_FindEntityByOwner(pEntity, 0, "ntf_admincam"))
			{
				ClientPrint(&pEntity->v, HUD_PRINTTALK,
					"> You already have an active admincam..deactivating it!!.\n");
				NeoTFExecClientCommand(pEntity, "neotf_admincamoff;");
			}
			else
			{
				NeoTFLogTriggerCommand(pEntity, "neotf_admincam", pTarget);
				NeoTFActivateAdminCam(pEntity, pTarget);
			}
		}
		return 1;
	}

	if(ComW("togglecam") && Cmd_Argc() == 1 && (Features2 & FEAT2_ADMINTOOLS))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		if(pEntity && IsAlive(pEntity))
		{
			// The binary calls the CBaseEntity * overload here
			// (UTIL_FindEntityByClassname__FP11CBaseEntityPCc) and reaches
			// the fields through pev: pev+408 is owner, pev+588 is iuser3.
			pCEnt = NULL;
			while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_admincam")) != NULL)
			{
				if(pCEnt->pev->owner == pEntity)
					pCEnt->pev->iuser3++;
			}
		}
		return 1;
	}

	if(ComW("neotf_admincamoff"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		if(pEntity && IsAlive(pEntity))
			UTIL_KillEntityByOwner(pEntity, 0, "ntf_admincam");
		return 1;
	}

	return 0;
}


//-----------------------------------------------------------------------------
// The private-message command arm of NeoTFClientCommand @ 000f6648.
//
//   ntf_msg       @ 000F8BE4 -> NeoTFMsg          @ 000F8BFD
//   ntf_getmsg    @ 000F8C15 -> NeoTFGetMsg       @ 000F8C2E
//   ntf_dumpmsg   @ 000F8C46 -> NeoTFDumpMsg      @ 000F8C5F
//   ntf_deletemsg @ 000F8C77 -> NeoTFDeleteMsg(pEntity, 0) @ 000F8C92
//   ntf_replymsg  @ 000FF8CAA-> NeoTFReplyMsg     @ 000F8CC3
//   ntf_reload    @ 000FF9A4 -> NeoTFIsAuthorized(AUTH_DEVSTUFF) then NeoTFReload
//
// None of the five message commands is authorised -- the messaging system
// gates itself on the sender's auth id inside NeoTFStoreMsg. Only ntf_reload
// takes a check.
//
// NOTE ntf_deletemsg passes a literal 0 as the index; NeoTFDeleteMsg reads the
// real one out of Cmd_Argv(1) itself. Reproduced.
//
// The binary runs these arms inline; they are lifted out here for the same
// reason NeoTF_AdminCvarCommand and NeoTF_AdminCamCommand are. Returns 1 when
// the command word was one of these.
//-----------------------------------------------------------------------------
int NeoTF_AdminMsgCommand(edict_t *pEntity)
{
	char	tString[256];

	if(ComW("ntf_msg"))			{ NeoTFMsg(pEntity);			return 1; }
	if(ComW("ntf_getmsg"))		{ NeoTFGetMsg(pEntity);			return 1; }
	if(ComW("ntf_dumpmsg"))		{ NeoTFDumpMsg(pEntity);		return 1; }
	if(ComW("ntf_deletemsg"))	{ NeoTFDeleteMsg(pEntity, 0);	return 1; }
	if(ComW("ntf_replymsg"))	{ NeoTFReplyMsg(pEntity);		return 1; }

	if(ComW("ntf_reload"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 0;
		NeoTFLogCommand(pEntity, "ntf_reload");
		NeoTFReload();
		return 1;
	}

	// ntf_version, throttled to one line per second per player through
	// EntTimes[].NextTalk -- the same slot NeoTFNoSpamTalkEntity uses.
	if(ComW("ntf_version"))
	{
		if(pEntity->free)
			return 0;
		if(EntTimes[ENTINDEX(pEntity)].NextTalk >= gpGlobals->time)
			return 1;

		sprintf(tString, "NeoTF version %s\n", "1.9.0");
		ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
		EntTimes[ENTINDEX(pEntity)].NextTalk = gpGlobals->time + 1;
		return 1;
	}

	// The four single-call arms from pseudo lines 1425..1440. All four
	// callees are still unported; the dispatch is wired anyway so that
	// linkcheck.bat names them for whoever owns them.
	if(ComW("ud"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 0;
		// MISSING CALLEE: NeoTFUndisguiseSpy -- specials subsystem.
		NeoTFUndisguiseSpy(pEntity);
		return 1;
	}

	if(ComW("dumpme"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 0;
		// MISSING CALLEE: UTIL_DumpEntity -- util subsystem.
		UTIL_DumpEntity(pEntity, 0);
		return 1;
	}

	// MISSING CALLEE: NeoTFWelcomeMsg -- no owner assigned yet.
	if(ComW("ntf_welcome"))	{ NeoTFWelcomeMsg(pEntity);	return 1; }

	// MISSING CALLEE: NeoTFBuildTime @ 001118ac -- declared in ntf_specials.h.
	if(ComW("ntf_build"))	{ NeoTFBuildTime(pEntity);	return 1; }

	return 0;
}

//-----------------------------------------------------------------------------
// menuselect -- the ADMINCAM half, pseudo line 802 of NeoTFClientCommand
// @ 000f6648.
//
// !!! THERE ARE TWO menuselect BLOCKS IN NeoTFClientCommand. !!!
//
//   pseudo 570 / 0x000F68D0   gate byte_27D462[19*i + 2]  -> the nine
//                             per-class action menus (NeoTF_ClassMenuSelect).
//   pseudo 803 / 0x000F6FF0   gate byte_27D462[19*i + 3]  -> this one, the
//                             admincam view switch.
//
// MIND THE INDEX BASE. `byte_27D462` is EntBool + 2, so an index into it is
// TWO LESS than the struct field offset:
//
//   byte_27D462[19*i + 2]  ->  EntBool[i] field +4   == MenuA
//   byte_27D462[19*i + 3]  ->  EntBool[i] field +5   == MenuB
//   byte_27D462[19*i + 10] ->  EntBool[i] field +12  == SnarkCamOn
//
// Never write these as "EntBool +2" / "EntBool +3" in prose -- EntBool +3 is
// a real and different field (DoneRespawnReset), so that notation produces an
// off-by-two. The two blocks are otherwise identical in shape, and a
// cross-applied gate silently swaps the class menu for the camera menu.
//
// This is the other half of the view-mode switch NeoTFAdminCamThink already
// implements: iuser3 0=eye level, 1=overhead, 2=player origin, 3=third
// person; slot 5 just increments it (the Think wraps anything above 3 back to
// 0) and slot 6 kills the cam by dropping its health.
//
// The binary uses the CBaseEntity * overload of UTIL_FindEntityByClassname
// here -- the double-deref `*(_DWORD *)x + 408` is a pev offset (owner), not
// an edict one. Same trap as togglecam.
//
// NOTE the walk `return 1`s on the FIRST admincam not owned by this player
// rather than skipping it, so another admin's cam earlier in the entity list
// blocks your own menu. Reproduced.
//-----------------------------------------------------------------------------
int NeoTF_AdminCamMenuSelect(edict_t *pEntity)
{
	CBaseEntity	*pCEnt;

	if(!ComW("menuselect") || !EntBool[ENTINDEX(pEntity)].MenuB)
		return 0;

	pCEnt = NULL;
	while((pCEnt = UTIL_FindEntityByClassname(pCEnt, "ntf_admincam")) != NULL)
	{
		if(pCEnt->pev->owner != pEntity)
			return 1;

		if(FStrEq(Cmd_Argv(1), "1"))
			pCEnt->pev->iuser3 = 0;
		else if(FStrEq(Cmd_Argv(1), "2"))
			pCEnt->pev->iuser3 = 1;
		else if(FStrEq(Cmd_Argv(1), "3"))
			pCEnt->pev->iuser3 = 2;
		else if(FStrEq(Cmd_Argv(1), "4"))
			pCEnt->pev->iuser3 = 3;
		else if(FStrEq(Cmd_Argv(1), "5"))
			pCEnt->pev->iuser3++;
		else if(FStrEq(Cmd_Argv(1), "6"))
			pCEnt->pev->health = -1;	// NeoTFAdminCamThink tears it down
		else
			return 1;

		NeoTFClearMenu(pEntity);
		EntBool[ENTINDEX(pEntity)].MenuB = 0;
	}

	return 0;
}

//-----------------------------------------------------------------------------
// menuselect -- the PER-CLASS half, pseudo 570 / 0x000F68D0.
//
// Gate is EntBool[i].MenuA (see the index-base note above). Every arm is the
// same shape: pick a console command from (slot, playerclass) and re-issue it
// through NeoTFExecClientCommand, then close the menu. The binary spells this
// out as a nest of strcmp/switch that reaches nineteen shared labels; it is a
// mapping table and is encoded as one here, which is also far easier to check
// against the listing than nine transcriptions.
//
// Slot 0 is the soldier's tenth entry -- NeoTFShowMenu's 511 mask covers 1..9,
// so "0" is only reachable by typing menuselect 0 by hand. Reproduced.
//
// Everything not in the table returns 1 without closing the menu.
//-----------------------------------------------------------------------------
typedef struct
{
	char	*pszSlot;
	int		iClass;
	char	*pszCmd;
} ntfmenusel_t;

static const ntfmenusel_t g_MenuSelect[] =
{
	{ "1", CLASS_SCOUT,    "radar;"         },
	{ "1", CLASS_SNIPER,   "buildspecial;"  },
	{ "1", CLASS_SOLDIER,  "buildspecial;"  },
	{ "1", CLASS_HWGUY,    "buildspecial;"  },
	{ "1", CLASS_DEMOMAN,  "_special2;"     },
	{ "1", CLASS_MEDIC,    "_special2;"     },
	{ "1", CLASS_PYRO,     "_special2;"     },
	{ "1", CLASS_SPY,      "_special2;"     },
	{ "1", CLASS_ENGINEER, "_special2;"     },

	{ "2", CLASS_SCOUT,    "_special2;"     },
	// CLASS_SNIPER slot 2 is special-cased below (laserrocket + guard).
	{ "2", CLASS_SOLDIER,  "detspecial2;"   },
	{ "2", CLASS_DEMOMAN,  "buildspecial2;" },
	{ "2", CLASS_MEDIC,    "detspecial;"    },
	{ "2", CLASS_HWGUY,    "detspecial;"    },
	{ "2", CLASS_PYRO,     "buildspecial2;" },
	{ "2", CLASS_SPY,      "buildspecial2;" },
	{ "2", CLASS_ENGINEER, "_special2;"     },

	{ "3", CLASS_SCOUT,    "buildspecial;"  },
	{ "3", CLASS_SNIPER,   "buildspecial2;" },
	{ "3", CLASS_SOLDIER,  "_special2;"     },
	{ "3", CLASS_DEMOMAN,  "detspecial;"    },
	{ "3", CLASS_SPY,      "detspecial;"    },
	{ "3", CLASS_MEDIC,    "buildspecial2;" },
	{ "3", CLASS_HWGUY,    "buildspecial2;" },
	{ "3", CLASS_PYRO,     "mortar;"        },
	{ "3", CLASS_ENGINEER, "buildspecial2;" },

	{ "4", CLASS_SCOUT,    "detspecial;"    },
	{ "4", CLASS_SNIPER,   "detspecial;"    },
	{ "4", CLASS_SOLDIER,  "detspecial;"    },
	{ "4", CLASS_ENGINEER, "detspecial;"    },
	{ "4", CLASS_DEMOMAN,  "saberdisc;"     },
	{ "4", CLASS_MEDIC,    "detspecial2;"   },
	{ "4", CLASS_HWGUY,    "detspecial2;"   },
	{ "4", CLASS_PYRO,     "detmarker;"     },

	{ "5", CLASS_SCOUT,    "mortar;"        },
	{ "5", CLASS_DEMOMAN,  "mortar;"        },
	{ "5", CLASS_MEDIC,    "mortar;"        },
	{ "5", CLASS_SNIPER,   "detspecial2;"   },
	{ "5", CLASS_SOLDIER,  "buildspecial2;" },
	{ "5", CLASS_HWGUY,    "_special2;"     },
	{ "5", CLASS_ENGINEER, "detspecial2;"   },

	{ "6", CLASS_SCOUT,    "detmarker;"     },
	{ "6", CLASS_DEMOMAN,  "detmarker;"     },
	{ "6", CLASS_MEDIC,    "detmarker;"     },
	{ "6", CLASS_SNIPER,   "+gren2;wait;wait;throwgren;" },
	// CLASS_SOLDIER and CLASS_ENGINEER slot 6 are the say_team help lines.

	// Slots 7..9 and 0 are soldier-only and additionally require a live
	// ntf_reconremote; handled below.
	{ NULL, 0, NULL }
};

int NeoTF_ClassMenuSelect(edict_t *pEntity)
{
	char	tString[512];
	char	tArea[256];
	char	*pszFmt;
	int		i;
	int		iArea;

	if(!ComW("menuselect") || !EntBool[ENTINDEX(pEntity)].MenuA)
		return 0;

	// ---- sniper slot 2: refuses without an AM launcher already built ----
	if(FStrEq(Cmd_Argv(1), "2") && pEntity->v.playerclass == CLASS_SNIPER)
	{
		if(!UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER_EUSER1, "ntf_amlauncher"))
		{
			ClientPrint(&pEntity->v, HUD_PRINTTALK,
				"> Build an Anti-missile launcher first!\n");
			NeoTFClearMenu(pEntity);
			EntBool[ENTINDEX(pEntity)].MenuA = 0;
			return 0;		// falls through to the rest of ClientCommand
		}
		NeoTFExecClientCommand(pEntity, "laserrocket;");
		NeoTFClearMenu(pEntity);
		EntBool[ENTINDEX(pEntity)].MenuA = 0;
		return 1;
	}

	// ---- soldier/engineer slot 6: an area-tagged say_team call for help ----
	if(FStrEq(Cmd_Argv(1), "6")
		&& (pEntity->v.playerclass == CLASS_SOLDIER
			|| pEntity->v.playerclass == CLASS_ENGINEER))
	{
		tString[0] = 0;
		tArea[0] = 0;

		iArea = AreaInsideClosest(pEntity);
		if(iArea == -1)
			strcpy(tArea, "unknown location");
		else
			strcpy(tArea, NeoTFGetAreaByTeam(pEntity->v.team, iArea));

		if(pEntity->v.playerclass == CLASS_ENGINEER)
			pszFmt = "say_team [Engineer]: HELP! Need a MultiGun Upgrade %s;";
		else
			pszFmt = "say_team [Soldier]: HELP! Need Engineer for SAM Upgrade %s;";

		sprintf(tString, pszFmt, tArea);
		NeoTFExecClientCommand(pEntity, tString);
		NeoTFClearMenu(pEntity);
		EntBool[ENTINDEX(pEntity)].MenuA = 0;
		return 1;
	}

	// ---- soldier remote-control slots, all gated on a live recon remote ----
	if(FStrEq(Cmd_Argv(1), "7") || FStrEq(Cmd_Argv(1), "8")
		|| FStrEq(Cmd_Argv(1), "9") || FStrEq(Cmd_Argv(1), "0"))
	{
		if(pEntity->v.playerclass != CLASS_SOLDIER
			|| !UTIL_FindEntityByOwner(pEntity, REMOVE_BY_OWNER, "ntf_reconremote"))
			return 1;

		if(FStrEq(Cmd_Argv(1), "7"))		NeoTFExecClientCommand(pEntity, "togglehover;");
		else if(FStrEq(Cmd_Argv(1), "8"))	NeoTFExecClientCommand(pEntity, "toggleview;");
		else if(FStrEq(Cmd_Argv(1), "9"))	NeoTFExecClientCommand(pEntity, "toggleboost;");
		else								NeoTFExecClientCommand(pEntity, "hellfire;");

		NeoTFClearMenu(pEntity);
		EntBool[ENTINDEX(pEntity)].MenuA = 0;
		return 1;
	}

	// ---- the table ----
	for(i = 0; g_MenuSelect[i].pszSlot; i++)
	{
		if(!FStrEq(Cmd_Argv(1), g_MenuSelect[i].pszSlot))
			continue;
		if(pEntity->v.playerclass != g_MenuSelect[i].iClass)
			continue;

		NeoTFExecClientCommand(pEntity, g_MenuSelect[i].pszCmd);
		NeoTFClearMenu(pEntity);
		EntBool[ENTINDEX(pEntity)].MenuA = 0;
		return 1;
	}

	return 1;
}

//-----------------------------------------------------------------------------
// The caged-player command trap, pseudo lines 1035..1175 of
// NeoTFClientCommand @ 000f6648.
//
// Gate: EntTimes[i].LlamaTime != 0, i.e. the player is currently caged.
//
// Every "do something clever" command word is listed here, and if
// ntf_cage_cmdkill is set, issuing ANY of them kills the caged player instead
// of running it. If the cvar is clear the command is still swallowed, but the
// player is told so instead of being killed (000f8088).
//
// THIS IS WHY several words -- voxtime, neotime, togglemenu, specialmenu,
// tele, warpjump, radar, toggleview, togglehover, toggleboost, remote,
// freeze, shield and the rest -- appear TWICE in NeoTFClientCommand. This
// occurrence is the trap, not the command body. Anyone meeting this list
// first will misread it as the implementation.
//
// Returns 1 for any word in the table -- both arms at 000f8083 and 000f8094
// reach the same "mov eax,1" at 000f7235 -- and 0 only when the player is not
// caged or the word is not in the table.
//-----------------------------------------------------------------------------
static char *g_szCagedKillCmds[] =
{
	"+gren1", "+gren2", "primeone", "primetwo", "special",
	"+det5", "+det20", "+det50", "-gren1", "detsentry", "detdispenser",
	"remote", "laserrocket", "freeze", "detspecial", "detspecial2",
	"buildamlauncher", "buildspecial", "buildspecial2", "_special2",
	"senmine", "shield", "bouncepad", "shadowring", "samlauncher",
	"hellfire", "toggleview", "togglehover", "toggleboost", "hoverboard",
	"snark", "saberdisc", "shuriken", "ladder", "mortar", "marker",
	"detmarker", "mortarfire", "mortarstrike", "voxtime", "neotime",
	"togglemenu", "specialmenu", "tele", "warpjump", "radar",
	NULL
};

int NeoTF_CagedCommandKill(edict_t *pEntity)
{
	int	i;

	// "remote" is listed twice in the binary's chain; harmless, and kept
	// out of the table here because a duplicate would change nothing.
	if(EntTimes[ENTINDEX(pEntity)].LlamaTime == 0)
		return 0;

	for(i = 0; g_szCagedKillCmds[i]; i++)
	{
		if(!ComW(g_szCagedKillCmds[i]))
			continue;

		if(CVAR_GET_FLOAT("ntf_cage_cmdkill"))
		{
			NeoTFExecClientCommand(pEntity, "kill;");	// 000f807e
			return 1;
		}
		NeoTFNoSpamTalkEntity(pEntity, "> Your Command was blocked.\n");	// 000f8094
		return 1;
	}

	return 0;
}


//=============================================================================
//  NTF_MP3Playlist @ 00115ee0
//
//  neotf_mp3_playlist. Builds the 27-track Half-Life CD playlist into one
//  1536-byte buffer and pushes it to the issuing player's MOTD panel in
//  <= 60-character chunks, then reloads the real MOTD behind it. Throttled to
//  one use every three seconds per player through EntTimes[].LastMP3.
//=============================================================================
int NTF_MP3Playlist(edict_t *pEntity)
{
	char	tPlaylist[1536];
	char	tChunk[64];
	char	tLine[64];
	char	*p;
	int		iSent;
	int		i;

	if(!ComW("neotf_mp3_playlist") || Cmd_Argc() != 1)
		return 0;
	if(EntTimes[ENTINDEX(pEntity)].LastMP3 >= gpGlobals->time)
		return 0;
	if(NeoTFIsPlayerBot(pEntity))
		return 0;

	NeoTFLogCommand(pEntity, "neotf_mp3_playlist");

	tPlaylist[0] = 0;
	strcat(tPlaylist, "Half-Life Audio Track Playlist.\n");
	strcat(tPlaylist, "Track 0: Stop MP3 Player\n");

	for(i = 1; i <= 27; i++)
	{
		tLine[0] = 0;
		_snprintf(tLine, 0x3B, "Track %d: \"%s\"\n", i, szMP3List[2 * i - 1]);
		strcat(tPlaylist, tLine);
	}

	// Standard HL MOTD paging loop.
	iSent = 0;
	p = tPlaylist;
	if(tPlaylist[0])
	{
		do
		{
			if(strlen(p) > 0x3B)
			{
				strncpy(tChunk, p, 0x3C);
				tChunk[0x3C] = 0;
			}
			else
			{
				strcpy(tChunk, p);
			}

			iSent += strlen(tChunk);
			if(iSent > 1535)
				*p = 0;
			else
				p = tPlaylist + iSent;

			MESSAGE_BEGIN(MSG_ONE, ntfMsgIdMOTD, NULL, pEntity);
				WRITE_BYTE(*p == 0);
				WRITE_STRING(tChunk);
			MESSAGE_END();
		}
		while(p && *p && iSent <= 1535);
	}

	// BUG (reproduced): FREE_FILE is the engine's COM_FreeFile, and
	// tPlaylist is a stack buffer -- this is a free() of a stack address.
	// Evidently intended: nothing at all. The paging loop was copied from
	// the MOTD reader, which really does LOAD_FILE_FOR_ME the text first.
	FREE_FILE(tPlaylist);

	NeoTFReloadMOTD(pEntity);
	EntTimes[ENTINDEX(pEntity)].LastMP3 = gpGlobals->time + 3;
	return 1;
}


//=============================================================================
//  neotf_triggerhurt / neotf_set_triggerhurt damage-type words.
//
//  The binary spells the same eleven-way strcmp chain out twice (once against
//  Cmd_Argv(2) inside neotf_triggerhurt @ 0a8569, once against Cmd_Argv(1)
//  inside neotf_set_triggerhurt @ 0a8a37). It is factored out here; the values
//  and the "anything unrecognised, including the documented word 'generic',
//  maps to 0" fallthrough are unchanged.
//=============================================================================
static int NTF_TriggerHurtDamageType(const char *pszType)
{
	if(FStrEq(pszType, "burn"))			return DMG_BURN;
	if(FStrEq(pszType, "freeze"))		return DMG_FREEZE;
	if(FStrEq(pszType, "shock"))		return DMG_SHOCK;
	if(FStrEq(pszType, "sonic"))		return DMG_SONIC;
	if(FStrEq(pszType, "drown"))		return DMG_DROWN;
	if(FStrEq(pszType, "nervegas"))		return DMG_NERVEGAS;
	if(FStrEq(pszType, "poison"))		return DMG_POISON;
	if(FStrEq(pszType, "radiation"))	return DMG_RADIATION;
	if(FStrEq(pszType, "acid"))			return DMG_ACID;
	if(FStrEq(pszType, "caltrop"))		return 0x40000000;	// TFC DMG_CALTROP
	if(FStrEq(pszType, "halluc"))		return 0x80000000;	// TFC DMG_HALLUC

	// The "generic" arm is real source: 000a88d0 and 000a8ca0 still issue the
	// strcmp against Cmd_Argv(2) / Cmd_Argv(1). gcc then folded the arm into
	// the fallthrough (000a88de / 000a8cae zero eax whatever strcmp returned)
	// because both yield the same value, so keeping it costs nothing and is
	// what was written.
	if(FStrEq(pszType, "generic"))		return 0;

	// Every unrecognised word lands here too.
	return 0;
}


//=============================================================================
//  neotf_kill_* / neotf_killall_* -- the entity removal family.
//
//  In the binary these are 21 pairs of near-identical if-blocks spread through
//  NeoTF_AdminCommands (@ 0009dd3c) next to the spawn command for the matching
//  entity, plus one pair each in NeoTFDiscoBall / NeoTFDiscoBall2. They are
//  re-encoded as a table here; the behaviour is identical.
//
//  Every "kill" is NTF_RemoveEntByOwner (only what THIS admin spawned) and
//  every "killall" is NTF_RemoveEnt (every neotf-owned instance in the map).
//  Both require Cmd_Argc() == 1.
//=============================================================================
typedef struct ntfremove_s
{
	// Not const: NTF_RemoveEnt / NTF_RemoveEntByOwner take char *, per their
	// shipped manglings __FP7edict_sPcT1 / __FP7edict_sPcT1i.
	char		*pszKill;
	char		*pszKillAll;
	char		*pszEntity;
	int			iOwnerMode;
	int			iAuth;
} ntfremove_t;

static const ntfremove_t g_NTFRemoveCmds[] =
{
	// kill command               killall command                 entity                       mode                   auth          binary
	{ "neotf_kill_button",     "neotf_killall_button",     "func_button",               REMOVE_BY_EUSER1, AUTH_MAPENT }, // 2364/2371
	{ "neotf_kill_cycler",     "neotf_killall_cycler",     "cycler",                    REMOVE_BY_EUSER1, AUTH_MAPENT }, // 2444/2451
	{ "neotf_kill_xentree",    "neotf_killall_xentree",    "xen_tree",                  REMOVE_BY_EUSER1, AUTH_MAPENT }, // 2539/2546
	{ "neotf_kill_barnacle",   "neotf_killall_barnacle",   "ntf_monster_barnacle",      REMOVE_BY_EUSER1, AUTH_MAPENT }, // 2697/2704
	{ "neotf_kill_tentacle",   "neotf_killall_tentacle",   "ntf_monster_tentacle",      REMOVE_BY_EUSER1, AUTH_MAPENT }, // 2957/2964
	{ "neotf_kill_tanklaser",  "neotf_killall_tanklaser",  "ntf_tanklaser",             REMOVE_BY_EUSER2, AUTH_MAPENT }, // 3054/3061
	{ "neotf_kill_tank",       "neotf_killall_tank",       "ntf_tank",                  REMOVE_BY_EUSER2, AUTH_MAPENT }, // 3158/3165
	{ "neotf_kill_itemweapon", "neotf_killall_itemweapon", "ntf_item_weapon",           REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3272/3279
	{ "neotf_kill_weaponbox",  "neotf_killall_weaponbox",  "ntf_item_weaponbox",        REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3394/3401
	{ "neotf_kill_quad",       "neotf_killall_quad",       "ntf_item_quad",             REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3518/3525
	{ "neotf_kill_invul",      "neotf_killall_invul",      "ntf_item_invul",            REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3643/3650
	{ "neotf_kill_antidote",   "neotf_killall_antidote",   "ntf_item_antidote",         REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3773/3780
	{ "neotf_kill_invis",      "neotf_killall_invis",      "ntf_item_invis",            REMOVE_BY_EUSER1, AUTH_MAPENT }, // 3900/3907
	{ "neotf_kill_airtank",    "neotf_killall_airtank",    "ntf_item_airtank",          REMOVE_BY_EUSER1, AUTH_MAPENT }, // 4030/4037
	{ "neotf_kill_speedball",  "neotf_killall_speedball",  "ntf_speedball",             REMOVE_BY_EUSER1, AUTH_MAPENT }, // 4147/4154
	{ "neotf_kill_triggerhurt","neotf_killall_triggerhurt","trigger_hurt",              REMOVE_BY_EUSER1, AUTH_MAPENT }, // 4425/4432
	{ "neotf_kill_ammopack",   "neotf_killall_ammopack",   "ntf_ammopack",              REMOVE_BY_EUSER1, AUTH_MAPENT }, // 4602/4609
	{ "neotf_kill_teleport",   "neotf_killall_teleport",   "info_teleport_destination", REMOVE_BY_EUSER1, AUTH_MAPENT }, // 4725/4732
	{ "neotf_kill_makelight",  "neotf_killall_makelight",  "ntf_light",                 REMOVE_BY_EUSER1, AUTH_FUN    }, // 5156/5163
	{ "neotf_kill_discoball",  "neotf_killall_discoball",  "ntf_discoball",             REMOVE_BY_EUSER1, AUTH_FUN    }, // NeoTFDiscoBall
	{ "neotf_kill_discoball2", "neotf_killall_discoball2", "ntf_discoball2",            REMOVE_BY_EUSER1, AUTH_FUN    }, // NeoTFDiscoBall2
	{ NULL, NULL, NULL, 0, 0 }
};

static bool NTF_AdminRemoveCommands(edict_t *pEntity)
{
	int i;

	if(Cmd_Argc() != 1)
		return false;

	for(i = 0; g_NTFRemoveCmds[i].pszKill; i++)
	{
		if(ComW(g_NTFRemoveCmds[i].pszKill))
		{
			if(!NeoTFIsAuthorized(pEntity, g_NTFRemoveCmds[i].iAuth))
				return true;
			NTF_RemoveEntByOwner(pEntity, g_NTFRemoveCmds[i].pszEntity,
				g_NTFRemoveCmds[i].pszKill, g_NTFRemoveCmds[i].iOwnerMode);
			return true;
		}

		if(ComW(g_NTFRemoveCmds[i].pszKillAll))
		{
			if(!NeoTFIsAuthorized(pEntity, g_NTFRemoveCmds[i].iAuth))
				return true;
			NTF_RemoveEnt(pEntity, g_NTFRemoveCmds[i].pszEntity, g_NTFRemoveCmds[i].pszKillAll);
			return true;
		}
	}

	return false;
}


//=============================================================================
//  MAP-ENTITY SPAWN ARMS OF NeoTF_AdminCommands
//
//  The eight "place an item in front of me" arms of NeoTF_AdminCommands are
//  straight-line copies of one another in the binary (000a4a9e .. 000a85a0),
//  differing only in a handful of constants, so the shared parts live here.
//  Every VA quoted is from the ntf_item_quad arm @ 000a593e unless said
//  otherwise; the other arms hit the same instruction sequence at their own
//  addresses.
//
//  The shared shape is:
//     1. walk the entity list and count how many of this item exist, and how
//        many of those belong to the calling admin;
//     2. refuse on either count;
//     3. trace 64 units along the admin's flattened view forward and require
//        both a clear trace and a clear 32/32/64 box at the endpoint;
//     4. parse four numeric args through NTF_SetInputLimits;
//     5. optionally drop the spot to the floor;
//     6. build the yaw and call the type's create function.
//=============================================================================

//-----------------------------------------------------------------------------
//  NTF_AdminSpotForward
//
//  Steps 3 above, shared by all eight arms. Returns false having already told
//  the admin why, so the caller just returns.
//-----------------------------------------------------------------------------
static bool NTF_AdminSpotForward(edict_t *pEntity, Vector &vecOrigin)
{
	TraceResult tr;

	// 000a5a4d -- v_angle, and the offset zeroes Z so the spot stays level.
	UTIL_MakeVectors(pEntity->v.v_angle);
	vecOrigin = pEntity->v.origin + Vector(gpGlobals->v_forward.x * 64,
	                                       gpGlobals->v_forward.y * 64, 0);

	UTIL_TraceLine(pEntity->v.origin, vecOrigin, dont_ignore_monsters, pEntity, &tr);

	// 000a5b2e: and ah,44 / xor ah,40 / jnz  ==  flFraction != 1.0
	if(tr.flFraction != 1.0)
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
		return false;
	}

	vecOrigin = tr.vecEndPos;			// 000a5b47

	if(!UTIL_CheckBox(vecOrigin, Vector(32, 32, 64)))	// 000a5b8b
	{
		NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
		return false;
	}

	return true;
}

//-----------------------------------------------------------------------------
//  NTF_AdminCountItems
//
//  Step 1. pszClassname is what UTIL_FindEntityByClassname walks; pszNetname,
//  when non-NULL, is an additional pev->netname filter (the ntf_item_weapon arm
//  @ 000a4b35 walks its own classname and has no netname test, every other arm
//  walks a generic goal classname and filters).
//
//  NOTE the dead-private-data path at 000a599f BREAKS the walk instead of
//  skipping the entity, so both counts can come out short. Reproduced.
//-----------------------------------------------------------------------------
static void NTF_AdminCountItems(edict_t *pEntity, const char *pszClassname,
                                const char *pszNetname, int *piTotal, int *piMine)
{
	CBaseEntity *pCEnt;
	edict_t     *pEd;

	*piTotal = 0;
	*piMine  = 0;

	pCEnt = NULL;
	while((pCEnt = UTIL_FindEntityByClassname(pCEnt, pszClassname)) != NULL)
	{
		pEd = pCEnt->pev->pContainingEntity;
		if(!pEd || !OFFSET(pEd))
			break;					// 000a59bc -- break, not continue

		if(pszNetname && strcmp(STRING(pCEnt->pev->netname), pszNetname) != 0)
			continue;

		if(pCEnt->pev->euser1 == pEntity)
			(*piMine)++;
		(*piTotal)++;
	}
}

//-----------------------------------------------------------------------------
//  NTF_AdminSpawnPowerup -- the five ntf_item_* map powerups.
//
//  Callers supply the item selector, the pev->netname the counter filters on,
//  the three messages and the second argument's clamp (duration for four of
//  them, health for the antidote) and the respawn clamp.
//-----------------------------------------------------------------------------
static void NTF_AdminSpawnPowerup(edict_t *pEntity, NTF_ITEM eItem,
                                  const char *pszNetname, const char *pszMax,
                                  const char *pszEnough, const char *pszCreated,
                                  float flArg2Min, float flArg2Max,
                                  float flRespawnMin, float flRespawnMax)
{
	Vector	vecOrigin;
	Vector	vecAngles;
	Vector	vecSpot;
	edict_t	*pEnt;
	int		iTotal, iMine;
	int		iTeam, iArg2, iRespawn;
	bool	bOnFloor;

	NTF_AdminCountItems(pEntity, "info_tfgoal", pszNetname, &iTotal, &iMine);

	if(iTotal > 31)						// 000a5a11 -- 31, not the docs' 24
	{
		NeoTFNoSpamTalkEntity(pEntity, (char *)pszMax);
		return;
	}
	if(iMine > 3)						// 000a5a23
	{
		NeoTFNoSpamTalkEntity(pEntity, (char *)pszEnough);
		return;
	}

	if(!NTF_AdminSpotForward(pEntity, vecOrigin))
		return;

	iTeam    = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
	iArg2    = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10),
	                                   flArg2Min, flArg2Max);
	iRespawn = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3), NULL, 10),
	                                   flRespawnMin, flRespawnMax);
	bOnFloor = strtol(Cmd_Argv(4), NULL, 10) != 0;

	if(bOnFloor)						// 000a5f2b
	{
		vecSpot   = vecOrigin;
		vecSpot.z = UTIL_FloorZ(vecOrigin) + 2;
		// 000a5f73: and ah,45 / cmp ah,1  ==  strictly less than
		if(vecSpot.z < vecOrigin.z)
			vecOrigin.z = vecSpot.z;
	}

	vecAngles   = pEntity->v.v_angle;		// 000a5f88
	vecAngles.x = 0;
	vecAngles.z = 0;
	vecAngles.y = pEntity->v.v_angle.y + 180;

	// 000a5fbf: and ah,5 (>=) then 000a5fc4 loads -360 and stores it to the
	// Z slot at 000a5fca. DELIBERATE 1.9 BUG -- the wrap was meant for .y, so
	// a yaw past 360 is never folded and the roll is trashed instead.
	if(vecAngles.y >= 360)
		vecAngles.z = -360;

	pEnt = NTF_ItemCreate(pEntity, eItem, vecOrigin, vecAngles, iTeam,
	                      (float)iArg2, (float)iRespawn, bOnFloor);
	if(pEnt)						// 000a600a
		NeoTFNoSpamTalkEntity(pEntity, (char *)pszCreated);
}

// ntf_anim.h is not included here (its ENT/OFFSET-adjacent helpers are not
// wanted in this TU); the ntf_item_weapon arm needs just this one symbol.
extern float NTF_SetBlending(edict_t *pEntity, int iBlender, float flValue);	// 000c56d8

//-----------------------------------------------------------------------------
//  NTF_AdminMapEntCommands
//
//  The eight spawn arms, in the binary's own order. Returns true when it
//  handled the command word (the caller then returns 0, matching every arm's
//  jump to the shared epilogue at 000b0c65).
//-----------------------------------------------------------------------------
static bool NTF_AdminMapEntCommands(edict_t *pEntity)
{
	Vector	vecOrigin;
	Vector	vecAngles;
	Vector	vecSpot;
	edict_t	*pEnt;
	float	flFloorZ;
	int		iTotal, iMine;
	int		iTeam, iWeapon, iBits, iDelay;
	bool	bOnFloor;

	// ntf_item_weapon <team> <weapon id> <delay> <onfloor?>	@ 000a4a9e
	if(ComW("ntf_item_weapon") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		// 000a4b35 -- this arm walks its own classname, no netname filter.
		NTF_AdminCountItems(pEntity, "ntf_item_weapon", NULL, &iTotal, &iMine);

		if(iTotal > 11)					// 000a4b49
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Weapon Item limit reached.\n");
			return true;
		}
		if(iMine > 5)					// 000a4b60
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You have enough Weapon items already.\n");
			return true;
		}

		if(!NTF_AdminSpotForward(pEntity, vecOrigin))
			return true;

		iTeam    = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
		iWeapon  = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 1, 18);
		iDelay   = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3), NULL, 10), 10, 300);
		bOnFloor = strtol(Cmd_Argv(4), NULL, 10) != 0;

		if(bOnFloor)					// 000a5062
		{
			flFloorZ = UTIL_FloorZ(vecOrigin) + 2;
			if(flFloorZ < vecOrigin.z)
				vecOrigin.z = flFloorZ;
		}

		// 000a509b -- the angles argument really is g_vecZero.
		pEnt = NTF_MapWeapon(pEntity, vecOrigin, g_vecZero, iTeam, iWeapon,
		                     (float)iDelay);
		if(!pEnt)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		// 000a50bd -- face the model the way the spawned entity ended up
		// pointing, and put that pitch on bone controller 0.
		UTIL_MakeVectors(pEnt->v.angles);
		vecAngles = UTIL_VecToAngles(gpGlobals->v_forward);
		NTF_SetBlending(pEnt, 0, vecAngles.x);

		NeoTFLogCommand(pEntity, "ntf_spawned_item_weapon");
		return true;
	}

	// ntf_item_weaponbox <team> <weapon bits> <delay> <onfloor?>	@ 000a51d1
	if(ComW("ntf_item_weaponbox") && (Features2 & FEAT2_MAPWEAPON) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		NTF_AdminCountItems(pEntity, "info_tfgoal", "ntf_item_weaponbox",
		                    &iTotal, &iMine);

		if(iTotal > 11)					// 000a52a4
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max WeaponBox limit reached.\n");
			return true;
		}
		if(iMine > 5)					// 000a52c0
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You have enough WeaponBox items already.\n");
			return true;
		}

		if(!NTF_AdminSpotForward(pEntity, vecOrigin))
			return true;

		iTeam    = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
		iBits    = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 0, 262143);
		iDelay   = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3), NULL, 10), 30, 300);
		bOnFloor = strtol(Cmd_Argv(4), NULL, 10) != 0;

		if(bOnFloor)
		{
			// 000a57cb -- 20 here, not the 2 every other arm uses. Both
			// SERVER_PRINT lines below are UNCONDITIONAL: there is no devmode
			// or cvar gate anywhere in this block (000a57f6 / 000a5820).
			flFloorZ = UTIL_FloorZ(vecOrigin) + 20;
			if(flFloorZ < vecOrigin.z)
			{
				vecOrigin.z = flFloorZ;
				SERVER_PRINT(UTIL_VarArgs("DEBUG WEAPONITEM: Setting onfloor.z : %.2f.\n",
				                          flFloorZ));
			}
			else
			{
				SERVER_PRINT(UTIL_VarArgs("DEBUG WEAPONITEM: onfloor.z diff: %.2f TR: %.2f.\n",
				                          flFloorZ, vecOrigin.z));
			}
		}

		pEnt = NTF_WeaponBox(pEntity, vecOrigin, g_vecZero, iTeam, iBits,
		                     (float)iDelay);
		if(!pEnt)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		NeoTFLogCommand(pEntity, "ntf_spawned_item_weaponbox");
		return true;
	}

	// ntf_item_quad <team> <duration> <respawn> <onfloor?>		@ 000a593e
	if(ComW("ntf_item_quad") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NTF_AdminSpawnPowerup(pEntity, NTF_ITEM_QUAD, "ntf_item_quad",
			"ERROR: Max Quad Item limit reached.\n",
			"> You have enough Quad Items already.\n",
			"> Quad Item created.\n", 5, 30, 30, 300);
		return true;
	}

	// ntf_item_invul <team> <duration> <respawn> <onfloor?>		@ 000a60e1
	if(ComW("ntf_item_invul") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NTF_AdminSpawnPowerup(pEntity, NTF_ITEM_INVUL, "ntf_item_invul",
			"ERROR: Max Invul Item limit reached.\n",
			"> You have enough Invulnerability Items already.\n",
			"> Invulnerability Item created.\n", 5, 30, 30, 300);
		return true;
	}

	// ntf_item_antidote <team> <health> <respawn> <onfloor?>	@ 000a6881
	if(ComW("ntf_item_antidote") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		// arg 2 is health here (000a6bc7 clamps 0..100) and the respawn floor
		// is 5, not 30 (000a6cc4).
		NTF_AdminSpawnPowerup(pEntity, NTF_ITEM_ANTIDOTE, "ntf_item_antidote",
			"ERROR: Max Antidote Item limit reached.\n",
			"> You have enough Antidote Items already.\n",
			"> Antidote Item created.\n", 0, 100, 5, 300);
		return true;
	}

	// ntf_item_invis <team> <duration> <respawn> <onfloor?>		@ 000a7021
	if(ComW("ntf_item_invis") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NTF_AdminSpawnPowerup(pEntity, NTF_ITEM_INVIS, "ntf_item_invis",
			"ERROR: Max Invis Item limit reached.\n",
			"> You have enough Invisibility Items already.\n",
			"> Invisibility Item created.\n", 5, 30, 30, 300);
		return true;
	}

	// ntf_item_airtank <team> <duration> <respawn> <onfloor?>	@ 000a77c1
	if(ComW("ntf_item_airtank") && (Features2 & FEAT2_MAPPOWERUP) && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		// 000a789c really does print the INVUL limit message -- a copy/paste
		// slip in 1.9, kept. Duration clamps to 60 here (000a7b07).
		NTF_AdminSpawnPowerup(pEntity, NTF_ITEM_AIRTANK, "ntf_item_airtank",
			"ERROR: Max Invul Item limit reached.\n",
			"> You have enough Airtank Items already.\n",
			"> Airtank Item created.\n", 5, 60, 30, 300);
		return true;
	}

	// ntf_speedball [<team> <delay>]				@ 000a7f61
	if(ComW("ntf_speedball") && (Features2 & FEAT2_MAPPOWERUP)
	   && Cmd_Argc() > 0 && Cmd_Argc() <= 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		// 000a802d -- speedballs are item_tfgoal, not info_tfgoal.
		NTF_AdminCountItems(pEntity, "item_tfgoal", "ntf_speedball",
		                    &iTotal, &iMine);

		if(iTotal > 7)					// 000a8041
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max SpeedBall limit reached.\n");
			return true;
		}
		if(iMine > 3)					// 000a8056
		{
			NeoTFNoSpamTalkEntity(pEntity, "> You have enough SpeedBalls already.\n");
			return true;
		}

		if(!NTF_AdminSpotForward(pEntity, vecOrigin))
			return true;

		iTeam  = 0;					// 000a81ec
		iDelay = 30;					// 000a81ee

		if(Cmd_Argc() == 1)				// 000a81f8
		{
			iTeam = pEntity->v.team;
		}
		else
		{
			iTeam = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
			if(Cmd_Argc() == 3)			// 000a8310
				iDelay = (int)NTF_SetInputLimits(
					(float)strtol(Cmd_Argv(2), NULL, 10), 10, 300);
		}

		// 000a842a -- plain view yaw, no +180 and no wrap here.
		vecAngles = Vector(0, pEntity->v.v_angle.y, 0);

		pEnt = NTF_CreateSpeedBall(pEntity, vecOrigin, vecAngles, iTeam,
		                           (float)iDelay);
		if(!pEnt)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		NeoTFLogCommand(pEntity, "ntf_spawned_speedball");
		return true;
	}

	return false;
}


//=============================================================================
//  MONSTER / VEHICLE SPAWN ARMS OF NeoTF_AdminCommands
//
//  Seven more arms of the same if-chain, 000a206f .. 000a4a9e, in the binary's
//  own order:
//      ntf_cycler        000a206f      ntf_tentacle_maw  000a36cc
//      ntf_xen_tree      000a257c      ntf_tanklaser     000a3f0e
//      ntf_barnacle      000a29e1      ntf_tank          000a44d3
//      ntf_tentacle      000a3038
//  The neotf_kill_* / neotf_killall_* pairs interleaved with them in the
//  binary are in g_NTFRemoveCmds above.
//
//  Unlike the ntf_item_* family these do NOT share a placement helper: each
//  arm traces differently (the barnacle wants a ceiling, the tanks want a
//  floor that is worldspawn, the tentacles want head-room), so each is written
//  out. Returns true when the command word was handled.
//=============================================================================

// ntf_monsters.h cannot be included in this TU (its ENT/OFFSET-adjacent
// helpers collide with the SDK util.h already here), so the five spawners are
// declared file-locally. Each signature is settled against the shipped
// mangled symbol, not against ntf_monsters.h.
extern edict_t *NTF_CreateCycler(edict_t *pOwner, const Vector &vecOrigin,
                                 const Vector &vecAngles,
                                 const Vector &vecVelocity, int iModel);
                                              // 000dfc84 __FP7edict_sRC6VectorN21i
extern edict_t *NTF_CreateBarnacle(edict_t *pOwner, const Vector &vecOrigin,
                                   const Vector &vecAngles);
                                              // 000cc784 __FP7edict_sRC6VectorT1
extern edict_t *NTF_CreateTentacle(edict_t *pOwner, const Vector &vecOrigin,
                                   const Vector &vecAngles, int iTapSound,
                                   float flSweepArc, bool bInvulnerable);
                                              // 000da784 __FP7edict_sRC6VectorT1ifb
extern bool NTF_CreateTankGroup(edict_t *pOwner, const Vector &vecOrigin,
                                int iTeam, bool bTakeDamage);
                                              // 000e0140 __FP7edict_sRC6Vectorib
extern bool NTF_CreateTankLaserGroup(edict_t *pOwner, const Vector &vecOrigin,
                                     int iTeam, bool bTakeDamage);
                                              // 000e0f78 __FP7edict_sRC6Vectorib

// util.cpp defines this one but no header declares it; it is NOT the
// dll.h FVisible(const Vector &, edict_t *), it is the vector-to-vector form.
extern bool FVisible(const Vector &vecOrigin, const Vector &vecDest,
                     bool bIgnoreWater);      // 0012a150 __FRC6VectorT0b

//-----------------------------------------------------------------------------
//  NTF_AdminSpawnTank
//
//  The shared body of ntf_tanklaser @ 000a3f0e and ntf_tank @ 000a44d3. In the
//  binary the two arms are copies of one another, differing only in the
//  classname they count, the log tag, the spawn-failure line and which group
//  builder they call; every constant and every branch below is identical in
//  both. VAs quoted are from the tanklaser arm.
//-----------------------------------------------------------------------------
static void NTF_AdminSpawnTank(edict_t *pEntity, bool bLaser)
{
	TraceResult	tr;
	Vector		vecSrc;
	Vector		vecSpot;
	int			iTeam;
	bool		bTakeDamage;

	// 000a3f6a -- the count is of the func_ entity, not of the ntf_ netname
	// the kill commands use, so map-placed tanks count against the limit.
	if(UTIL_GetEntityCount((char *)(bLaser ? "func_tanklaser" : "func_tank")) > 7)
	{
		NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Tank limit reached.\n");
		return;
	}

	UTIL_MakeVectors(pEntity->v.v_angle);				// 000a3f90

	// 000a3f9a -- 64 units along the flattened view forward, then straight
	// down 4096 (000a4031).
	vecSrc = pEntity->v.origin + Vector(gpGlobals->v_forward.x * 64,
	                                    gpGlobals->v_forward.y * 64, 0);
	UTIL_TraceLine(vecSrc, vecSrc + Vector(0, 0, -4096),
	               dont_ignore_monsters, pEntity, &tr);

	// 000a40dd -- the clearance box is tested 16 units above whatever the
	// downward trace hit, but never higher than where the trace started.
	// 000a4104 is `and ah,45 / jnz` with no cmp: strictly greater.
	vecSpot   = tr.vecEndPos;
	vecSpot.z = tr.vecEndPos.z + 16;
	if(vecSpot.z > vecSrc.z)
		vecSpot.z = vecSrc.z;

	// 000a411f: and ah,45 / jnz  ==  require 1.0 > flFraction, i.e. the trace
	// must have hit something; 000a414b requires that something to be the
	// world, so tanks cannot be dropped on a func_ brush or on a player.
	if(!(tr.flFraction < 1.0)
	   || !tr.pHit
	   || strcmp(STRING(tr.pHit->v.classname), "worldspawn")
	   || !UTIL_CheckBox(vecSpot, Vector(32, 32, 16)))	// 000a418e / 000a41a0
	{
		NeoTFNoSpamTalkEntity(pEntity, "ERROR: Cannot place Tank here.\n");
		return;
	}

	iTeam       = pEntity->v.team;						// 000a41c9
	bTakeDamage = false;

	if(Cmd_Argc() > 1)									// 000a41d4
		iTeam = (int)NTF_SetInputLimits(
			(float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
	if(Cmd_Argc() == 3)									// 000a42d0
		bTakeDamage = ((int)NTF_SetInputLimits(
			(float)strtol(Cmd_Argv(2), NULL, 10), 0, 1) != 0);

	// 000a43e8 -- built at the raw trace endpoint, NOT at the raised vecSpot
	// the clearance box was tested against.
	if(bLaser ? NTF_CreateTankLaserGroup(pEntity, tr.vecEndPos, iTeam, bTakeDamage)
	          : NTF_CreateTankGroup(pEntity, tr.vecEndPos, iTeam, bTakeDamage))
		NeoTFLogCommand(pEntity,
			(char *)(bLaser ? "ntf_spawned_tanklaser" : "ntf_spawned_tank"));
	else
		NeoTFNoSpamTalkEntity(pEntity,
			(char *)(bLaser ? "ERROR spawning TankLaser.\n"
			                : "ERROR spawning Tank.\n"));
}

//-----------------------------------------------------------------------------
//  NTF_AdminMonsterCommands
//-----------------------------------------------------------------------------
static bool NTF_AdminMonsterCommands(edict_t *pEntity)
{
	TraceResult	tr;
	TraceResult	tr2;
	Vector		vecSrc;
	Vector		vecEnd;
	Vector		vecSpot;
	Vector		vecOrigin;
	Vector		vecAngles;
	edict_t		*pEnt;
	char		tString[256];
	int			i;

	// ntf_cycler <x> <y> <z> <type>						@ 000a206f
	//
	// The one arm here with no feature-cvar gate at all.
	if(ComW("ntf_cycler") && Cmd_Argc() == 5)
	{
		Vector	vecVelocity;
		int		iType;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NeoTFLogCommand(pEntity, "create_cycler");

		// 000a20bd .. 000a22e1 -- four strtol()s; the first three are widened
		// straight into the origin, so this arm never traces.
		vecOrigin.x = (float)strtol(Cmd_Argv(1), NULL, 10);
		vecOrigin.y = (float)strtol(Cmd_Argv(2), NULL, 10);
		vecOrigin.z = (float)strtol(Cmd_Argv(3), NULL, 10);
		iType       = strtol(Cmd_Argv(4), NULL, 10);

		// 000a2383 -- pev->angles.y, not v_angle.y ("spawns with the yaw
		// angle as the admin").
		vecAngles = Vector(0, pEntity->v.angles.y, 0);
		UTIL_MakeVectors(vecAngles);

		// 000a23d0 -- only the player/Gordon models 1..10 get a launch
		// velocity, and 000a23e4 multiplies gpGlobals->v_up (+0x34), not
		// v_forward, by the -1800 at 000a23de: it is a straight drop.
		if(iType != 0 && iType <= 10)
			vecVelocity = gpGlobals->v_up * -1800;
		else
			vecVelocity = g_vecZero;

		pEnt = NTF_CreateCycler(pEntity, vecOrigin, vecAngles, vecVelocity, iType);
		if(!pEnt)
			return true;
		if(iType == 0 || iType > 10)			// 000a247d / 000a2481
			return true;

		// 000a2486 -- nudge up one unit, then let the engine settle it. A
		// cycler that cannot be dropped is stuck in the world and is killed.
		pEnt->v.origin.z += 1;
		if(!DROP_TO_FLOOR(pEnt))				// 000a249d
		{
			sprintf(tString, "Spawn Error: Removing Cycler stuck in world.\n");
			SERVER_PRINT(tString);				// 000a24bd
			UTIL_LogPrintf(tString);
			pEnt->v.flags |= FL_KILLME;			// 000a24cb -- flags byte 3, 0x40
		}
		return true;
	}

	// ntf_xen_tree											@ 000a257c
	if(ComW("ntf_xen_tree") && (Features2 & FEAT2_XENTREE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		if(UTIL_GetEntityCount("xen_tree") > 23)			// 000a25c5 -- 0x17
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Xen Tree limit reached.\n");
			return true;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);				// 000a25e3
		vecSrc = pEntity->v.origin;
		// 000a2614 -- 96 forward, flattened (the Z offset is a literal 0).
		vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 96,
		                         gpGlobals->v_forward.y * 96, 0);
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		// 000a273f: and ah,44 / xor ah,40 / jnz  ==  flFraction != 1.0
		if(tr.flFraction != 1.0)
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		// 000a26b1 / 000a2772 -- the box is checked 58 units up and is a
		// full 188 tall, which is what makes the tree need so much headroom.
		vecSpot = tr.vecEndPos + Vector(0, 0, 58);
		if(!UTIL_CheckBox(vecSpot, Vector(32, 32, 188)))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		NeoTFLogCommand(pEntity, "ntf_xen_tree");

		// 000a27cf -- no NULL check on the new edict anywhere in this arm.
		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("xen_tree"));
		pEnt->v.spawnflags |= (1 << 30);					// 000a27dc

		vecAngles = Vector(0, pEntity->v.angles.y, 0);		// 000a27e3
		UTIL_MakeVectors(vecAngles);						// 000a281c
		pEnt->v.angles = vecAngles;

		// 000a284a / 000a285d -- 64 forward and 36 DOWN, measured from the
		// admin, not from the trace endpoint the box was tested at.
		pEnt->v.origin = pEntity->v.origin
		               + Vector(gpGlobals->v_forward.x * 64,
		                        gpGlobals->v_forward.y * 64, -36);

		m_DispatchSpawn(pEnt);								// 000a2900
		pEnt->v.euser1 = pEntity;							// 000a2905
		NEOFLAG(pEnt, 3);									// 000a2911
		return true;
	}

	// ntf_barnacle											@ 000a29e1
	if(ComW("ntf_barnacle") && (Features2 & FEAT2_BARNACLE))
	{
		CBaseEntity	*pCEnt;
		Vector		vecCeiling;
		bool		bTooClose = false;		// var_3EE9
		bool		bPlaceOK  = false;		// var_3EEB

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		if(UTIL_GetEntityCount("ntf_monster_barnacle") > 31)	// 000a2a2a -- 0x1F
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Barnacle limit reached.\n");
			return true;
		}

		// 000a2a57 -- aim is v_angle + punchangle from the eye position, and
		// the reach is a map-crossing 8192 (000a2b03).
		UTIL_MakeVectors(pEntity->v.v_angle + pEntity->v.punchangle);
		vecSrc = pEntity->v.origin + pEntity->v.view_ofs;
		vecEnd = vecSrc + gpGlobals->v_forward * 8192;
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		// 000a2bd5: and ah,45 / cmp ah,1 / jnz  ==  flFraction < 1.0. An
		// unobstructed aim (fraction 1.0) is the failure case here: 000a2f6a
		// just sets the flag that lands on the same message below.
		if(tr.flFraction < 1.0)
		{
			// 000a2c75 -- from wherever the aim landed, straight up 8192, so
			// pointing at the floor under a ceiling works as the docs say.
			UTIL_TraceLine(tr.vecEndPos, tr.vecEndPos + Vector(0, 0, 8192),
			               dont_ignore_monsters, pEntity, &tr2);

			vecCeiling = tr2.vecEndPos + tr2.vecPlaneNormal * 24;	// 000a2c7a

			// 000a2d10 -- the separation test. It is Length2D, not Length
			// (000a2d54 sqrts dx*dx+dy*dy and drops the dz it just computed),
			// and the walk runs to the end of the list rather than stopping
			// at the first offender.
			pCEnt = NULL;
			while((pCEnt = UTIL_FindEntityByClassname(pCEnt,
			                       "ntf_monster_barnacle")) != NULL)
			{
				if((pCEnt->pev->origin - tr2.vecEndPos).Length2D() < 36)
					bTooClose = true;			// 000a2d72
			}

			// 000a2d97 -- the upward trace has to have hit worldspawn, and
			// not the sky, and the barnacle's own box has to fit.
			if(tr2.flFraction < 1.0
			   && tr2.pHit
			   && !strcmp(STRING(tr2.pHit->v.classname), "worldspawn")
			   && UTIL_PointContents(tr2.vecEndPos) != CONTENTS_SKY
			   && UTIL_CheckBox(vecCeiling, Vector(48, 48, 48)))	// 000a2e1f
				bPlaceOK = !bTooClose;			// 000a2e45
		}

		if(!bPlaceOK)							// 000a2e54 / 000a2f71
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Can't place Barnacle here.\n");
			return true;
		}

		// 000a2e61 -- two units off the ceiling plane, random yaw.
		vecOrigin = tr2.vecEndPos + tr2.vecPlaneNormal * 2;
		vecAngles = Vector(0, (float)RANDOM_LONG(0, 360), 0);	// 000a2ee4

		if(NTF_CreateBarnacle(pEntity, vecOrigin, vecAngles))
			NeoTFLogCommand(pEntity, "ntf_spawned_barnacle");
		else
			NeoTFNoSpamTalkEntity(pEntity, "ERROR Spawning Barnacle.\n");
		return true;
	}

	// ntf_tentacle <hitsound> <degrees> [faceme] [nodie]	@ 000a3038
	if(ComW("ntf_tentacle") && (Features2 & FEAT2_TENTACLE)
	   && Cmd_Argc() > 2 && Cmd_Argc() <= 5)
	{
		int		iTapSound;
		float	flArc;
		bool	bNoDie;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		if(UTIL_GetEntityCount("ntf_monster_tentacle") > 5)	// 000a309e
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Tentacle limit reached.\n");
			return true;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecSrc = pEntity->v.origin;
		vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 128,
		                         gpGlobals->v_forward.y * 128, 0);	// 000a30ed
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		vecSpot = tr.vecEndPos + Vector(0, 0, 400);			// 000a319e

		// 000a321d is the vector-to-vector FVisible with bIgnoreWater true;
		// 000a3239: and ah,44 / xor ah,40 / jnz  ==  flFraction != 1.0. The
		// three tests are in this order in the binary and short-circuit.
		if(!FVisible(vecEnd, vecSpot, true)
		   || tr.flFraction != 1.0
		   || !UTIL_CheckBox(vecSpot, Vector(32, 32, 400)))	// 000a326c
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		vecOrigin = tr.vecEndPos;							// 000a32a2
		vecAngles = Vector(0, pEntity->v.v_angle.y, 0);

		iTapSound = (int)NTF_SetInputLimits(
			(float)strtol(Cmd_Argv(1), NULL, 10), -1, 2);	// 000a33a9
		// 000a340f is __strtod_internal, not strtol: the arc really is
		// parsed as a float before the 30..360 clamp.
		flArc     = NTF_SetInputLimits((float)atof(Cmd_Argv(2)), 30, 360);

		// 000a3560 -- [faceme] turns it 180 to look at the admin, otherwise
		// a full 360 that the wrap below folds straight back out.
		vecAngles.y += (strtol(Cmd_Argv(3), NULL, 10) != 0) ? 180 : 360;
		bNoDie = strtol(Cmd_Argv(4), NULL, 10) != 0;
		// 000a3636: and ah,45 / dec ah / cmp ah,40 / jnb  ==  360 > yaw.
		if(vecAngles.y >= 360)
			vecAngles.y -= 360;

		pEnt = NTF_CreateTentacle(pEntity, vecOrigin, vecAngles,
		                          iTapSound, flArc, bNoDie);
		if(pEnt)
		{
			DROP_TO_FLOOR(pEnt);							// 000a3684
			NeoTFLogCommand(pEntity, "ntf_spawned_tentacle");
		}
		else
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR Spawning Tentacle.\n");
		}
		return true;
	}

	// ntf_tentacle_maw <hitsound> [nodie]					@ 000a36cc
	if(ComW("ntf_tentacle_maw") && (Features2 & FEAT2_TENTACLE)
	   && Cmd_Argc() > 1 && Cmd_Argc() <= 3)
	{
		edict_t	*pHub;
		edict_t	*pTent[3];
		Vector	vecFwd;
		int		iSound;
		int		iCount;
		bool	bNoDie;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;

		// 000a3732 -- three of the five tentacle slots must still be free.
		if(UTIL_GetEntityCount("ntf_monster_tentacle") > 3)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Not enough Tentacles for Maw.\n");
			return true;
		}

		UTIL_MakeVectors(pEntity->v.v_angle);
		vecSrc = pEntity->v.origin;
		vecEnd = vecSrc + Vector(gpGlobals->v_forward.x * 64,
		                         gpGlobals->v_forward.y * 64, 0);	// 000a3784
		UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tr);

		vecSpot = tr.vecEndPos + Vector(0, 0, 400);			// 000a3835
		if(!FVisible(vecEnd, vecSpot, true)
		   || tr.flFraction != 1.0
		   || !UTIL_CheckBox(vecSpot, Vector(32, 32, 400)))
		{
			NeoTFNoSpamTalkEntity(pEntity, "> Not enough room to build here.\n");
			return true;
		}

		// 000a3939 -- an invisible tf_nailgun_nail is used purely as a
		// rotating reference frame for the three tentacles; it is marked
		// FL_KILLME again at 000a3e44 once they are placed.
		pHub = CREATE_NAMED_ENTITY(MAKE_STRING("tf_nailgun_nail"));
		m_DispatchSpawn(pHub);
		pHub->v.movetype   = MOVETYPE_NONE;
		pHub->v.origin     = tr.vecEndPos;
		pHub->v.angles     = Vector(0, pEntity->v.v_angle.y, 0);
		pHub->v.velocity   = g_vecZero;
		pHub->v.avelocity  = g_vecZero;
		pHub->v.owner      = pEntity;
		pHub->v.solid      = SOLID_NOT;
		pHub->v.effects   &= EF_NODRAW;		// 000a3a2d -- AND 0x80, not OR
		pHub->v.renderamt  = 0;
		pHub->v.rendermode = kRenderTransColor;
		pHub->v.renderfx   = kRenderFxNone;
		NEOFLAG(pHub, 1);					// 000a3a58

		iSound = (int)NTF_SetInputLimits(
			(float)strtol(Cmd_Argv(1), NULL, 10), -1, 2);	// 000a3b62
		// 000a3c50 -- > 0, not != 0, and only read when argc is exactly 3.
		bNoDie = (Cmd_Argc() == 3 && strtol(Cmd_Argv(2), NULL, 10) > 0);

		pTent[0] = NULL;
		pTent[1] = NULL;
		pTent[2] = NULL;
		iCount   = 0;

		for(i = 0; i <= 2; i++)				// 000a3ca0
		{
			if(i != 0)
				pHub->v.angles.y += 120;	// 000a3caa

			UTIL_MakeVectorsPrivate(pHub->v.angles, vecFwd, NULL, NULL);
			vecOrigin = tr.vecEndPos + vecFwd * 64;			// 000a3ccf
			vecAngles = Vector(0, pHub->v.angles.y, 0);		// 000a3d70

			// 000a3d84 -- the maw's arc is a fixed 135 degrees; only the
			// hit sound and the nodie flag come from the command line.
			pTent[i] = NTF_CreateTentacle(pEntity, vecOrigin, vecAngles,
			                              iSound, 135, bNoDie);
			if(pTent[i])
			{
				DROP_TO_FLOOR(pTent[i]);					// 000a3db5
				pTent[i]->v.velocity = g_vecZero;
				iCount++;
			}
		}

		// 000a3deb -- all three or none.
		if(iCount <= 2)
		{
			// 000a3df4 -- the survivors are killed by health, not FL_KILLME.
			for(i = 0; i <= 2; i++)
			{
				if(pTent[i])
					pTent[i]->v.health = -1;
			}
			NeoTFNoSpamTalkEntity(pEntity, "ERROR spawning Tentacle Maw.\n");
		}
		else
		{
			NeoTFLogCommand(pEntity, "ntf_spawned_tentacle_maw");
		}

		pHub->v.flags |= FL_KILLME;			// 000a3e44
		return true;
	}

	// ntf_tanklaser [<team> [<takedmg>]]					@ 000a3f0e
	if(ComW("ntf_tanklaser") && (Features2 & FEAT2_MAPWEAPON)
	   && Cmd_Argc() > 0 && Cmd_Argc() <= 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NTF_AdminSpawnTank(pEntity, true);
		return true;
	}

	// ntf_tank [<team> [<takedmg>]]							@ 000a44d3
	if(ComW("ntf_tank") && (Features2 & FEAT2_MAPWEAPON)
	   && Cmd_Argc() > 0 && Cmd_Argc() <= 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return true;
		NTF_AdminSpawnTank(pEntity, false);
		return true;
	}

	return false;
}


//=============================================================================
//  neotf_cvar -- the NeoTF-only cvar query/set tool.
//
//  The binary dispatches this from NeoTFClientCommand @ 0009a5ec (not from
//  NeoTF_AdminCommands), gated on FEAT2_ADMINTOOLS and AUTH_PASS. It is kept
//  here because it belongs to the admin subsystem; call it from
//  NeoTFClientCommand.
//=============================================================================
int NeoTF_AdminCvarCommand(edict_t *pEntity)
{
	char	tCvar[128];
	char	tString[256];
	float	flValue;

	if(!ComW("neotf_cvar") || Cmd_Argc() <= 1)
		return 0;
	if(!(Features2 & FEAT2_ADMINTOOLS))
		return 0;
	if(!NeoTFIsAuthorized(pEntity, AUTH_PASS))
		return 0;

	tCvar[0] = 0;

	if(Cmd_Argc() == 2)
	{
		// Query
		strncpy(tCvar, Cmd_Argv(1), 127);
		tCvar[127] = 0;

		if(NeoTFIsValidNeoCvar(tCvar, true))
		{
			sprintf(tString, "\"%s\" = \"%f\"\n", tCvar, CVAR_GET_FLOAT(tCvar));
			ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
			NeoTFLogCommand(pEntity, "neotf_cvar_query");
		}
	}
	else if(Cmd_Argc() == 3)
	{
		// Set
		strncpy(tCvar, Cmd_Argv(1), 127);
		tCvar[127] = 0;

		if(!UTIL_IsInputNumber(Cmd_Argv(2)))
		{
			sprintf(tString, "ERROR! Command format for setting NeoTF CVARS  is: neotf_cvar <cvar> <numeric value>\n");
			ClientPrint(&pEntity->v, HUD_PRINTCONSOLE, tString);
			sprintf(tString, "ERROR! You must input a Valid **Numeric-Only** value after the <cvar> string.\n");
			ClientPrint(&pEntity->v, HUD_PRINTCONSOLE, tString);
			return 1;
		}

		// bAllowRestricted is false here: the ten rcon-only cvars may be read
		// but never written through this tool.
		if(NeoTFIsValidNeoCvar(tCvar, false))
		{
			flValue = (float)atof(Cmd_Argv(2));
			if(flValue < 0)
				flValue = 0;			// NeoTF has no negative cvar values

			CVAR_SET_FLOAT(tCvar, flValue);
			sprintf(tString, "Set cvar: \"%s\" = \"%f\"\n", tCvar, flValue);
			ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
			NeoTFLogCommand(pEntity, "neotf_cvar_set");
			UTIL_LogPrintf("[NEOTF] cvar set: \"%s\" = \"%f\" by \"%s\"\n",
				tCvar, flValue, STRING(pEntity->v.netname));
		}
	}
	else
	{
		sprintf(tString, "ERROR! Command format for setting NeoTF CVARS  is: neotf_cvar <cvar> <numeric value>\n");
		ClientPrint(&pEntity->v, HUD_PRINTCONSOLE, tString);
	}

	return 1;
}


//=============================================================================
// NeoTF_AdminCommands @ 0009dd3c
//
// The single 6300-line if-chain the binary runs for every client command when
// FEAT_ADMIN is on. Each block re-checks the command word, so an unrecognised
// command simply falls through the whole function.
//
// Every AUTH level below was read from the NeoTFIsAuthorized() call at the top
// of the corresponding block in the disassembly.
//=============================================================================
int NeoTF_AdminCommands(edict_t *pEntity)
{
	edict_t			*pPlayer;
	edict_t			*pTarget;
	edict_t			*pEnt;
	CBaseEntity		*pCEntity;
	hudtextparms_t	tHud;
	Vector			vecColor;
	Vector			vecOrigin;
	infotfgoal_t	itg;			// the binary's is at ebp-0x3e80
	char			tString[1024];
	char			tText[512];
	char			tName[32];
	float			flVal;
	int				i, r, g, b, a;
	int				index;
	int				iVal;

	if(FNullEnt(pEntity))
		return 0;

	// -------------------------------------------------------------------
	// Removal family (21 kill / 21 killall pairs)
	// -------------------------------------------------------------------
	if(NTF_AdminRemoveCommands(pEntity))
		return 0;

	// -------------------------------------------------------------------
	// AUTH_LOWLEVEL (1)
	// -------------------------------------------------------------------

	// neotf_checkdev_steam "<STEAM ID>"					@ 0009dd3c
	//
	// The very first arm of the binary's chain, and the only reader of the
	// dev-team table. It answers the "is this player really a NeoTF dev"
	// question, and it tells the accused that somebody checked on them.
	if(ComW("neotf_checkdev_steam") && Cmd_Argc() == 2)
	{
		char	tAuth[128];
		bool	bFoundPlayer;
		bool	bIsDev;
		int		iDev;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;

		// 0009dd87 -- g_engfuncs+0x1CC, pfnIsDedicatedServer.
		if(!IS_DEDICATED_SERVER())
		{
			NeoTFTalkEntity(pEntity, "ERROR: Can't authenticate on a LAN server,\n");
			NeoTFTalkEntity(pEntity, "ERROR: You can only do this on a Dedicated server.\n");
			return 0;
		}

		// 0009ddc0 -- the buffer is preloaded with the negative answer (an
		// 11-dword rep movsd of the literal) and only overwritten on a match,
		// so the "not a dev" reply is just this buffer printed unchanged.
		strcpy(tString, "This player is not a NeoTF DEV Team member\n");
		bFoundPlayer = false;
		bIsDev       = false;
		iDev         = -1;
		pTarget      = NULL;

		strncpy(tAuth, Cmd_Argv(1), 127);		// 0009dde4 -- 0x7F, no NUL fix-up

		for(i = 1; i <= gpGlobals->maxClients; i++)		// 0009de15
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || !pPlayer->v.netname)			// 0009de62
				continue;
			if(strcmp(tAuth, (*g_engfuncs.pfnGetPlayerAuthId)(pPlayer)))
				continue;								// 0009de85

			bFoundPlayer = true;						// 0009de95

			for(index = 0; index <= 3; index++)			// 0009dea6
			{
				// 0009deb4 -- the table walked here is szSteamDev_Team, the
				// four STEAM ids, at stride 3 pointers.
				if(!strcmp(tAuth, szNTFDevTeamID[index]))
				{
					iDev       = index;
					tString[0] = 0;
					strncpy(tString, szNTFDevTeamName[index], 511);	// 0x1FF
					strcat(tString, "\n");
					pTarget    = pPlayer;
					bIsDev     = true;
				}
				if(bIsDev)								// 0009df06
					break;
			}
			break;										// 0009df18
		}

		if(!bFoundPlayer)								// 0009df3e
		{
			NeoTFTalkEntity(pEntity, "ERROR: No Player matching Your Input, was found in server,\n");
			NeoTFTalkEntity(pEntity, "ERROR: please check the WONID/AUTH ID input and try again.\n");
			return 0;
		}
		if(!bIsDev)										// 0009df4b
		{
			NeoTFTalkEntity(pEntity, tString);
			return 0;
		}

		if(iDev < 0)									// 0009df58
		{
			// Dead in 1.9.0: iDev is assigned in the same block that sets
			// bIsDev, so it is never negative here. Kept because the binary
			// keeps it, and it is the only reference to this banner.
			NeoTFTalkEntity(pEntity, "CONFIRMED ID: This is NeoTF DEV team member:\n");
			NeoTFTalkEntity(pEntity, tString);
		}
		else
		{
			NeoTFTalkEntity(pEntity, "[CONFIRMED ID] This is NeoTF DEV team member:\n");
			NeoTFTalkEntity(pEntity, tString);
			tString[0] = 0;								// 0009df86
			NeoTFTalkEntity(pEntity, "[CONFIRMED ID] Current Position:\n");
			strncpy(tString, szNTFDevTeamPos[iDev], 509);	// 0009dfa1 -- 0x1FD
			strcat(tString, "\n");
			NeoTFTalkEntity(pEntity, tString);
		}

		// 0009e004 -- and the dev gets told who ran the check on them.
		if(pTarget)
		{
			tString[0] = 0;
			sprintf(tString, "[DEV ID] check on you by %s.\n",
			        STRING(pEntity->v.netname));
			NeoTFTalkEntity(pTarget, tString);
		}
		return 0;
	}

	// neotf_mp3_all play|loop <track|random> | stop		@ 1246
	if(ComW("neotf_mp3_all") && Cmd_Argc() > 1)
	{
		int iMode = 0;
		unsigned int iTrack = 0;
		bool bGo = false;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_mp3_all");

		if(FStrEq(Cmd_Argv(1), "play") && Cmd_Argc() == 3)
		{
			if(FStrEq(Cmd_Argv(2), "random") || FStrEq(Cmd_Argv(2), "RANDOM"))
				iTrack = RANDOM_LONG(1, 27);
			else
				iTrack = strtol(Cmd_Argv(2), NULL, 10);
			iMode = 1;
			bGo = true;
		}
		else if(FStrEq(Cmd_Argv(1), "loop") && Cmd_Argc() == 3)
		{
			if(FStrEq(Cmd_Argv(2), "random") || FStrEq(Cmd_Argv(2), "RANDOM"))
				iTrack = RANDOM_LONG(1, 27);
			else
				iTrack = strtol(Cmd_Argv(2), NULL, 10);
			iMode = 2;
			bGo = true;
		}
		else if(FStrEq(Cmd_Argv(1), "stop"))
		{
			iMode = 0;
			bGo = true;
		}

		if(bGo && iTrack <= 27)
		{
			for(i = 1; i <= gpGlobals->maxClients; i++)
			{
				pPlayer = INDEXENT(i);
				if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
					NTF_PlayHLmp3(pPlayer, iMode, iTrack);
			}
		}
		return 0;
	}

	// neotf_timeleft										@ 1313
	if(ComW("neotf_timeleft") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_timeleft");

		if(CVAR_GET_FLOAT("mp_timelimit") > 0)
		{
			for(i = 1; i <= gpGlobals->maxClients; i++)
			{
				pPlayer = INDEXENT(i);
				if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
					continue;
				// The binary additionally throttles on EntTimes[i] float #0
				// (<= gpGlobals->time). That 1.9 field is not yet named in
				// neotf.h, so the throttle is omitted here.
				NTF_ShowTimeleft(pPlayer);
			}
		}
		else
		{
			NeoTFTalkEntity(pEntity, "SERVER: This Map has no time limit set.\n");
		}
		return 0;
	}

	// neotf_serverdate										@ 1349
	if(ComW("neotf_serverdate") && Cmd_Argc() == 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_serverdate");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;
			NTF_ShowDate(pPlayer);		// same EntTimes throttle omitted
		}
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_SAY (4)
	// -------------------------------------------------------------------

	// neotf_psay <player> "<text>"							@ 1374
	if(ComW("neotf_psay") && Cmd_Argc() > 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_SAY))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_psay");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || FStrEq(STRING(pTarget->v.netname), "") || NeoTFIsPlayerBot(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		sprintf(tString, "Private msg from %s: %s\n", STRING(pEntity->v.netname), Cmd_Argv(2));
		NeoTFLogCommand(pEntity, tString);
		ClientPrint(&pTarget->v, HUD_PRINTTALK, tString);

		sprintf(tString, "Private msg to %s: %s\n", STRING(pTarget->v.netname), Cmd_Argv(2));
		ClientPrint(&pEntity->v, HUD_PRINTTALK, tString);
		return 0;
	}

	// neotf_csay "<text>" [r g b]							@ 1414
	// neotf_tsay "<text>" [r g b]							@ 1451
	if((ComW("neotf_csay") || ComW("neotf_tsay")) && Cmd_Argc() > 1 && Cmd_Argc() <= 5)
	{
		bool bTop = ComW("neotf_tsay");

		if(!NeoTFIsAuthorized(pEntity, AUTH_SAY))
			return 0;
		NeoTFLogCommand(pEntity, bTop ? "neotf_tsay" : "neotf_csay");

		r = 0;
		g = -1;		// default colour is 0,255,0
		b = 0;
		if(Cmd_Argc() == 5)
		{
			r = strtol(Cmd_Argv(2), NULL, 10);
			g = strtol(Cmd_Argv(3), NULL, 10);
			b = strtol(Cmd_Argv(4), NULL, 10);
		}

		memset(&tHud, 0, sizeof(tHud));
		tHud.x = bTop ? -3 : -1;	// verbatim from the binary; -1 == centred
		tHud.y = -1;
		tHud.effect = 0;
		tHud.r1 = tHud.r2 = (byte)r;
		tHud.g1 = tHud.g2 = (byte)g;
		tHud.b1 = tHud.b2 = (byte)b;
		tHud.a1 = tHud.a2 = 50;
		tHud.fadeinTime = 2;
		tHud.fadeoutTime = 2;
		tHud.holdTime = 5;
		tHud.fxTime = 0;
		tHud.channel = 1;

		UTIL_HudMessageAll(tHud, Cmd_Argv(1));
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_NOCLIP (8)
	// -------------------------------------------------------------------

	// neotf_noclip <player> [off]							@ 1488
	if(ComW("neotf_noclip"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_NOCLIP))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_noclip");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		if(!ntf_stricmp(Cmd_Argv(2), "off") && Cmd_Argc() > 1)
			pTarget->v.movetype = MOVETYPE_WALK;
		else
			pTarget->v.movetype = MOVETYPE_NOCLIP;

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_ADD (16)
	// -------------------------------------------------------------------

	// addhealth												@ 0009eed4
	//
	// Sits inside the neotf_noclip block in the binary rather than after it:
	// 0009eed4 falls out of the noclip arm straight into a strcmp of
	// Cmd_Argv(0) against "addhealth" (0009eee4), so it is a command word in
	// its own right. It takes no argument at all -- the amount is the
	// hard-coded 2000000.0 at flt_13AA54 (0009ef4a).
	if(ComW("addhealth") && IsAlive(pEntity))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_ADD))
			return 0;

		// 0009ef27 -- the binary reaches health through
		// CBaseEntity::Instance(pEntity)->pev, which is the same entvars.
		// 0009ef5c: and ah,45 / dec ah / cmp ah,40 / jb  ==  health > 0.
		pCEntity = CBaseEntity::Instance(pEntity);
		if(pCEntity->pev->health > 0)
			pCEntity->pev->health += 2000000.0;

		// 0009ef76 -- and then a Damage message with a random screen-space
		// direction, so the heal reads as a hit on the HUD.
		MESSAGE_BEGIN(MSG_ONE, ntfMsgIdDamage, NULL, pEntity);
			WRITE_BYTE(0);
			WRITE_BYTE(30);
			WRITE_LONG(1);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.x);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.y);
			WRITE_COORD(RANDOM_LONG(0, 256) + pEntity->v.origin.z);
		MESSAGE_END();

		NeoTFLogCommand(pEntity, "addhealth");			// 0009f067
		return 0;
	}

	// addarmor [amount]										@ 1550
	if(ComW("addarmor") && IsAlive(pEntity))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_ADD))
			return 0;
		if(pEntity->v.armorvalue >= 999)
			return 0;

		flVal = 200;
		if(Cmd_Argc() == 2)
		{
			flVal = (float)atof(Cmd_Argv(1));
			if(flVal < 0)
				flVal = 0;
			if(flVal <= 0)
				return 0;
		}
		else if(Cmd_Argc() != 1)
		{
			return 0;
		}

		if(pEntity->v.armorvalue + flVal > 999)
			pEntity->v.armorvalue = 999;
		else
			pEntity->v.armorvalue += flVal;

		UTIL_SpeakSoundPlayer(pEntity, "items/suitchargeok1");
		NeoTFLogCommand(pEntity, "addarmor");
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_GIVE (32) -- new in 1.9.
	//
	// Everything here is a TFC info_tfgoal handed to the target. The three
	// "timed bonus" commands build and fire the goal inline (they need to
	// keep the entity alive across a whole client loop, or to skip the
	// euser1 stamp); the rest go through NTF_SetUseITG.
	// -------------------------------------------------------------------

	// neotf_giveall_invul <duration>						@ 1592
	if(ComW("neotf_giveall_invul") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_giveall_invul");

		// BUG (reproduced): the duration is read from Cmd_Argv(2) even though
		// the block only runs at Cmd_Argc() == 2, so the argument is always
		// the empty string, strtol yields 0 and NTF_SetInputLimits clamps it
		// up to 1 second. Evidently intended: Cmd_Argv(1), as documented in
		// docs/ntf_admin_commands.txt ("neotf_giveall_invul 25").
		iVal = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 1, 30);

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
		NTF_Init_ITG(&itg);
		itg.wait = 0;
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 16;
		itg.invincible_finished = (float)iVal;
		strncpy(itg.message, "You've got Invinciblilty!!!", 511);
		itg.message[511] = 0;
		strcpy(itg.AP_speak, "you have superconducting(e30) health");
		strncpy(tName, STRING(pEntity->v.netname), 31);
		tName[31] = 0;

		NTF_Set_ITG_KeyVal(pEnt, itg);
		m_DispatchSpawn(pEnt);
		pEnt->v.euser1 = pEntity;
		pEnt->v.angles = g_vecZero;
		pEnt->v.origin = pEntity->v.origin;
		UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
		pEnt->v.spawnflags |= 0x40000000;
		NEOFLAG(pEnt, 3);
		SET_MODEL(pEnt, "models/nail.mdl");
		pEnt->v.renderamt = 0;
		pEnt->v.rendermode = kRenderTransColor;
		pEnt->v.renderfx = kRenderFxNone;

		sprintf(tString, "%s has given you invincibility for %d seconds\n", tName, iVal);
		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || !IsAlive(pPlayer))
				continue;

			m_DispatchUse(pEnt, pPlayer);
			if(ENTINDEX(pPlayer) == ENTINDEX(pEntity))
				NeoTFTalkEntity(pEntity, "Command Executed.\n");
			else
				NeoTFTalkEntity(pPlayer, tString);
		}

		pEnt->v.flags |= FL_KILLME;
		return 0;
	}

	// neotf_give_invul <player> <duration>					@ 1657
	if(ComW("neotf_give_invul") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname || !IsAlive(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		iVal = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 1, 30);

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
		NTF_Init_ITG(&itg);
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 16;
		itg.invincible_finished = (float)iVal;
		itg.wait = 30;
		strncpy(itg.message, "You've got Invinciblilty!!!", 511);
		itg.message[511] = 0;
		strcpy(itg.AP_speak, "you have superconducting(e30) health");
		strncpy(tName, STRING(pTarget->v.netname), 31);
		tName[31] = 0;
		sprintf(itg.b_b, "%s has Invinciblilty!!", tName);

		NTF_Set_ITG_KeyVal(pEnt, itg);
		m_DispatchSpawn(pEnt);
		m_DispatchUse(pEnt, pTarget);

		// NOTE: unlike neotf_giveall_invul this one never stamps euser1, so
		// the goal is not attributed to the admin who created it.
		pEnt->v.angles = g_vecZero;
		pEnt->v.origin = pEntity->v.origin;
		UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
		pEnt->v.spawnflags |= 0x40000000;
		NEOFLAG(pEnt, 3);
		SET_MODEL(pEnt, "models/nail.mdl");
		pEnt->v.renderamt = 0;
		pEnt->v.rendermode = kRenderTransColor;
		pEnt->v.renderfx = kRenderFxNone;
		pEnt->v.flags |= FL_KILLME;

		if(pTarget == pEntity)
		{
			NeoTFLogCommand(pEntity, "neotf_give_invul");
		}
		else
		{
			strncpy(tName, STRING(pEntity->v.netname), 31);
			sprintf(tString, "%s has given you invincibility for %d seconds\n", tName, iVal);
			NeoTFTalkEntity(pTarget, tString);
			NeoTFLogTriggerCommand(pEntity, "neotf_give_invul", pTarget);
		}
		return 0;
	}

	// neotf_give_quad <player> <duration>					@ 1728
	if(ComW("neotf_give_quad") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname || !IsAlive(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		iVal = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 1, 30);

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_tfgoal"));
		NTF_Init_ITG(&itg);
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 16;
		itg.super_damage_finished = (float)iVal;
		itg.wait = 30;
		strncpy(itg.message, "You've got QUAD!!!", 511);
		itg.message[511] = 0;
		strcpy(itg.AP_speak, "you have quantum damage");
		strncpy(tName, STRING(pTarget->v.netname), 31);
		tName[31] = 0;
		sprintf(itg.b_b, "%s has QUAD!!", tName);

		NTF_Set_ITG_KeyVal(pEnt, itg);
		m_DispatchSpawn(pEnt);
		m_DispatchUse(pEnt, pTarget);

		pEnt->v.angles = g_vecZero;
		pEnt->v.origin = pEntity->v.origin;
		UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
		pEnt->v.spawnflags |= 0x40000000;
		NEOFLAG(pEnt, 3);
		SET_MODEL(pEnt, "models/nail.mdl");
		pEnt->v.renderamt = 0;
		pEnt->v.rendermode = kRenderTransColor;
		pEnt->v.renderfx = kRenderFxNone;
		pEnt->v.flags |= FL_KILLME;

		if(pTarget == pEntity)
		{
			NeoTFLogCommand(pEntity, "neotf_give_quad");
		}
		else
		{
			strncpy(tName, STRING(pEntity->v.netname), 31);
			sprintf(tString, "%s has given you Quad damage for %d seconds\n", tName, iVal);
			NeoTFTalkEntity(pTarget, tString);
			NeoTFLogTriggerCommand(pEntity, "neotf_give_quad", pTarget);
		}
		return 0;
	}

	// neotf_give_grens <player> <gren1> <gren2>			@ 1799
	//
	// The doc calls this one "neotf_give_ammo" in its example line; the
	// command word really is neotf_give_grens.
	if(ComW("neotf_give_grens") && Cmd_Argc() == 4)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		r = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), -4, 4);
		g = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3), NULL, 10), -4, 4);
		if(!r && !g)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Both grenade types cannot be zero.\n");
			return 0;
		}

		NTF_Init_ITG(&itg);
		itg.wait = 5;
		itg.no_grenades_1 = r;
		itg.no_grenades_2 = g;
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 0;

		// Mixed signs (one zero, one negative) deliberately fall through
		// both arms and leave message/noise empty.
		if(r > 0 || g > 0)
		{
			strcpy(itg.message, "Grenades!!");
			strcpy(itg.noise, "weapons/scock1.wav");
		}
		else if(r < 0 && g < 0)
		{
			strcpy(itg.message, "Grenades??");
			strcpy(itg.noise, "common/wpn_denyselect.wav");
		}

		NTF_SetUseITG(pTarget, itg, true);

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_give_grens");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_give_grens", pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_give_ammo <player> <shells> <cells> <nails> <rockets>	@ 1858
	if(ComW("neotf_give_ammo") && Cmd_Argc() == 6)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		NTF_Init_ITG(&itg);
		itg.ammo_shells  = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), -200, 200);
		itg.ammo_cells   = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3), NULL, 10), -200, 200);
		itg.ammo_nails   = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(4), NULL, 10), -200, 200);
		itg.ammo_rockets = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5), NULL, 10), -50, 50);
		itg.wait = 5;
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 0;
		strcpy(itg.noise, "weapons/scock1.wav");

		NTF_SetUseITG(pTarget, itg, true);

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_give_ammo");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_give_ammo", pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_give_detpack <player>							@ 1909
	if(ComW("neotf_give_detpack") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname
			|| pTarget->v.playerclass != CLASS_DEMOMAN)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		NTF_Init_ITG(&itg);
		itg.wait = 5;
		itg.ammo_detpack = 1;
		itg.goal_activation = 0;
		itg.goal_effects = 1;
		itg.goal_result = 0;
		strcpy(itg.message, "Restocking Detpack!!");
		strcpy(itg.noise, "weapons/scock1.wav");

		NTF_SetUseITG(pTarget, itg, true);

		if(pTarget == pEntity)
		{
			NeoTFLogCommand(pEntity, "neotf_give_detpack");
		}
		else
		{
			strncpy(tName, STRING(pEntity->v.netname), 31);
			tName[31] = 0;
			sprintf(tText, "%s has given you A detpack.\n", tName);
			NeoTFTalkEntity(pTarget, tText);
			NeoTFLogTriggerCommand(pEntity, "neotf_give_detpack", pTarget);
		}
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_give_cure <player>								@ 1946
	//
	// The plague half is an ITG carrying three seconds of invulnerability --
	// TFC clears a medic infection the moment the player becomes invincible.
	// The biocannon half just kills the infection entity.
	if(ComW("neotf_give_cure") && Cmd_Argc() == 2)
	{
		bool bCured = false;

		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname || !IsAlive(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		if(NTF_IsInfected(pTarget))
		{
			NTF_Init_ITG(&itg);
			itg.wait = 5;
			itg.invincible_finished = 3;
			itg.goal_activation = 0;
			itg.goal_effects = 1;
			itg.goal_result = 0;
			NTF_SetUseITG(pTarget, itg, true);
			bCured = true;
		}
		else if(NeoTFHasMgInfection(pTarget))
		{
			UTIL_KillEntityByOwner(pTarget, 2, "ntf_biocannon_infection");
			bCured = true;
		}

		if(!bCured)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Player is not infected.\n");
			return 0;
		}

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_give_cure");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_give_cure", pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_give_weapon <player> <weapon id 1-18>			@ 1994
	if(ComW("neotf_give_weapon") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GIVE))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || !pTarget->v.netname || !IsAlive(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		iVal = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2), NULL, 10), 1, 18) - 1;

		if(UTIL_FindEntityByOwner(pTarget, 0, szTFCWeapons[iVal]))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Player already has this weapon.\n");
			return 0;
		}

		NeoTF_GiveNamedItem(pTarget, szTFCWeapons[iVal]);

		if(pTarget == pEntity)
		{
			sprintf(tString, "You gave yourself a \"%s\".\n", szTFCWeapons[iVal]);
			NeoTFTalkEntity(pEntity, tString);
			NeoTFLogCommand(pEntity, "neotf_give_weapon");
		}
		else
		{
			strncpy(tName, STRING(pEntity->v.netname), 31);
			tName[31] = 0;
			sprintf(tString, "%s has given you a \"%s\".\n", tName, szTFCWeapons[iVal]);
			NeoTFTalkEntity(pTarget, tString);

			tName[0] = 0;
			strncpy(tName, STRING(pTarget->v.netname), 31);
			tName[31] = 0;
			sprintf(tString, "You gave %s a \"%s\".\n", tName, szTFCWeapons[iVal]);
			NeoTFTalkEntity(pEntity, tString);
			NeoTFLogTriggerCommand(pEntity, "neotf_give_weapon", pTarget);
		}
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_GODMODE (64)
	// -------------------------------------------------------------------

	// togglegod											@ 2040
	if(ComW("togglegod") && IsAlive(pEntity))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GODMODE))
			return 0;
		NeoTFLogCommand(pEntity, "togglegod");

		if(pEntity->v.takedamage != 0)
		{
			pEntity->v.takedamage = DAMAGE_NO;
			NeoTFTalkEntity(pEntity, "> GODMODE is enabled.\n");
		}
		else
		{
			pEntity->v.takedamage = DAMAGE_AIM;
			NeoTFTalkEntity(pEntity, "> GODMODE is disabled.\n");
		}
		return 0;
	}

	// neotf_godmode <player> [off]							@ 2068
	if(ComW("neotf_godmode"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_GODMODE))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_godmode");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		if(!ntf_stricmp(Cmd_Argv(2), "off") && Cmd_Argc() > 1)
			pTarget->v.takedamage = DAMAGE_AIM;
		else
			pTarget->v.takedamage = DAMAGE_NO;

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_MAPENT (1024)
	// -------------------------------------------------------------------

	// neotf_opendoor										@ 2100
	// neotf_use_ent										@ 2154
	if(ComW("neotf_opendoor") || ComW("neotf_use_ent"))
	{
		bool bDoorOnly = ComW("neotf_opendoor");

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;
		NeoTFLogCommand(pEntity, bDoorOnly ? "neotf_opendoor" : "neotf_use_ent");

		pEnt = NeoTFFindEntityForward(pEntity, 4096);
		if(!pEnt)
			return 0;

		if(bDoorOnly)
		{
			if(!FStrEq(STRING(pEnt->v.classname), "func_door"))
				return 0;
		}
		else
		{
			if(FStrEq(STRING(pEnt->v.classname), "worldspawn"))
				return 0;
		}

		// Draw a beam from the admin's eyes to the entity so they can see
		// what they just poked.
		vecOrigin = VecBModelOrigin(pEnt);
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMPOINTS);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + pEntity->v.view_ofs.z);
			WRITE_COORD(vecOrigin.x);
			WRITE_COORD(vecOrigin.y);
			WRITE_COORD(vecOrigin.z);
			WRITE_SHORT(ntf_sprBeam);
			WRITE_BYTE(1);		// framestart
			WRITE_BYTE(0);		// framerate
			WRITE_BYTE(10);		// life
			WRITE_BYTE(20);		// width
			WRITE_BYTE(96);		// noise
			WRITE_BYTE(255);	// r
			WRITE_BYTE(255);	// g
			WRITE_BYTE(255);	// b
			WRITE_BYTE(255);	// brightness
			WRITE_BYTE(150);	// speed
		MESSAGE_END();

		m_DispatchUse(pEnt, pEnt);

		// Also fire everything sharing the entity's targetname.
		if(!FStrEq(STRING(pEnt->v.targetname), ""))
		{
			pTarget = NULL;
			while((pTarget = UTIL_FindEntityByString2(pTarget, "targetname", STRING(pEnt->v.targetname))) != NULL)
			{
				if(FNullEnt(pTarget))
					break;
				if(pTarget != pEnt)
					m_DispatchUse(pTarget, pTarget);
			}
		}
		return 0;
	}

	// neotf_ent_button <team> <make targetname?>			@ 2205
	//
	// Sticks a func_button in front of the admin wired to whatever brush
	// entity they are looking at.
	if(ComW("neotf_ent_button") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_ent_button");

		if(UTIL_GetEntityCtByOwner(pEntity, 1, "func_button") > 7)
		{
			NeoTFTalkEntity(pEntity, "ERROR: You have enough buttons created.\n");
			return 0;
		}

		pTarget = NeoTFFindEntityForward(pEntity, 512);
		if(!pTarget)
			return 0;
		if(!FStrEq(STRING(pTarget->v.classname), "func_door")
			&& !FStrEq(STRING(pTarget->v.classname), "func_door_rotating")
			&& !FStrEq(STRING(pTarget->v.classname), "func_breakable")
			&& !FStrEq(STRING(pTarget->v.classname), "func_conveyor")
			&& !FStrEq(STRING(pTarget->v.classname), "func_pendulum")
			&& !FStrEq(STRING(pTarget->v.classname), "func_plat")
			&& !FStrEq(STRING(pTarget->v.classname), "func_platrot")
			&& !FStrEq(STRING(pTarget->v.classname), "func_rotating"))
			return 0;

		vecOrigin = VecBModelOrigin(pTarget);
		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_BEAMPOINTS);
			WRITE_COORD(pEntity->v.origin.x);
			WRITE_COORD(pEntity->v.origin.y);
			WRITE_COORD(pEntity->v.origin.z + pEntity->v.view_ofs.z);
			WRITE_COORD(vecOrigin.x);
			WRITE_COORD(vecOrigin.y);
			WRITE_COORD(vecOrigin.z);
			WRITE_SHORT(ntf_sprBeam);
			WRITE_BYTE(1);		// framestart
			WRITE_BYTE(0);		// framerate
			WRITE_BYTE(10);		// life
			WRITE_BYTE(20);		// width
			WRITE_BYTE(96);		// noise
			WRITE_BYTE(255);	// r
			WRITE_BYTE(255);	// g
			WRITE_BYTE(255);	// b
			WRITE_BYTE(255);	// brightness
			WRITE_BYTE(150);	// speed
		MESSAGE_END();

		tText[0] = 0;
		tString[0] = 0;
		b = strtol(Cmd_Argv(2), NULL, 10) != 0;

		if(FStrEq(STRING(pTarget->v.targetname), "") && !b)
		{
			sprintf(tString, "ERROR: %s index %d has no Targetname, can't create button.\n",
				STRING(pTarget->v.classname), ENTINDEX(pTarget));
			NeoTFTalkEntity(pEntity, tString);
			UTIL_LogPrintf(tString);
			return 0;
		}
		if(FStrEq(STRING(pTarget->v.targetname), "") && b)
		{
			sprintf(tName, "%s-%s%d", STRING(pTarget->v.classname),
				NTF_RANDOM_STRING(4), ENTINDEX(pEntity));
			NeoTFSetEntKeyValue(pTarget, "targetname", tName);
			sprintf(tString, "ERROR: %s index %d has no Targetname,\ncreating name: %s\n",
				STRING(pTarget->v.classname), ENTINDEX(pTarget), tName);
			NeoTFTalkEntity(pEntity, tString);
			UTIL_LogPrintf(tString);
		}

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("func_button"));
		pEnt->v.spawnflags |= 1;
		SET_MODEL(pEnt, "models/computergibs.mdl");
		pEnt->v.origin = pEntity->v.origin;
		pEnt->v.mins = Vector(-2, -2, -2);
		pEnt->v.maxs = Vector(2, 2, 2);
		UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
		UTIL_SetSize(&pEnt->v, pEnt->v.mins, pEnt->v.maxs);

		tText[0] = 0;
		sprintf(tText, "%s-button", STRING(pTarget->v.targetname));
		NeoTFSetEntKeyValue(pEnt, "netname", tText);
		tText[0] = 0;
		sprintf(tText, "%s", STRING(pTarget->v.targetname));

		iVal = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1), NULL, 10), 0, 4);
		NeoTFSetEntKeyValue(pEnt, "owned_by", UTIL_dtos1(iVal));
		NeoTFSetEntKeyValue(pEnt, "team_no", UTIL_dtos1(iVal));
		NeoTFSetEntKeyValue(pEnt, "target", tText);
		NeoTFSetEntKeyValue(pEnt, "sounds", "0");
		NeoTFSetEntKeyValue(pEnt, "lip", "4");
		NeoTFSetEntKeyValue(pEnt, "wait", "3");
		NeoTFSetEntKeyValue(pEnt, "height", "128");
		NeoTFSetEntKeyValue(pEnt, "rotation", "0");
		NeoTFSetEntKeyValue(pEnt, "movesnd", "0");
		NeoTFSetEntKeyValue(pEnt, "stopsnd", "0");
		NeoTFSetEntKeyValue(pEnt, "volume", "0.5");
		NeoTFSetEntKeyValue(pEnt, "health", "0");
		NeoTFSetEntKeyValue(pEnt, "locked_sound", "0");
		NeoTFSetEntKeyValue(pEnt, "locked_sentence", "0");
		NeoTFSetEntKeyValue(pEnt, "unlocked_sound", "0");
		NeoTFSetEntKeyValue(pEnt, "unlocked_sentence", "0");
		NeoTFSetEntKeyValue(pEnt, "speed", "20");
		NeoTFSetEntKeyValue(pEnt, "style", "32");
		NeoTFSetEntKeyValue(pEnt, "angle", "0");
		NeoTFSetEntKeyValue(pEnt, "angles", "0 0 0");
		NeoTFSetEntKeyValue(pEnt, "model", "models/computergibs.mdl");

		m_DispatchSpawn(pEnt);
		pEnt->v.body = 8;
		pEnt->v.euser1 = pEntity;
		UTIL_SetOrigin(&pEnt->v, pEnt->v.origin);
		UTIL_SetSize(&pEnt->v, pEnt->v.mins, pEnt->v.maxs);
		NEOFLAG(pEnt, 3);
		pEnt->v.takedamage = DAMAGE_NO;
		pEnt->v.solid = SOLID_NOT;
		pEnt->v.movetype = MOVETYPE_NOCLIP;

		tString[0] = 0;
		sprintf(tString, "Created %s, Target: \"%s\"\n", STRING(pEnt->v.classname), tText);
		NeoTFTalkEntity(pEntity, tString);
		UTIL_LogPrintf(tString);
		return 0;
	}

	// neotf_triggerhurt <damage> ["<type>"]					@ 4161
	if(ComW("neotf_triggerhurt") && Cmd_Argc() > 1)
	{
		bool bTyped = false;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;

		if(UTIL_GetEntityCtByOwner(pEntity, 1, "trigger_hurt") > 9)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: You have enough Trigger Hurts.\n");
			return 0;
		}

		i = strtol(Cmd_Argv(1), NULL, 10);
		if(i > 1000)
			i = 1000;
		if(i <= 0)
			i = 1;

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("trigger_hurt"));
		if(Cmd_Argc() == 3)
		{
			NeoTFSetEntKeyValue(pEnt, "damagetype",
				UTIL_dtos1(NTF_TriggerHurtDamageType(Cmd_Argv(2))));
			bTyped = true;
		}

		m_DispatchSpawn(pEnt);
		pEnt->v.euser1 = pEntity;

		// The binary copies all three v_angle components, then zeroes pitch
		// and roll again. Kept verbatim -- only yaw survives.
		pEnt->v.angles.x = pEntity->v.v_angle.x;
		pEnt->v.angles.y = pEntity->v.v_angle.y;
		pEnt->v.angles.x = 0;
		pEnt->v.angles.z = pEntity->v.v_angle.z;
		pEnt->v.angles.z = 0;

		pEnt->v.dmg = (float)i;
		pEnt->v.origin = pEntity->v.origin;
		SET_MODEL(pEnt, "sprites/laserdot.spr");
		UTIL_SetSize(&pEnt->v, pEntity->v.mins, pEntity->v.maxs);
		pEnt->v.spawnflags |= 0x40000000;
		NEOFLAG(pEnt, 3);
		pEnt->v.renderamt = 255;
		pEnt->v.scale = 8;
		pEnt->v.rendermode = kRenderGlow;
		pEnt->v.renderfx = kRenderFxNoDissipation;
		if(pEnt->v.effects & EF_NODRAW)
			pEnt->v.effects &= ~EF_NODRAW;

		// "_TBD" is the binary's own log word for the typed variant.
		NeoTFLogCommand(pEntity, bTyped ? "neotf_triggerhurt_TBD" : "neotf_triggerhurt");
		return 0;
	}

	// neotf_set_triggerhurt "<type>" [damage]				@ 4308
	if(ComW("neotf_set_triggerhurt") && Cmd_Argc() > 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;

		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, "trigger_hurt")) != NULL)
		{
			NeoTFSetEntKeyValue(ENT(pCEntity->pev), "damagetype",
				UTIL_dtos1(NTF_TriggerHurtDamageType(Cmd_Argv(1))));

			if(Cmd_Argc() == 3)
			{
				i = strtol(Cmd_Argv(2), NULL, 10);
				if(i <= 0)
					i = 1;
				if(i > 1000)
					i = 1000;
				pCEntity->pev->dmg = (float)i;
			}
		}

		NeoTFLogCommand(pEntity, "neotf_set_triggerhurt");
		return 0;
	}

	// neotf_ammopack <health> <armor> <gren1> <gren2> <detpack>	@ 4439
	if(ComW("neotf_ammopack") && Cmd_Argc() == 6)
	{
		int iMine = 0;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;

		i = 0;
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByString(pCEntity, "netname", "ntf_ammopack")) != NULL)
		{
			if(FNullEnt(pCEntity->pev))
				break;
			if(pCEntity->pev->euser1 == pEntity)
				iMine++;
			i++;
		}

		if(i > 31)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Ammo pack limit reached.\n");
			return 0;
		}
		if(iMine > 7)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: You have enough Ammo packs.\n");
			return 0;
		}

		// Unclamped: NTF_SpawnAmmopack does its own limiting.
		NTF_SpawnAmmopack(pEntity,
			strtol(Cmd_Argv(1), NULL, 10),
			strtol(Cmd_Argv(2), NULL, 10),
			strtol(Cmd_Argv(3), NULL, 10),
			strtol(Cmd_Argv(4), NULL, 10),
			strtol(Cmd_Argv(5), NULL, 10) != 0);
		return 0;
	}

	// neotf_ammopack2 <health> <armor> <gren1> <gren2> <detpack>
	//                 <shells> <cells> <nails> <rockets> <team> <delay>
	// ntf_ammopack2 -- same block								@ 4482
	if((ComW("neotf_ammopack2") || ComW("ntf_ammopack2")) && Cmd_Argc() == 12)
	{
		int iMine = 0;

		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;

		i = 0;
		pCEntity = NULL;
		while((pCEntity = UTIL_FindEntityByString(pCEntity, "netname", "ntf_ammopack")) != NULL)
		{
			if(FNullEnt(pCEntity->pev))
				break;
			if(pCEntity->pev->euser1 == pEntity)
				iMine++;
			i++;
		}

		if(i > 31)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: Max Ammo pack limit reached.\n");
			return 0;
		}
		if(iMine > 7)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: You have enough Ammo packs.\n");
			return 0;
		}

		vecOrigin = pEntity->v.origin + Vector(0, 0, 40);
		vecColor = Vector(0, pEntity->v.v_angle.y, 0);		// reused as the angles

		pEnt = NTF_SpawnAmmoPack(pEntity, vecOrigin, vecColor,
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(1),  NULL, 10), -100, 100),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(2),  NULL, 10), -300, 300),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(3),  NULL, 10), -4, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(4),  NULL, 10), -4, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(5),  NULL, 10), 0, 1) != 0,
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(6),  NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(7),  NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(8),  NULL, 10), -200, 200),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(9),  NULL, 10), -50, 50),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(10), NULL, 10), 0, 4),
			(int)NTF_SetInputLimits((float)strtol(Cmd_Argv(11), NULL, 10), 10, 3600));

		if(!pEnt)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR spawning Ammo pack.\n");
			return 0;
		}

		pEnt->v.renderamt = 255;
		pEnt->v.rendermode = 8;		// out of range for kRender*; verbatim
		pEnt->v.renderfx = kRenderFxPulseFastWide;
		UTIL_SetSize(&pEnt->v, Vector(-8, -8, 0), Vector(8, 8, 16));
		NEOFLAG(pEnt, 3);
		return 0;
	}

	// neotf_trigger_teleport									@ 4616
	//
	// First use drops the exit (info_teleport_destination); every later use
	// drops an entrance (trigger_teleport) pointing at it.
	if(ComW("neotf_trigger_teleport"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_MAPENT))
			return 0;

		pTarget = UTIL_GetEntityByOwner(pEntity, 1, "info_teleport_destination");
		if(!pTarget)
		{
			tString[0] = 0;
			tText[0] = 0;

			pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_teleport_destination"));
			pEnt->v.origin = pEntity->v.origin;
			pEnt->v.angles.x = pEntity->v.v_angle.x;
			pEnt->v.angles.y = pEntity->v.v_angle.y;
			pEnt->v.angles.x = 0;
			pEnt->v.angles.z = pEntity->v.v_angle.z;
			pEnt->v.angles.z = 0;

			sprintf(tString, "%s", NTF_RANDOM_STRING(6));
			strcat(tString, UTIL_dtos1(ENTINDEX(pEntity)));
			NeoTFSetEntKeyValue(pEnt, "targetname", tString);

			UTIL_SetSize(&pEnt->v, pEntity->v.mins, pEntity->v.maxs);
			pEnt->v.spawnflags |= 0x40000000;
			SET_MODEL(pEnt, "sprites/laserdot.spr");
			m_DispatchSpawn(pEnt);
			pEnt->v.renderamt = 255;
			pEnt->v.scale = 8;
			pEnt->v.euser1 = pEntity;
			pEnt->v.effects |= EF_BRIGHTFIELD;
			pEnt->v.rendermode = kRenderGlow;
			pEnt->v.renderfx = kRenderFxNoDissipation;
			NEOFLAG(pEnt, 3);

			sprintf(tText, "Created Teleport Exit, Targetname: %s\n", tString);
			NeoTFTalkEntity(pEntity, tText);
			NeoTFLogCommand(pEntity, "trigger_teleport_exit");
			return 0;
		}

		if(UTIL_GetEntityCtByOwner(pEntity, 1, "trigger_teleport") > 3)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: You have enough Teleport Entrances.\n");
			return 0;
		}
		if(pTarget->v.euser1 != pEntity)
			return 0;

		vecOrigin = pTarget->v.origin - pEntity->v.origin;
		if(vecOrigin.Length() < 128)
		{
			NeoTFNoSpamTalkEntity(pEntity, "ERROR: You are too close to the Teleport Exit.\n");
			return 0;
		}

		tString[0] = 0;
		tText[0] = 0;
		sprintf(tString, "%s", STRING(pTarget->v.targetname));

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("trigger_teleport"));
		pEnt->v.origin = pEntity->v.origin;
		pEnt->v.angles = pTarget->v.angles;
		NeoTFSetEntKeyValue(pEnt, "target", tString);
		UTIL_SetSize(&pEnt->v, pEntity->v.mins, pEntity->v.maxs);
		pEnt->v.spawnflags |= 0x40000000;
		SET_MODEL(pEnt, "sprites/exit1.spr");
		m_DispatchSpawn(pEnt);

		pEnt->v.renderamt = 255;
		pEnt->v.frame = 0;
		pEnt->v.framerate = 1;
		pEnt->v.scale = 2;
		pEnt->v.euser1 = pEntity;
		pEnt->v.rendermode = kRenderGlow;
		pEnt->v.renderfx = kRenderFxNoDissipation;
		pEnt->v.sequence = 0;
		pEnt->v.animtime = gpGlobals->time;
		pEnt->v.nextthink = gpGlobals->time + 1;
		if(pEnt->v.effects & EF_NODRAW)
			pEnt->v.effects &= ~EF_NODRAW;
		NEOFLAG(pEnt, 3);

		NeoTFLogCommand(pEntity, "trigger_teleport_entrance");
		sprintf(tText, "Created Teleport Entrance, Target: %s\n", tString);
		NeoTFTalkEntity(pEntity, tText);
		return 0;
	}

	// -------------------------------------------------------------------
	// Monster / vehicle spawn family, 000a206f..000a4a9e
	// -------------------------------------------------------------------
	if(NTF_AdminMonsterCommands(pEntity))
		return 0;

	// -------------------------------------------------------------------
	// Map-entity spawn family (ntf_item_* / ntf_speedball), 000a4a9e..000a85a0
	// -------------------------------------------------------------------
	if(NTF_AdminMapEntCommands(pEntity))
		return 0;

	// -------------------------------------------------------------------
	// AUTH_FUN (2048)
	// -------------------------------------------------------------------

	// neotf_speaksound "<sentence>"						@ 4739
	if(ComW("neotf_speaksound") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_speaksound");

		strncpy(tString, Cmd_Argv(1), 511);
		tString[511] = 0;
		UTIL_SpeakSound(pEntity->v.origin, 512, 32, tString);
		return 0;
	}

	// neotf_supertrail [<radius> <glow> <white> <follow>]	@ 4750
	if(ComW("neotf_supertrail"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;

		if(Cmd_Argc() == 5)
		{
			int iRadius;

			UTIL_KillEntityByOwner(pEntity, 1, "ntf_supertrail");

			iRadius = strtol(Cmd_Argv(1), NULL, 10);
			if(iRadius <= 0)
				iRadius = 1;
			if(iRadius > 2048)
				iRadius = 2048;

			NeoTFSuperTrail(pEntity, iRadius,
				strtol(Cmd_Argv(2), NULL, 10) != 0,
				strtol(Cmd_Argv(3), NULL, 10) != 0,
				strtol(Cmd_Argv(4), NULL, 10) != 0);

			NeoTFLogCommand(pEntity, "neotf_supertrail");
			NeoTFTalkEntity(pEntity, "Command Executed.\n");
		}
		else if(Cmd_Argc() == 1)
		{
			UTIL_KillEntityByOwner(pEntity, 1, "ntf_supertrail");
			NeoTFTalkEntity(pEntity, "Removing SuperTrail...\n");
		}
		else
		{
			// 000aa9f3 .. 000aaa39 -- three usage lines are formatted into
			// the same buffer but only two are ever sent. DELIBERATE 1.9
			// BUG, reproduced: the "Where <radius>..." line is written at
			// 000aaa1e and then overwritten at 000aaa29 by the third line
			// without an intervening NeoTFTalkEntity, so the player never
			// sees it. (The "interger" spelling is the binary's too.)
			sprintf(tString, "Command Format: neotf_supertrail <radius> <glow> <white> <follow>\n");
			NeoTFTalkEntity(pEntity, tString);
			tString[0] = 0;
			sprintf(tString, "Where <radius> is an interger for length and\n");
			tString[0] = 0;
			sprintf(tString, " <glow> and <white> and <follow> are either 1 or 0\n");
			NeoTFTalkEntity(pEntity, tString);
		}
		return 0;
	}

	// neotf_antifreeze (duration)							@ 4790
	if(ComW("neotf_antifreeze") && Cmd_Argc() == 2)
	{
		int iTime;

		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;

		iTime = strtol(Cmd_Argv(1), NULL, 10);
		if(iTime <= 4)
			iTime = 5;
		if(iTime > 120)
			iTime = 120;

		if(!IsAlive(pEntity) || NeoTFIsInvulnerable(pEntity))
		{
			if(NeoTFIsInvulnerable(pEntity))
				NeoTFTalkEntity(pEntity, "> You have Antifreeze enabled already.\n");
			else
				NeoTFTalkEntity(pEntity, "> You must be alive to get Antifreeze.\n");
			return 0;
		}

		NeoTFLogCommand(pEntity, "neotf_antifreeze");
		NeoTFInvulnerableMarker(pEntity, (float)iTime);
		return 0;
	}

	// neotf_class <player> (classnumber)					@ 4815
	if(ComW("neotf_class") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_class");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		i = strtol(Cmd_Argv(2), NULL, 10);
		if(i < 1 || i > 11)
			i = RANDOM_LONG(1, 11);

		pTarget->v.playerclass = i;
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_team <player> (team)							@ 4837
	if(ComW("neotf_team"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_team");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));

		i = strtol(Cmd_Argv(2), NULL, 10);
		if(i < 1 || i > 4)
			i = RANDOM_LONG(1, 4);

		if(pTarget)
			pTarget->v.team = i;
		else
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
		return 0;
	}

	// neotf_lightstyle [(string)]							@ 4854
	if(ComW("neotf_lightstyle"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_lightstyle");

		if(Cmd_Argc() == 1)
		{
			LIGHT_STYLE(0, "m");
		}
		else if(Cmd_Argc() == 2)
		{
			strncpy(tString, Cmd_Argv(1), 32);
			tString[32] = 0;
			LIGHT_STYLE(0, tString);
		}
		return 0;
	}

	// neotf_fakedeath <killer> <victim> (weapon)			@ 4872
	if(ComW("neotf_fakedeath"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_fakedeath");

		pTarget = UTIL_FindPlayer(Cmd_Argv(2));		// victim
		pPlayer = UTIL_FindPlayer(Cmd_Argv(1));		// killer

		if(!pTarget || !pPlayer)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find matching Player(s).\n");
			return 0;
		}

		strncpy(tString, Cmd_Argv(3), 29);
		tString[29] = 0;

		MESSAGE_BEGIN(MSG_BROADCAST, ntfMsgIdDeathMsg);
			WRITE_BYTE(ENTINDEX(pPlayer));
			WRITE_BYTE(ENTINDEX(pTarget));
			WRITE_STRING(tString);
		MESSAGE_END();
		return 0;
	}

	// neotf_to <player>									@ 4901
	if(ComW("neotf_to") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_to");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}
		if(NeoTFIsFlagCarrier(pTarget))
		{
			NeoTFTalkEntity(pEntity, "WARNING: You may not teleport FLAGCARRIERS!\n");
			return 0;
		}

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z);
		MESSAGE_END();

		pTarget->v.origin = pEntity->v.origin;

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z);
		MESSAGE_END();

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_teleport <player> (x y z)						@ 4941
	if(ComW("neotf_teleport") && Cmd_Argc() == 5)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_teleport");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}
		if(NeoTFIsFlagCarrier(pTarget))
		{
			NeoTFTalkEntity(pEntity, "WARNING: You may not teleport FLAGCARRIERS!\n");
			return 0;
		}

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z);
		MESSAGE_END();

		pTarget->v.origin.x = (float)strtol(Cmd_Argv(2), NULL, 10);
		pTarget->v.origin.y = (float)strtol(Cmd_Argv(3), NULL, 10);
		pTarget->v.origin.z = (float)strtol(Cmd_Argv(4), NULL, 10);

		MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
			WRITE_BYTE(TE_TELEPORT);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z);
		MESSAGE_END();

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_speakall "<text>"								@ 4990
	if(ComW("neotf_speakall") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;

		strncpy(tString, Cmd_Argv(1), 1023);
		tString[1023] = 0;
		NeoTFLogCommand(pEntity, "neotf_speakall");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
				UTIL_ClientSpeak(pPlayer, tString);
		}
		return 0;
	}

	// neotf_glow <player> (r g b)							@ 5007
	// neotf_glow_all (r g b)								@ 5057
	if((ComW("neotf_glow") && Cmd_Argc() == 5) || (ComW("neotf_glow_all") && Cmd_Argc() == 4))
	{
		bool bAll = ComW("neotf_glow_all");
		int  iArg = bAll ? 1 : 2;

		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;
		NeoTFLogCommand(pEntity, bAll ? "neotf_glow_all" : "neotf_glow");

		flVal = (float)strtol(Cmd_Argv(iArg + 0), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.x = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(iArg + 1), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.y = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(iArg + 2), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.z = (float)(int)flVal;

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			if(bAll)
			{
				pTarget = INDEXENT(i);
				if(!pTarget || FStrEq(STRING(pTarget->v.netname), ""))
					continue;
			}
			else
			{
				pTarget = UTIL_FindPlayer(Cmd_Argv(1));
				if(!UTIL_IsValidEntity(pTarget))
				{
					NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
					return 0;
				}
			}

			pTarget->v.rendercolor = vecColor;
			// 000aba49 / 000abe99 -- the test is FVectorEq, not operator==.
			if(FVectorEq(vecColor, g_vecZero))
			{
				pTarget->v.renderamt = 255;
				pTarget->v.renderfx = kRenderFxNone;
				if(!NeoTFIsPlayerBot(pTarget))
					NeoTFTalkEntity(pTarget, "> You are no longer glowing.\n");
			}
			else
			{
				pTarget->v.renderamt = 128;
				pTarget->v.renderfx = kRenderFxGlowShell;
				if(!NeoTFIsPlayerBot(pTarget))
					NeoTFTalkEntity(pTarget, "> You are glowing.\n");
			}

			if(!bAll)
				break;
		}
		return 0;
	}

	// neotf_makelight									@ 5106
	// neotf_makelight <r> <g> <b> <radius>
	//
	// With no arguments this is an alias for neotf_kill_makelight -- note it
	// logs under THAT name, not its own. The four-argument form creates an
	// info_target, renames it "ntf_light" and lets the NeoTF think dispatcher
	// drive it: vuser1 is the colour, iuser1 the tick interval, iuser2 the
	// radius and fuser1 the next colour-change deadline.
	if(ComW("neotf_makelight"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_FUN))
			return 0;

		if(Cmd_Argc() == 1)
		{
			NTF_RemoveEntByOwner(pEntity, "ntf_light", "neotf_kill_makelight", REMOVE_BY_EUSER1);
			return 0;
		}
		if(Cmd_Argc() != 5)
			return 0;

		NeoTFLogCommand(pEntity, "neotf_makelight");

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
		m_DispatchSpawn(pEnt);
		pEnt->v.origin.x = pEntity->v.origin.x;
		pEnt->v.origin.y = pEntity->v.origin.y;
		pEnt->v.max_health = 1000000;
		pEnt->v.dmg = 1000000;
		pEnt->v.takedamage = DAMAGE_NO;
		pEnt->v.origin.z = pEntity->v.origin.z;
		pEnt->v.euser1 = pEntity;

		vecColor.x = (float)strtol(Cmd_Argv(1), NULL, 10);
		vecColor.y = (float)strtol(Cmd_Argv(2), NULL, 10);
		vecColor.z = (float)strtol(Cmd_Argv(3), NULL, 10);
		pEnt->v.vuser1 = vecColor;
		pEnt->v.iuser1 = 5;

		pEnt->v.iuser2 = (int)NTF_SetInputLimits((float)strtol(Cmd_Argv(4), NULL, 10), 10, 255);
		pEnt->v.fuser1 = (float)pEnt->v.iuser1 + gpGlobals->time;
		pEnt->v.nextthink = gpGlobals->time + 1;
		pEnt->v.classname = MAKE_STRING("ntf_light");
		NEOFLAG(pEnt, 3);
		NeoTFTalkEntity(pEntity, "Making Light...\n");
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_KICKBAN (4096)
	// -------------------------------------------------------------------

	// neotf_kick <player>									@ 5170
	if(ComW("neotf_kick"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_KICKBAN))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_kick");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}
		if(NeoTFIsPlayerBot(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Player is a BOT.\n");
			return 0;
		}

		sprintf(tString, "kick %s\n", STRING(pTarget->v.netname));
		SERVER_COMMAND(tString);
		NeoTFLogTriggerCommand(pEntity, "neotf_kick", pTarget);
		return 0;
	}

	// neotf_ban (minutes) "<ID>"							@ 5195
	if(ComW("neotf_ban"))
	{
		int iMinutes;

		if(!NeoTFIsAuthorized(pEntity, AUTH_KICKBAN))
			return 0;

		iMinutes = strtol(Cmd_Argv(1), NULL, 10);
		strncpy(tText, Cmd_Argv(2), 127);
		tText[127] = 0;

		if(Cmd_Argc() != 3 || iMinutes < 0)
		{
			NeoTFTalkEntity(pEntity, "Command Format: neotf_ban <minutes> \"<ID>\"\n");
			NeoTFTalkEntity(pEntity, "Where <minutes> is a positive interger for time duration in minutes,\n");
			NeoTFTalkEntity(pEntity, "and <ID> is the AUTHID or UNIQUEID of the player in quotes.\n");
			return 0;
		}

		pTarget = NULL;
		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), ""))
				continue;
			if(FStrEq(NTF_GetPlayerAuthID(pPlayer), tText))
			{
				pTarget = pPlayer;
				break;
			}
		}

		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player to Ban.\n");
			return 0;
		}

		sprintf(tString, "banid %d %s kick\n", iMinutes, tText);
		SERVER_COMMAND(tString);

		if(iMinutes)
		{
			sprintf(tString, "neotf_ban: %i Minutes\n", iMinutes);
			NeoTFLogTriggerCommand(pEntity, tString, pTarget);
		}
		else
		{
			// 0 minutes == permanent, so persist it to banned.cfg
			SERVER_COMMAND("writeid\n");
			NeoTFLogTriggerCommand(pEntity, "neotf_ban: Permanant", pTarget);
		}
		return 0;
	}

	// neotf_unban "<ID>"									@ 5259
	if(ComW("neotf_unban"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_KICKBAN))
			return 0;

		strncpy(tText, Cmd_Argv(1), 127);
		tText[127] = 0;

		if(Cmd_Argc() != 2)
		{
			NeoTFTalkEntity(pEntity, "Command Format: neotf_unban \"<ID>\"\n");
			NeoTFTalkEntity(pEntity, "Where <ID> is the AUTHID or UNIQUEID of the player in quotes.\n");
			return 0;
		}

		sprintf(tString, "removeid %s\n", tText);
		SERVER_COMMAND(tString);

		sprintf(tString, "neotf_unban: %s\n", tText);
		NeoTFLogCommand(pEntity, tString);
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_EXEC (8192)
	//
	// NOTE the ordering in the binary: the forbidden-command test runs BEFORE
	// the auth check, so even an unauthorised player's attempt is logged.
	// -------------------------------------------------------------------

	// neotf_execall (command)								@ 5284
	// neotf_exec <player> (command)						@ 5321
	// neotf_execteam (team) (command)						@ 5351
	if(ComW("neotf_execall")
		|| (ComW("neotf_exec") && Cmd_Argc() == 3)
		|| (ComW("neotf_execteam") && Cmd_Argc() == 3))
	{
		// NTF_IsBadExecCmd is __FPc (char *), but Cmd_Args() is const char *.
		if(NTF_IsBadExecCmd((char *)Cmd_Args()))
		{
			SERVER_PRINT("ERROR: Refusing Forbidden EXEC command.\n");
			UTIL_LogPrintf("[NEOTF] Refusing Forbidden EXEC command from \"%s<%d><%s><%s>\"\n",
				STRING(pEntity->v.netname),
				GETPLAYERUSERID(pEntity),
				NTF_GetPlayerAuthID(pEntity),
				NeoTFGetTeamName(pEntity->v.team));
			NeoTFTalkEntity(pEntity, "ERROR: Refusing Forbidden EXEC command.\n");
			return 0;
		}

		if(!NeoTFIsAuthorized(pEntity, AUTH_EXEC))
			return 0;

		if(ComW("neotf_execall"))
		{
			NeoTFLogCommand(pEntity, "neotf_execall");
			for(i = 1; i <= gpGlobals->maxClients; i++)
			{
				pPlayer = INDEXENT(i);
				if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
				{
					sprintf(tString, "%s\n", Cmd_Argv(1));
					NeoTFExecClientCommand(pPlayer, tString);
				}
			}
			NeoTFTalkEntity(pEntity, "Command Executed.\n");
		}
		else if(ComW("neotf_exec"))
		{
			NeoTFLogCommand(pEntity, "neotf_exec");
			pTarget = UTIL_FindPlayer(Cmd_Argv(1));
			if(!UTIL_IsValidEntity(pTarget) || NeoTFIsPlayerBot(pTarget))
			{
				NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
				return 0;
			}
			sprintf(tString, "%s\n", Cmd_Argv(2));
			NeoTFExecClientCommand(pTarget, tString);
			NeoTFTalkEntity(pEntity, "Command Executed.\n");
		}
		else
		{
			int iTeam = strtol(Cmd_Argv(1), NULL, 10);
			if(iTeam < 1 || iTeam > 4)
			{
				NeoTFTalkEntity(pEntity, "ERROR: Invalid Team number.\n");
				return 0;
			}
			NeoTFLogCommand(pEntity, "neotf_execteam");
			for(i = 1; i <= gpGlobals->maxClients; i++)
			{
				pPlayer = INDEXENT(i);
				if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "")
					&& !NeoTFIsPlayerBot(pPlayer) && pPlayer->v.team == iTeam)
				{
					sprintf(tString, "%s\n", Cmd_Argv(2));
					NeoTFExecClientCommand(pPlayer, tString);
				}
			}
			NeoTFTalkEntity(pEntity, "Command Executed.\n");
		}
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_PASS (16384)
	// -------------------------------------------------------------------

	// neotf_map <mapname>									@ 5383
	if(ComW("neotf_map"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_PASS))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_map");

		strncpy(tText, Cmd_Argv(1), 199);
		tText[199] = 0;
		sprintf(tString, "changelevel %s\n", tText);
		SERVER_COMMAND(tString);
		return 0;
	}

	// neotf_pass <password>								@ 5395
	if(ComW("neotf_pass"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_PASS))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_pass");
		CVAR_SET_STRING("sv_password", Cmd_Argv(1));
		return 0;
	}

	// neotf_nopass											@ 5404
	if(ComW("neotf_nopass"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_PASS))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_nopass");
		CVAR_SET_STRING("sv_password", "");
		return 0;
	}

	// neotf_teamplay (setting)								@ 5412
	if(ComW("neotf_teamplay") && Cmd_Argc() == 2)
	{
		int iCurrent;
		int iNew;

		if(!NeoTFIsAuthorized(pEntity, AUTH_PASS))
			return 0;

		strncpy(tText, Cmd_Argv(1), 127);
		tText[127] = 0;

		iCurrent = (int)CVAR_GET_FLOAT("mp_teamplay");

		if(FStrEq(tText, "default"))				iNew = 21;
		else if(FStrEq(tText, "deathmatch"))		iNew = 0;
		else if(FStrEq(tText, "teamkill"))			iNew = 11;
		else if(FStrEq(tText, "restore"))			iNew = MapStart;
		else if(FStrEq(tText, "nodamage"))			iNew = 1301;
		else if(FStrEq(tText, "mirrordamage"))		iNew = 175381;
		else										iNew = -1;

		if(iNew > -1 && iNew != iCurrent)
		{
			CVAR_SET_STRING("mp_teamplay", UTIL_dtos1(iNew));
			sprintf(tString, "neotf_teamplay %d\n", iNew);
			NeoTFLogCommand(pEntity, tString);
		}
		return 0;
	}

	// -------------------------------------------------------------------
	// AUTH_LLAMACTRL (32768)
	// -------------------------------------------------------------------

	// neotf_weaponstrip <player>							@ 5457
	if(ComW("neotf_weaponstrip") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}
		if(NeoTFIsPlayerBot(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: This command cannot be used on Bots!\n");
			return 0;
		}
		if(!IsAlive(pEntity))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Cannot strip weapons from dead Player.\n");
			return 0;
		}

		pEnt = CREATE_NAMED_ENTITY(MAKE_STRING("player_weaponstrip"));
		pEnt->v.origin = pEntity->v.origin;
		UTIL_SetSize(&pEnt->v, pEntity->v.mins, pEntity->v.maxs);
		NEOFLAG(pEnt, 1);
		m_DispatchSpawn(pEnt);
		m_DispatchTouch(pEnt, pTarget);
		m_DispatchUse(pEnt, pTarget);
		pEnt->v.flags |= FL_KILLME;

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_weaponstrip");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_weaponstrip", pTarget);
		return 0;
	}

	// neotf_anydeath <player> (0-6)						@ 5503
	if(ComW("neotf_anydeath") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		i = strtol(Cmd_Argv(2), NULL, 10);
		if(i <= 0)
			i = 0;
		if(i > 6)
			i = RANDOM_LONG(0, 6);

		if(pTarget && IsAlive(pTarget))
		{
			NeoTFKillThisPlayer(pTarget, i);
			if(pTarget == pEntity)
				NeoTFLogCommand(pEntity, "neotf_anydeath");
			else
				NeoTFLogTriggerCommand(pEntity, "neotf_anydeath", pTarget);
		}
		return 0;
	}

	// neotf_anydeath_all									@ 5526
	if(ComW("neotf_anydeath_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_anydeath_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && IsAlive(pPlayer))
				NeoTFKillThisPlayer(pPlayer, RANDOM_LONG(1, 6));
		}
		return 0;
	}

	// neotf_plague_all										@ 5543
	if(ComW("neotf_plague_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_plague_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && !NeoTFHasMgInfection(pPlayer) && !NeoTFIsPlayerBot(pPlayer))
				NeoTFBioCannonInfect(pPlayer, pPlayer);
		}
		return 0;
	}

	// neotf_plague <player>								@ 5557
	if(ComW("neotf_plague") && Cmd_Argc() == 2)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}
		if(NeoTFHasMgInfection(pTarget))
		{
			NeoTFTalkEntity(pEntity, "Target is already infected.\n");
			return 0;
		}

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_plague");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_plague", pTarget);
		NeoTFBioCannonInfect(pTarget, pTarget);
		return 0;
	}

	// neotf_llama <player> [off]							@ 5586
	if(ComW("neotf_llama") && Cmd_Argc() > 1)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_llama");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Enter a specific player to llama/unllama.\n");
			return 0;
		}

		index = ENTINDEX(pTarget);

		if(FStrEq(Cmd_Argv(2), "off"))
		{
			if(!EntInfo2[index].Llama)
				return 0;

			EntInfo2[index].Llama = 0;
			(*g_engfuncs.pfnSetClientKeyValue)(index,
				(*g_engfuncs.pfnGetInfoKeyBuffer)(pTarget), "name", "Not_A_LLama");
			NeoTFSetEntKeyValue(pTarget, "name", "Not_A_LLama");
			NeoTFLogTriggerCommand(pEntity, "neotf_llama_off", pTarget);
		}
		else
		{
			if(EntInfo2[index].Llama == 1)
			{
				NeoTFTalkEntity(pEntity, "ERROR: Player already llamafied.\n");
				return 0;
			}

			EntInfo2[index].Llama = 1;
			(*g_engfuncs.pfnSetClientKeyValue)(index,
				(*g_engfuncs.pfnGetInfoKeyBuffer)(pTarget), "name", "LLama");
			NeoTFSetEntKeyValue(pTarget, "name", "LLama");
			NeoTFLogTriggerCommand(pEntity, "neotf_llama", pTarget);
		}

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_gag <player> [off]								@ 5632
	if(ComW("neotf_gag"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_gag");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "Enter a player to gag/ungag.\n");
			return 0;
		}

		index = ENTINDEX(pTarget);

		if(FStrEq(Cmd_Argv(2), "off"))
		{
			if(EntInfo2[index].Gagged == 1)
			{
				EntInfo2[index].Gagged = 0;
				NeoTFTalkEntity(pEntity, "Player un-gagged.\n");
				NeoTFLogTriggerCommand(pEntity, "neotf_gag_off", pTarget);
			}
		}
		else if(EntInfo2[index].Gagged)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Player already gagged.\n");
		}
		else
		{
			EntInfo2[index].Gagged = 1;
			NeoTFTalkEntity(pEntity, "Player gagged.\n");
			NeoTFLogTriggerCommand(pEntity, "neotf_gag", pTarget);
		}
		return 0;
	}

	// neotf_screenfade <player> (r g b) (alpha)			@ 5668
	// neotf_screenfade_all (r g b) (alpha)					@ 5704
	if((ComW("neotf_screenfade") && Cmd_Argc() == 6)
		|| (ComW("neotf_screenfade_all") && Cmd_Argc() == 5))
	{
		bool bAll = ComW("neotf_screenfade_all");
		int  iArg = bAll ? 1 : 2;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		flVal = (float)strtol(Cmd_Argv(iArg + 0), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.x = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(iArg + 1), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.y = (float)(int)flVal;
		flVal = (float)strtol(Cmd_Argv(iArg + 2), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);
		vecColor.z = (float)(int)flVal;

		a = strtol(Cmd_Argv(iArg + 3), NULL, 10);

		if(bAll)
		{
			NeoTFLogCommand(pEntity, "neotf_screenfade_all");
			UTIL_ScreenFadeAll(vecColor, 5, 2, a, 0);
		}
		else
		{
			NeoTFLogCommand(pEntity, "neotf_screenfade");
			pTarget = UTIL_FindPlayer(Cmd_Argv(1));
			if(UTIL_IsValidEntity(pTarget))
			{
				UTIL_ScreenFade(CBaseEntity::Instance(pTarget), vecColor, 5, 2, a, 0);
				NeoTFTalkEntity(pEntity, "Command Executed.\n");
			}
		}
		return 0;
	}

	// neotf_fov_all (integer)								@ 5729
	if(ComW("neotf_fov_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_fov_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "") && !NeoTFIsPlayerBot(pPlayer))
			{
				sprintf(tString, "fov \"%s\"\n", Cmd_Argv(1));
				NeoTFExecClientCommand(pPlayer, tString);
			}
		}
		return 0;
	}

	// neotf_fov <player> (integer)							@ 5747
	if(ComW("neotf_fov"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		// The binary really does log this one as "neotf_fov_all".
		NeoTFLogCommand(pEntity, "neotf_fov_all");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!UTIL_IsValidEntity(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		sprintf(tString, "fov \"%s\"\n", Cmd_Argv(2));
		NeoTFExecClientCommand(pTarget, tString);
		return 0;
	}

	// neotf_slap <player>									@ 6244
	// neotf_slap_all										@ 5766
	if(ComW("neotf_slap") || ComW("neotf_slap_all"))
	{
		bool bAll = ComW("neotf_slap_all");

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		if(bAll)
			NeoTFLogCommand(pEntity, "neotf_slap_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			if(bAll)
			{
				pTarget = INDEXENT(i);
				if(!pTarget || FStrEq(STRING(pTarget->v.netname), "") || NeoTFIsPlayerBot(pTarget))
					continue;
			}
			else
			{
				pTarget = UTIL_FindPlayer(Cmd_Argv(1));
				if(!UTIL_IsValidEntity(pTarget))
				{
					NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
					return 0;
				}
				UTIL_EmitPlayerPainSound(pTarget);
			}

			if(pTarget->v.health > 10)
				pTarget->v.health -= 10;

			pTarget->v.velocity.x += (int)RANDOM_FLOAT(-800, 800);
			pTarget->v.velocity.y += (int)RANDOM_FLOAT(-800, 800);
			if(pTarget->v.velocity.z < 200)
				pTarget->v.velocity.z += (int)RANDOM_FLOAT(500, 600);
			else
				pTarget->v.velocity.z -= (int)RANDOM_FLOAT(500, 600);

			if(!bAll)
			{
				NeoTFLogTriggerCommand(pEntity, "neotf_slap", pTarget);
				break;
			}
		}
		return 0;
	}

	// neotf_velocity <player> (x y z)						@ 5822
	if(ComW("neotf_velocity"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_velocity");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!UTIL_IsValidEntity(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		pTarget->v.velocity.x += (float)strtol(Cmd_Argv(2), NULL, 10);
		pTarget->v.velocity.y += (float)strtol(Cmd_Argv(3), NULL, 10);
		pTarget->v.velocity.z += (float)strtol(Cmd_Argv(4), NULL, 10);
		return 0;
	}

	// neotf_velocity_all (x y z)							@ 5844
	if(ComW("neotf_velocity_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_velocity_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), "") || NeoTFIsPlayerBot(pPlayer))
				continue;

			pPlayer->v.velocity.x += (float)strtol(Cmd_Argv(1), NULL, 10);
			pPlayer->v.velocity.y += (float)strtol(Cmd_Argv(2), NULL, 10);
			pPlayer->v.velocity.z += (float)strtol(Cmd_Argv(3), NULL, 10);
		}
		return 0;
	}

	// neotf_punchangle <player> (x y z)					@ 5865
	if(ComW("neotf_punchangle"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_punchangle");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		pTarget->v.punchangle.x = (float)strtol(Cmd_Argv(2), NULL, 10);
		pTarget->v.punchangle.y = (float)strtol(Cmd_Argv(3), NULL, 10);
		pTarget->v.punchangle.z = (float)strtol(Cmd_Argv(4), NULL, 10);
		return 0;
	}

	// neotf_punchangle_all (x y z)							@ 5893
	if(ComW("neotf_punchangle_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_punchangle_all");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), "") || NeoTFIsPlayerBot(pPlayer))
				continue;

			pPlayer->v.punchangle.x = (float)strtol(Cmd_Argv(1), NULL, 10);
			pPlayer->v.punchangle.y = (float)strtol(Cmd_Argv(2), NULL, 10);
			pPlayer->v.punchangle.z = (float)strtol(Cmd_Argv(3), NULL, 10);
		}
		return 0;
	}

	// neotf_classlock <player> <class|off>					@ 5914
	if(ComW("neotf_classlock") && Cmd_Argc() == 3)
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || !pTarget->v.team || FStrEq(STRING(pTarget->v.netname), "") || !pTarget->v.playerclass)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Valid Player.\n");
			return 0;
		}

		index = ENTINDEX(pTarget);

		if(!strtol(Cmd_Argv(2), NULL, 10) || !ntf_stricmp(Cmd_Argv(2), "off"))
		{
			if(EntInfo2[index].ClassLock <= 0)
			{
				NeoTFTalkEntity(pEntity, "ERROR: Player not Class Locked.\n");
				return 0;
			}
			EntInfo2[index].ClassLock = 0;
			NeoTFTalkEntity(pEntity, "Command Executed.\n");
			return 0;
		}

		if(!UTIL_IsInputNumber(Cmd_Argv(2)))
		{
			NeoTFTalkEntity(pEntity, "ERROR: You must input a class number.\n");
			return 0;
		}

		flVal = (float)strtol(Cmd_Argv(2), NULL, 10);
		NTF_SetInputLimits(flVal, 1, 11);
		if((int)flVal == 10)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Invalid class number: 10.\n");
			return 0;
		}

		// Bounce the target through a random class first so the client-side
		// class change actually takes.
		sprintf(tString, "%s\n", TFC_Classes[5 * RANDOM_LONG(1, 9)]);
		NeoTFExecClientCommand(pTarget, tString);

		EntInfo2[index].ClassLock = (int)flVal;
		if(NTF_ClassLock(pTarget))
			NeoTFTalkEntity(pEntity, "Command Executed.\n");

		if(pTarget == pEntity)
			NeoTFLogCommand(pEntity, "neotf_classlock");
		else
			NeoTFLogTriggerCommand(pEntity, "neotf_classlock", pTarget);
		return 0;
	}

	// neotf_civall [on|off]								@ 5967
	if(ComW("neotf_civall") && Cmd_Argc() > 0 && Cmd_Argc() <= 2)
	{
		bool bLock = false;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		if(Cmd_Argc() == 2)
		{
			if(!strtol(Cmd_Argv(1), NULL, 10) || !ntf_stricmp(Cmd_Argv(1), "off"))
			{
				for(i = 1; i <= gpGlobals->maxClients; i++)
				{
					pPlayer = INDEXENT(i);
					if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "")
						&& pPlayer->v.playerclass == CLASS_CIVILIAN)
						EntInfo2[ENTINDEX(pPlayer)].ClassLock = 0;
				}
				NeoTFLogCommand(pEntity, "neotf_civall_off");
				return 0;
			}

			if(strtol(Cmd_Argv(1), NULL, 10) > 0 || !ntf_stricmp(Cmd_Argv(1), "on"))
				bLock = true;
		}

		NeoTFLogCommand(pEntity, bLock ? "neotf_civall_classlock" : "neotf_civall");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), "")
				|| pPlayer->v.playerclass == CLASS_CIVILIAN)
				continue;

			if(bLock)
				EntInfo2[ENTINDEX(pPlayer)].ClassLock = CLASS_CIVILIAN;
			pPlayer->v.playerclass = CLASS_CIVILIAN;
			ClientKill(pPlayer);
		}
		return 0;
	}

	// neotf_civteam (team) [on|off]						@ 6008
	if(ComW("neotf_civteam") && Cmd_Argc() > 1 && Cmd_Argc() <= 3)
	{
		bool bLock = false;
		int  iTeam;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		iTeam = strtol(Cmd_Argv(1), NULL, 10);
		if(iTeam < 1 || iTeam > 4)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Invalid team.\n");
			return 0;
		}

		if(Cmd_Argc() == 3)
		{
			if(!strtol(Cmd_Argv(2), NULL, 10) || !ntf_stricmp(Cmd_Argv(2), "off"))
			{
				for(i = 1; i <= gpGlobals->maxClients; i++)
				{
					pPlayer = INDEXENT(i);
					if(pPlayer && !FStrEq(STRING(pPlayer->v.netname), "")
						&& pPlayer->v.playerclass == CLASS_CIVILIAN
						&& pPlayer->v.team == iTeam)
						EntInfo2[ENTINDEX(pPlayer)].ClassLock = 0;
				}
				NeoTFLogCommand(pEntity, "neotf_civteam_off");
				return 0;
			}

			if(strtol(Cmd_Argv(2), NULL, 10) > 0 || !ntf_stricmp(Cmd_Argv(2), "on"))
				bLock = true;
		}

		NeoTFLogCommand(pEntity, bLock ? "neotf_civteam_classlock" : "neotf_civteam");

		for(i = 1; i <= gpGlobals->maxClients; i++)
		{
			pPlayer = INDEXENT(i);
			if(!pPlayer || FStrEq(STRING(pPlayer->v.netname), "")
				|| pPlayer->v.playerclass == CLASS_CIVILIAN
				|| pPlayer->v.team != iTeam)
				continue;

			if(bLock)
				EntInfo2[ENTINDEX(pPlayer)].ClassLock = CLASS_CIVILIAN;
			pPlayer->v.playerclass = CLASS_CIVILIAN;
			ClientKill(pPlayer);
		}

		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_civ <player> [on|off]							@ 6057
	if(ComW("neotf_civ") && Cmd_Argc() > 1 && Cmd_Argc() <= 3)
	{
		bool bLock = false;

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!pTarget || FStrEq(STRING(pTarget->v.netname), ""))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		index = ENTINDEX(pTarget);

		if(Cmd_Argc() == 3)
		{
			if(!strtol(Cmd_Argv(2), NULL, 10) || !ntf_stricmp(Cmd_Argv(2), "off"))
			{
				EntInfo2[index].ClassLock = 0;
				NeoTFLogCommand(pEntity, "neotf_civ_off");
				return 0;
			}

			if(strtol(Cmd_Argv(2), NULL, 10) > 0 || !ntf_stricmp(Cmd_Argv(2), "on"))
				bLock = true;
		}

		if(pTarget->v.playerclass == CLASS_CIVILIAN)
		{
			NeoTFTalkEntity(pEntity, "ERROR: Player already Civilian class.\n");
			return 0;
		}

		if(bLock)
		{
			if(pTarget == pEntity)
				NeoTFLogCommand(pEntity, "neotf_civ_lock");
			else
				NeoTFLogTriggerCommand(pEntity, "neotf_civ_lock", pTarget);
			EntInfo2[index].ClassLock = CLASS_CIVILIAN;
		}
		else if(pTarget == pEntity)
		{
			NeoTFLogCommand(pEntity, "neotf_civ");
		}
		else
		{
			NeoTFLogTriggerCommand(pEntity, "neotf_civ", pTarget);
		}

		pTarget->v.playerclass = CLASS_CIVILIAN;
		ClientKill(pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_slay <player> (r g b)							@ 6114
	if(ComW("neotf_slay"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_slay");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!UTIL_IsValidEntity(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		ClientKill(pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");

		// Lightning bolt out of the sky. The binary really does use MSG_PAS
		// with a NULL origin here.
		MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY);
			WRITE_BYTE(TE_LIGHTNING);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z - 32);
			WRITE_COORD(pTarget->v.origin.x);
			WRITE_COORD(pTarget->v.origin.y);
			WRITE_COORD(pTarget->v.origin.z + 1024);
			WRITE_BYTE(strtol(Cmd_Argv(2), NULL, 10));
			WRITE_BYTE(strtol(Cmd_Argv(3), NULL, 10));
			WRITE_BYTE(strtol(Cmd_Argv(4), NULL, 10));
			WRITE_SHORT(ntf_sprBeam);
		MESSAGE_END();
		return 0;
	}

	// neotf_slay2 <player>									@ 6153
	if(ComW("neotf_slay2"))
	{
		static const int iSlay2[3][6] =
		{
			// life  width  noise  r    g    b
			{  10,   100,   20,    64,  128, 128 },
			{  10,   100,   30,    64,  96,  96  },
			{  10,   100,   40,    96,  64,  64  }
		};

		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;
		NeoTFLogCommand(pEntity, "neotf_slay2");

		pTarget = UTIL_FindPlayer(Cmd_Argv(1));
		if(!UTIL_IsValidEntity(pTarget))
		{
			NeoTFTalkEntity(pEntity, "ERROR: Could not find Player.\n");
			return 0;
		}

		pTarget->v.velocity.z += (int)RANDOM_FLOAT(1100, 1200);

		for(i = 0; i < 3; i++)
		{
			MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
				WRITE_BYTE(TE_BEAMPOINTS);
				WRITE_COORD(pEntity->v.origin.x);
				WRITE_COORD(pEntity->v.origin.y);
				WRITE_COORD(pEntity->v.origin.z + 48);
				WRITE_COORD(pTarget->v.origin.x);
				WRITE_COORD(pTarget->v.origin.y);
				WRITE_COORD(pTarget->v.origin.z + 32);
				WRITE_SHORT(ntf_sprBeam);
				WRITE_BYTE(1);					// framestart
				WRITE_BYTE(iSlay2[i][0]);		// framerate
				WRITE_BYTE(iSlay2[i][1]);		// life
				WRITE_BYTE(iSlay2[i][2]);		// width
				WRITE_BYTE(iSlay2[i][3]);		// noise
				WRITE_BYTE(iSlay2[i][4]);		// r
				WRITE_BYTE(iSlay2[i][5]);		// g
				WRITE_BYTE(255);				// b
				WRITE_BYTE(255);				// brightness
				WRITE_BYTE(100);				// speed
			MESSAGE_END();
		}

		ClientKill(pTarget);
		NeoTFTalkEntity(pEntity, "Command Executed.\n");
		return 0;
	}

	// neotf_concussioneffect_all (0-255)					@ 6305
	if(ComW("neotf_concussioneffect_all"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LLAMACTRL))
			return 0;

		flVal = (float)strtol(Cmd_Argv(1), NULL, 10);
		NTF_SetInputLimits(flVal, 0, 255);

		sprintf(tString, "neotf_concussioneffect_all %d", (int)flVal);
		NeoTFLogCommand(pEntity, tString);

		MESSAGE_BEGIN(MSG_BROADCAST, ntfMsgIdConcuss);
			WRITE_BYTE((int)flVal);
		MESSAGE_END();
		return 0;
	}

	return 0;
}
void NeoTF_ImpulseCommand(edict_t *pEntity)
{
	if(FStrEq(Cmd_Argv(0), "ntf_impulse"))
		NTF_SetPlayerVars(pEntity);
}

int NeoTF_SayGagCheck(edict_t *pEntity)
{
	if(FStrEq(Cmd_Argv(0), "say") || FStrEq(Cmd_Argv(0), "say_team"))
	{
		if(EntInfo2[ENTINDEX(pEntity)].Gagged)
		{
			NeoTFNoSpamTalkEntity(pEntity, "You are currently gagged.\n");
			return 1;
		}
	}

	return 0;
}

int NeoTF_DevInfoCommands(edict_t *pEntity)
{
	char         tString[8192];
	CBaseEntity *pCMe;
	CBaseEntity *pCEntity;

	if(FStrEq(Cmd_Argv(0), "area") && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 1;

		NeoTFLogCommand(pEntity, "area");
		AreaDefPrintInfo(pEntity);
	}

	if(FStrEq(Cmd_Argv(0), "entinfo") && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 1;

		NeoTFLogCommand(pEntity, "entinfo");

		pCMe = CBaseEntity::Instance(pEntity);
		tString[0] = '\0';
		pCEntity = NULL;

		while((pCEntity = UTIL_FindEntityByClassname(pCEntity, Cmd_Argv(1))) != NULL)
		{
			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <%s ent index: %d> <owner ent index: %d> <controller: %d/%d/%d/%d>\n",
			        STRING(pCEntity->pev->classname),
			        ENTINDEX(pCEntity->pev->pContainingEntity),
			        pCEntity->pev->owner ? ENTINDEX(pCEntity->pev->owner) : -1,
			        pCEntity->pev->controller[0], pCEntity->pev->controller[1],
			        pCEntity->pev->controller[2], pCEntity->pev->controller[3]);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <globalname: %s> <target: %s> <targetname: %s> <Watertype: %d>\n",
			        STRING(pCEntity->pev->globalname), STRING(pCEntity->pev->target),
			        STRING(pCEntity->pev->targetname), pCEntity->pev->watertype);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <Waterlevel: %d> <netname: %s> <message: %s> <noise: %s>\n",
			        pCEntity->pev->waterlevel, STRING(pCEntity->pev->netname),
			        STRING(pCEntity->pev->message), STRING(pCEntity->pev->noise));
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <iuser: %d/%d/%d/%d> <fuser: %f/%f/%f/%f>\n",
			        pCEntity->pev->iuser1, pCEntity->pev->iuser2,
			        pCEntity->pev->iuser3, pCEntity->pev->iuser4,
			        pCEntity->pev->fuser1, pCEntity->pev->fuser2,
			        pCEntity->pev->fuser3, pCEntity->pev->fuser4);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <euser: %d/%d/%d/%d> <chain: %d>\n",
			        pCEntity->pev->euser1 ? ENTINDEX(pCEntity->pev->euser1) : -1,
			        pCEntity->pev->euser2 ? ENTINDEX(pCEntity->pev->euser2) : -1,
			        pCEntity->pev->euser3 ? ENTINDEX(pCEntity->pev->euser3) : -1,
			        pCEntity->pev->euser4 ? ENTINDEX(pCEntity->pev->euser4) : -1,
			        pCEntity->pev->chain ? ENTINDEX(pCEntity->pev->chain) : -1);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <groundentity index: %d> <dmg_inflictor index: %d> <playerclass: %d> <gravity: %f>\n",
			        pCEntity->pev->groundentity ? ENTINDEX(pCEntity->pev->groundentity) : -1,
			        pCEntity->pev->dmg_inflictor ? ENTINDEX(pCEntity->pev->dmg_inflictor) : -1,
			        pCEntity->pev->playerclass, pCEntity->pev->gravity);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <enemy index: %d> <aiment index: %d> <ContainingEntity index: %d>\n",
			        pCEntity->pev->enemy ? ENTINDEX(pCEntity->pev->enemy) : -1,
			        pCEntity->pev->aiment ? ENTINDEX(pCEntity->pev->aiment) : -1,
			        pCEntity->pev->pContainingEntity ? ENTINDEX(pCEntity->pev->pContainingEntity) : -1);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <team: %d> <colormap: %d> <health: %f> <dmg: %f> <armorvalue: %f>\n",
			        pCEntity->pev->team, pCEntity->pev->colormap, pCEntity->pev->health,
			        pCEntity->pev->dmg, pCEntity->pev->armorvalue);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <dmgtime: %3.1f> <teleport_time: %3.1f> <air_finished: %3.1f>\n <pain_finished: %3.1f> <radsuit_finished: %3.1f>\n",
			        pCEntity->pev->dmgtime, pCEntity->pev->teleport_time,
			        pCEntity->pev->air_finished, pCEntity->pev->pain_finished,
			        pCEntity->pev->radsuit_finished);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <angles: (%f, %f, %f)> <origin: (%f, %f, %f)>\n",
			        pCEntity->pev->angles.x, pCEntity->pev->angles.y, pCEntity->pev->angles.z,
			        pCEntity->pev->origin.x, pCEntity->pev->origin.y, pCEntity->pev->origin.z);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <velocity: (%0.2f, %0.2f, %0.2f)> Movetype: %d\n",
			        pCEntity->pev->velocity.x, pCEntity->pev->velocity.y,
			        pCEntity->pev->velocity.z, pCEntity->pev->movetype);
			pCMe->PrintConsole(tString);

			tString[0] = '\0';
			sprintf(tString, "[NEOTF] <model: %s> <skin: %d> <sequence: %d> <gamestate %d> <maxspeed: %d>\n\n",
			        STRING(pCEntity->pev->model), pCEntity->pev->skin,
			        pCEntity->pev->sequence, pCEntity->pev->gamestate,
			        (int)pCEntity->pev->maxspeed);
			pCMe->PrintConsole(tString);
		}
	}

	if(FStrEq(Cmd_Argv(0), "entinfo2") && (Features & FEAT_DEVMODE))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_DEVSTUFF))
			return 1;

		NeoTFLogCommand(pEntity, "entinfo2");

		pCMe = CBaseEntity::Instance(pEntity);
		tString[0] = '\0';

		int iCount = 0;
		pCEntity = NULL;

		do
		{
			pCEntity = UTIL_FindEntityInSphere(pCEntity, pEntity->v.origin, 8192.0);
			if(!pCEntity)
				break;

			if(pCEntity->pev->owner == pEntity)
			{
				tString[0] = '\0';
				sprintf(tString, "[NEOTF]  <Classname: %s> <Ent index: %d> <globalname: %s> <health: %f> <damage: %f> <armorvalue: %f> <netname: %s>\n",
				        STRING(pCEntity->pev->classname),
				        ENTINDEX(pCEntity->pev->pContainingEntity),
				        STRING(pCEntity->pev->globalname),
				        pCEntity->pev->health,
				        pCEntity->pev->dmg,
				        pCEntity->pev->armorvalue,
				        STRING(pCEntity->pev->netname));
				pCMe->PrintTalk(tString);
				UTIL_LogPrintf(tString);
				iCount++;
			}
		}
		while(iCount <= 10);
	}

	return 0;
}

int NeoTF_ToggleClipAnglesCommands(edict_t *pEntity)
{
	char tString[256];

	if(FStrEq(Cmd_Argv(0), "toggleclip"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_NOCLIP))
			return 1;

		NeoTFLogCommand(pEntity, "togglenoclip");

		if(pEntity->v.movetype == MOVETYPE_NOCLIP)
		{
			pEntity->v.movetype = MOVETYPE_WALK;
			NeoTFTalkEntity(pEntity, "> NOCLIP is disabled.\n");
		}
		else if(pEntity->v.movetype == MOVETYPE_WALK)
		{
			pEntity->v.movetype = MOVETYPE_NOCLIP;
			NeoTFTalkEntity(pEntity, "> NOCLIP is enabled.\n");
		}
	}

	if(FStrEq(Cmd_Argv(0), "angles") || FStrEq(Cmd_Argv(0), "ntf_status"))
	{
		if(!NeoTFIsAuthorized(pEntity, AUTH_LOWLEVEL))
			return 1;

		NeoTFLogCommand(pEntity, "angles/position info");

		int iYaw = (int)UTIL_AngleMod(pEntity->v.angles.y);

		int iAngX = (int)pEntity->v.angles.x;
		int iAngY = (int)pEntity->v.angles.y;
		int iAngZ = (int)pEntity->v.angles.z;

		int iOrgX = (int)pEntity->v.origin.x;
		int iOrgY = (int)pEntity->v.origin.y;
		int iOrgZ = (int)pEntity->v.origin.z;

		tString[0] = '\0';
		sprintf(tString, "Player Angles  X: %d Y: %d Z: %d.\n", iAngX, iAngY, iAngZ);
		NeoTFTalkEntity(pEntity, tString);

		tString[0] = '\0';
		sprintf(tString, "Yawangle (world) : %d\n", iYaw);
		NeoTFTalkEntity(pEntity, tString);

		tString[0] = '\0';
		sprintf(tString, "Origin  X: %d Y: %d Z: %d.\n", iOrgX, iOrgY, iOrgZ);
		NeoTFTalkEntity(pEntity, tString);
	}

	return 0;
}

char welcomeMsg[NTF_MAX_WELCOME_LINES][NTF_WELCOME_LINE_LEN];

void NeoTFReadWelcomeMsg(void)
{
	char src[NTF_WELCOME_LINE_LEN];
	FILE *fp;
	int   i;

	for(i = 0; i < NTF_MAX_WELCOME_LINES; i++)
		memset(welcomeMsg[i], 0, NTF_WELCOME_LINE_LEN);

	fp = fopen("tfc/addons/NeoTF/ntf_welcome.txt", "rt");

	if(!fp)
	{
		if(Features & FEAT_DEVMODE)
			UTIL_LogPrintf("[NEOTF] File ntf_welcome.txt not found - no welcome message will be printed.\n");
		return;
	}

	i = -1;

	while(fgets(src, NTF_WELCOME_LINE_LEN - 1, fp))
	{
		if(++i == NTF_MAX_WELCOME_LINES)
		{
			UTIL_LogPrintf("[NEOTF] Welcome message is limited to %d lines!\n", NTF_MAX_WELCOME_LINES);
			fclose(fp);
			return;
		}

		strcpy(welcomeMsg[i], src);

		if(CVAR_GET_FLOAT("ntf_feature_devmode") > 1)
			UTIL_LogPrintf("[NEOTF] Welcome # %d: %s", i, src);
	}

	fclose(fp);
}

void NeoTFWelcomeMsg(edict_t *pEntity)
{
	char tString[NTF_WELCOME_LINE_LEN];
	int  i = 0;

	if(welcomeMsg[0][0])
	{
		do
		{
			CLIENT_PRINTF(pEntity, print_console, welcomeMsg[i]);
			i++;
		}
		while(i <= NTF_MAX_WELCOME_LINES - 1 && welcomeMsg[i][0]);
	}

	snprintf(tString, NTF_WELCOME_LINE_LEN,
	         "\n[NEOTF] Version %s - %s - type 'ntf_help' for help\n\n",
	         "1.9.0", "http://www.planetneotf.com");

	CLIENT_PRINTF(pEntity, print_console, tString);
}