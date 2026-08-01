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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

	fp = fopen(NTF_AUTHFILE, "r");
	if(!fp)
	{
		UTIL_LogPrintf("[NEOTF] Unable to open %s.  No authentication will be performed.\n", NTF_AUTHFILE);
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

	UTIL_LogPrintf("[NEOTF] Read %d entries from %s\n", count, NTF_AUTHFILE);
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
// NeoTFLogTriggerCommand @ 000b1178
//
// INFERRED. This function is one of the 62 that failed to decompile; the
// mangled name gives the signature (edict_t *, char *, edict_t *) and every
// call site passes (admin, command, target). The HL "triggered ... against"
// log line below is the standard engine form and matches the shape of the log
// samples quoted in docs/ntf_admin_commands.txt. Verify against the
// disassembly before trusting the exact wording.
//-----------------------------------------------------------------------------
void NeoTFLogTriggerCommand(edict_t *pEntity, char *pszCmd, edict_t *pTarget){
	if(FNullEnt(pTarget))
	{
		NeoTFLogCommand(pEntity, pszCmd);
		return;
	}

	UTIL_LogPrintf("\"%s<%d><%s><%s>\" triggered \"%s\" against \"%s<%d><%s><%s>\"\n",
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
// NTF_ServerLogCommand @ 000b21a4
//
// INFERRED. Also one of the failed decompiles (the pseudo file is a stub).
// Every call site passes either NULL -- meaning the HLDS console issued the
// command -- or the player the command acted on. Behaviour below follows from
// the call sites in NTF_SVCon*() plus NTF_RemoveEnt @ 000b1874, which uses
// NTF_ServerLogCommand(NULL, "ntfsv_removeent") in exactly the place the
// player path uses NeoTFLogCommand().
//-----------------------------------------------------------------------------
void NTF_ServerLogCommand(edict_t *pEntity, char *pszCmd){
	if(FNullEnt(pEntity))
	{
		UTIL_LogPrintf("\"Console<0><Console><Console>\" triggered \"%s\"\n", pszCmd);
		return;
	}

	NeoTFLogCommand(pEntity, pszCmd);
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
// binary walks off_14D924 in strides of 3 pointers for indices 0..3). The
// actual dev STEAM ids live in .rodata and are NOT reproduced here -- fill
// szNTFDevTeam in once you decide whether to keep the feature.
//-----------------------------------------------------------------------------
#define NTF_DEV_TEAM_SIZE 4

const char *szNTFDevTeamID[NTF_DEV_TEAM_SIZE]   = { "", "", "", "" };
const char *szNTFDevTeamName[NTF_DEV_TEAM_SIZE] = { "", "", "", "" };
const char *szNTFDevTeamPos[NTF_DEV_TEAM_SIZE]  = { "", "", "", "" };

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
//-----------------------------------------------------------------------------
void NeoTFWriteMsg(void)
{
	FILE		*fp;
	ntfmsg_t	*msg;
	char		tString[1024];

	fp = fopen(NTF_MSGFILE, "w");
	if(!fp)
	{
		UTIL_LogPrintf("[NEOTF] Failed to open '%s' for writing!\n", NTF_MSGFILE);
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

	fp = fopen(NTF_MSGFILE, "r");
	if(!fp)
	{
		if(Features & FEAT_DEVMODE)
			UTIL_LogPrintf("[NEOTF] Failed to open '%s' for reading!\n", NTF_MSGFILE);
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
// AUTH_SAY. Recovered from the call graph and the strings around 00089a5c;
// the body itself was not read out of the disassembly, so the usage strings
// below are INFERRED from the sibling ntf_deletemsg / ntf_replymsg handlers.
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
		NeoTFConsoleOutput(pEntity, "Usage: ntf_msg <steamid|ip> \"<message>\"\n");
		return;
	}

	NeoTFStoreMsg(Cmd_Argv(1), Cmd_Argv(2), pEntity);
	NeoTFConsoleOutput(pEntity, "Message stored.\n");
	NeoTFCheckForMsg(NULL);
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
	edict_t		*pEnt;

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
			pEnt = NULL;
			while((pEnt = UTIL_FindEntityByClassname(pEnt, "ntf_admincam")) != NULL)
			{
				if(pEnt->v.owner == pEntity)
					pEnt->v.iuser3++;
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

	// "generic" is compared and the result thrown away; every unrecognised
	// word lands here too.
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
			NeoTFTalkEntity(pEntity, "Command Format: neotf_supertrail <radius> <glow> <white> <follow>\n");
			NeoTFTalkEntity(pEntity, " <glow> and <white> and <follow> are either 1 or 0\n");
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
			if(vecColor == g_vecZero)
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
