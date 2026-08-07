//=============================================================================
// meta_api.cpp - Metamod plugin entry points (NeoTF 1.9.0)
//
// NeoTF 1.1 had no Metamod support at all; it arrived in 1.6, contributed by
// RedFox of FoxBot ("Big thanks to RedFox (of FoxBot, http://www.foxbot.net)
// for coding the metamod integration!" -- ntf_changelog.txt, Beta Release 1.6).
// The shape below is therefore FoxBot's meta_api.cpp, with NeoTF's own values
// substituted in.
//
// Everything here was read out of the shipped NeoTF_i486.so:
//   * Meta_Query   @ the binary: stores pPlugInfo and gpMetaUtilFuncs, returns 1
//   * Meta_Attach  @ the binary: null-checks pMGlobals then pFunctionTable,
//                   LOG_ERRORs via gpMetaUtilFuncs+8, qmemcpy's 0x20 bytes
//                   (== sizeof(META_FUNCTIONS), 8 pointers)
//   * Meta_Detach  @ the binary: returns 1 unconditionally
//   * Meta_Init    @ the binary: sets mr_meta = 1
//   * Plugin_info  read field-by-field out of .data
//   * gMetaFunctionTable slots resolved through .rel.data relocations -- the
//     file image is all zeroes because these are load-time relocated
//=============================================================================

#include <extdll.h>
#include <meta_api.h>

// True when running under Metamod, false when loaded standalone as the game
// DLL. NeoTF has supported both since 1.6.
bool mr_meta = false;

//-----------------------------------------------------------------------------
// Only three of the eight slots are populated in 1.9.0. Confirmed by reading
// the R_386_32 relocations against gMetaFunctionTable in .rel.data -- reading
// the raw .data bytes shows all NULL and is misleading.
//
// Note NeoTF uses the OLD GetEntityAPI (HL SDK 1) rather than GetEntityAPI2,
// and takes no _Post hook on it, but DOES take both engine hooks.
//-----------------------------------------------------------------------------
static META_FUNCTIONS gMetaFunctionTable =
{
	GetEntityAPI,				// pfnGetEntityAPI				HL SDK; called before game DLL
	NULL,						// pfnGetEntityAPI_Post			META; called after game DLL
	NULL,						// pfnGetEntityAPI2				HL SDK2; called before game DLL
	NULL,						// pfnGetEntityAPI2_Post		META; called after game DLL
	NULL,						// pfnGetNewDLLFunctions		HL SDK2; called before game DLL
	NULL,						// pfnGetNewDLLFunctions_Post	META; called after game DLL
	GetEngineFunctions,			// pfnGetEngineFunctions		META; called before HL engine
	GetEngineFunctions_Post,	// pfnGetEngineFunctions_Post	META; called after HL engine
};

//-----------------------------------------------------------------------------
// Read field-by-field out of .data. Note the date is the build date of the
// shipped DLL (Dec 27 2004), which is later than the 1.9.0 release date given
// in the changelog (16 Dec 2004) -- the original used a literal string here,
// not __DATE__, so it is reproduced literally.
//
// loadable/unloadable were both 2 == PT_CHANGELEVEL.
//-----------------------------------------------------------------------------
plugin_info_t Plugin_info =
{
	META_INTERFACE_VERSION,			// ifvers        ("5:10" in the shipped build)
	"NeoTF",						// name
	"1.9.0",						// version
	"Dec 27 2004",					// date
	"NeoTF-DEV-Team",				// author
	"http://www.planetneotf.com",	// url
	"NEOTF",						// logtag
	PT_CHANGELEVEL,					// (when) loadable
	PT_CHANGELEVEL,					// (when) unloadable
};

meta_globals_t *gpMetaGlobals;		// metamod globals
gamedll_funcs_t *gpGamedllFuncs;	// gameDLL function tables
mutil_funcs_t *gpMetaUtilFuncs;		// metamod utility functions

//-----------------------------------------------------------------------------
// Called by Metamod before Meta_Attach, purely to note that we are running as
// a plugin rather than as the game DLL.
//-----------------------------------------------------------------------------
void Meta_Init(void)
{
	mr_meta = true;
}

C_DLLEXPORT int Meta_Query(char *ifvers, plugin_info_t **pPlugInfo, mutil_funcs_t *pMetaUtilFuncs)
{
	*pPlugInfo = &Plugin_info;
	gpMetaUtilFuncs = pMetaUtilFuncs;

	// NOTE(1.9 port): the shipped Meta_Query does NOT compare ifvers against
	// Plugin_info.ifvers -- it stores and returns 1 unconditionally. FoxBot's
	// version logs a mismatch warning here; NeoTF's does not, so no check is
	// reproduced.
	return TRUE;
}

C_DLLEXPORT int Meta_Attach(PLUG_LOADTIME now, META_FUNCTIONS *pFunctionTable,
							meta_globals_t *pMGlobals, gamedll_funcs_t *pGamedllFuncs)
{
	if(!pMGlobals)
	{
		LOG_ERROR(PLID, "Meta_Attach called with null pMGlobals");
		return FALSE;
	}

	gpMetaGlobals = pMGlobals;

	if(!pFunctionTable)
	{
		LOG_ERROR(PLID, "Meta_Attach called with null pFunctionTable");
		return FALSE;
	}

	memcpy(pFunctionTable, &gMetaFunctionTable, sizeof(META_FUNCTIONS));
	gpGamedllFuncs = pGamedllFuncs;

	return TRUE;
}

C_DLLEXPORT int Meta_Detach(PLUG_LOADTIME now, PL_UNLOAD_REASON reason)
{
	// The shipped Meta_Detach returns 1 unconditionally and ignores both
	// arguments.
	return TRUE;
}

//=============================================================================
// Metamod engine-function interception, reversed from NeoTF_i486.so 1.9.
// meta_engfuncs routes every engine call through engine.cpp's pfn* wrappers.
// Those wrappers are NOT passthroughs: pfnWriteString and pfnWriteByte carry
// real gameplay logic, sixteen more carry the ntf_logengmsg message log, and
// every one of them supercedes the engine call under Metamod. The _Post table
// carries only pfnRegUserMsg_Post.
//=============================================================================
#include "engine.h"

extern bool mr_meta;                 // meta_api.cpp
extern int  meta_post;               // engine.cpp -- ONE shared global (0014DB40).
                                     // It was `static` here, so engine.cpp's
                                     // pfnRegUserMsg saw a different object and
                                     // its post-hook re-entry branch, the one
                                     // that latches the message_* ids, was
                                     // unreachable.

// pfnGetPlayerAuthId @0x11ce44 -- supercede under Metamod, else the real authid.
const char *pfnGetPlayerAuthId(edict_t *e)
{
	if(!mr_meta)
		return (*g_engfuncs.pfnGetPlayerAuthId)(e);
	gpMetaGlobals->mres = MRES_HANDLED;
	return NULL;
}

// pfnRegUserMsg_Post @0x11c554 -- re-register the message so NeoTF learns its id.
int pfnRegUserMsg_Post(const char *pszName, int iSize)
{
	meta_post = 1;
	pfnRegUserMsg(pszName, iSize);
	meta_post = 0;
	gpMetaGlobals->mres = MRES_HANDLED;
	return 0;
}

static enginefuncs_t meta_engfuncs;
static enginefuncs_t meta_engfuncs_post;

static void InitMetaEngineFuncs(void)
{
	meta_engfuncs.pfnPrecacheModel = pfnPrecacheModel;
	meta_engfuncs.pfnPrecacheSound = pfnPrecacheSound;
	meta_engfuncs.pfnSetModel = pfnSetModel;
	meta_engfuncs.pfnModelIndex = pfnModelIndex;
	meta_engfuncs.pfnModelFrames = pfnModelFrames;
	meta_engfuncs.pfnSetSize = pfnSetSize;
	meta_engfuncs.pfnChangeLevel = pfnChangeLevel;
	meta_engfuncs.pfnGetSpawnParms = pfnGetSpawnParms;
	meta_engfuncs.pfnSaveSpawnParms = pfnSaveSpawnParms;
	meta_engfuncs.pfnVecToYaw = pfnVecToYaw;
	meta_engfuncs.pfnVecToAngles = pfnVecToAngles;
	meta_engfuncs.pfnMoveToOrigin = pfnMoveToOrigin;
	meta_engfuncs.pfnChangeYaw = pfnChangeYaw;
	meta_engfuncs.pfnChangePitch = pfnChangePitch;
	meta_engfuncs.pfnFindEntityByString = pfnFindEntityByString;
	meta_engfuncs.pfnGetEntityIllum = pfnGetEntityIllum;
	meta_engfuncs.pfnFindEntityInSphere = pfnFindEntityInSphere;
	meta_engfuncs.pfnFindClientInPVS = pfnFindClientInPVS;
	meta_engfuncs.pfnEntitiesInPVS = pfnEntitiesInPVS;
	meta_engfuncs.pfnMakeVectors = pfnMakeVectors;
	meta_engfuncs.pfnAngleVectors = pfnAngleVectors;
	meta_engfuncs.pfnCreateEntity = pfnCreateEntity;
	meta_engfuncs.pfnRemoveEntity = pfnRemoveEntity;
	meta_engfuncs.pfnCreateNamedEntity = pfnCreateNamedEntity;
	meta_engfuncs.pfnMakeStatic = pfnMakeStatic;
	meta_engfuncs.pfnEntIsOnFloor = pfnEntIsOnFloor;
	meta_engfuncs.pfnDropToFloor = pfnDropToFloor;
	meta_engfuncs.pfnWalkMove = pfnWalkMove;
	meta_engfuncs.pfnSetOrigin = pfnSetOrigin;
	meta_engfuncs.pfnEmitSound = pfnEmitSound;
	meta_engfuncs.pfnEmitAmbientSound = pfnEmitAmbientSound;
	meta_engfuncs.pfnTraceLine = pfnTraceLine;
	meta_engfuncs.pfnTraceToss = pfnTraceToss;
	meta_engfuncs.pfnTraceMonsterHull = pfnTraceMonsterHull;
	meta_engfuncs.pfnTraceHull = pfnTraceHull;
	meta_engfuncs.pfnTraceModel = pfnTraceModel;
	meta_engfuncs.pfnTraceTexture = pfnTraceTexture;
	meta_engfuncs.pfnTraceSphere = pfnTraceSphere;
	meta_engfuncs.pfnGetAimVector = pfnGetAimVector;
	meta_engfuncs.pfnServerCommand = pfnServerCommand;
	meta_engfuncs.pfnServerExecute = pfnServerExecute;
	meta_engfuncs.pfnClientCommand = pfnClientCommand;
	meta_engfuncs.pfnParticleEffect = pfnParticleEffect;
	meta_engfuncs.pfnLightStyle = pfnLightStyle;
	meta_engfuncs.pfnDecalIndex = pfnDecalIndex;
	meta_engfuncs.pfnPointContents = pfnPointContents;
	meta_engfuncs.pfnMessageBegin = pfnMessageBegin;
	meta_engfuncs.pfnMessageEnd = pfnMessageEnd;
	meta_engfuncs.pfnWriteByte = pfnWriteByte;
	meta_engfuncs.pfnWriteChar = pfnWriteChar;
	meta_engfuncs.pfnWriteShort = pfnWriteShort;
	meta_engfuncs.pfnWriteLong = pfnWriteLong;
	meta_engfuncs.pfnWriteAngle = pfnWriteAngle;
	meta_engfuncs.pfnWriteCoord = pfnWriteCoord;
	meta_engfuncs.pfnWriteString = pfnWriteString;
	meta_engfuncs.pfnWriteEntity = pfnWriteEntity;
	meta_engfuncs.pfnCVarRegister = pfnCVarRegister;
	meta_engfuncs.pfnCVarGetFloat = pfnCVarGetFloat;
	meta_engfuncs.pfnCVarGetString = pfnCVarGetString;
	meta_engfuncs.pfnCVarSetFloat = pfnCVarSetFloat;
	meta_engfuncs.pfnCVarSetString = pfnCVarSetString;
	meta_engfuncs.pfnPvAllocEntPrivateData = pfnPvAllocEntPrivateData;
	meta_engfuncs.pfnPvEntPrivateData = pfnPvEntPrivateData;
	meta_engfuncs.pfnFreeEntPrivateData = pfnFreeEntPrivateData;
	meta_engfuncs.pfnSzFromIndex = pfnSzFromIndex;
	meta_engfuncs.pfnAllocString = pfnAllocString;
	meta_engfuncs.pfnGetVarsOfEnt = pfnGetVarsOfEnt;
	meta_engfuncs.pfnPEntityOfEntOffset = pfnPEntityOfEntOffset;
	meta_engfuncs.pfnEntOffsetOfPEntity = pfnEntOffsetOfPEntity;
	meta_engfuncs.pfnIndexOfEdict = pfnIndexOfEdict;
	meta_engfuncs.pfnPEntityOfEntIndex = pfnPEntityOfEntIndex;
	meta_engfuncs.pfnFindEntityByVars = pfnFindEntityByVars;
	meta_engfuncs.pfnGetModelPtr = pfnGetModelPtr;
	meta_engfuncs.pfnRegUserMsg = pfnRegUserMsg;
	meta_engfuncs.pfnAnimationAutomove = pfnAnimationAutomove;
	meta_engfuncs.pfnGetBonePosition = pfnGetBonePosition;
	meta_engfuncs.pfnFunctionFromName = pfnFunctionFromName;
	meta_engfuncs.pfnNameForFunction = pfnNameForFunction;
	meta_engfuncs.pfnClientPrintf = pfnClientPrintf;
	meta_engfuncs.pfnServerPrint = pfnServerPrint;
	meta_engfuncs.pfnGetAttachment = pfnGetAttachment;
	meta_engfuncs.pfnCRC32_Init = pfnCRC32_Init;
	meta_engfuncs.pfnCRC32_ProcessBuffer = pfnCRC32_ProcessBuffer;
	meta_engfuncs.pfnCRC32_ProcessByte = pfnCRC32_ProcessByte;
	meta_engfuncs.pfnCRC32_Final = pfnCRC32_Final;
	meta_engfuncs.pfnRandomLong = pfnRandomLong;
	meta_engfuncs.pfnRandomFloat = pfnRandomFloat;
	meta_engfuncs.pfnSetView = pfnSetView;
	meta_engfuncs.pfnTime = pfnTime;
	meta_engfuncs.pfnCrosshairAngle = pfnCrosshairAngle;
	meta_engfuncs.pfnLoadFileForMe = pfnLoadFileForMe;
	meta_engfuncs.pfnFreeFile = pfnFreeFile;
	meta_engfuncs.pfnEndSection = pfnEndSection;
	meta_engfuncs.pfnCompareFileTime = pfnCompareFileTime;
	meta_engfuncs.pfnGetGameDir = pfnGetGameDir;
	meta_engfuncs.pfnCvar_RegisterVariable = pfnCvar_RegisterVariable;
	meta_engfuncs.pfnFadeClientVolume = pfnFadeClientVolume;
	meta_engfuncs.pfnSetClientMaxspeed = pfnSetClientMaxspeed;
	meta_engfuncs.pfnCreateFakeClient = pfnCreateFakeClient;
	meta_engfuncs.pfnRunPlayerMove = pfnRunPlayerMove;
	meta_engfuncs.pfnNumberOfEntities = pfnNumberOfEntities;
	meta_engfuncs.pfnGetInfoKeyBuffer = pfnGetInfoKeyBuffer;
	meta_engfuncs.pfnInfoKeyValue = pfnInfoKeyValue;
	meta_engfuncs.pfnSetKeyValue = pfnSetKeyValue;
	meta_engfuncs.pfnSetClientKeyValue = pfnSetClientKeyValue;
	meta_engfuncs.pfnIsMapValid = pfnIsMapValid;
	meta_engfuncs.pfnStaticDecal = pfnStaticDecal;
	meta_engfuncs.pfnPrecacheGeneric = pfnPrecacheGeneric;
	meta_engfuncs.pfnGetPlayerUserId = pfnGetPlayerUserId;
	meta_engfuncs.pfnBuildSoundMsg = pfnBuildSoundMsg;
	meta_engfuncs.pfnIsDedicatedServer = pfnIsDedicatedServer;
	meta_engfuncs.pfnCVarGetPointer = pfnCVarGetPointer;
	meta_engfuncs.pfnGetPlayerWONId = pfnGetPlayerWONId;
	meta_engfuncs.pfnInfo_RemoveKey = pfnInfo_RemoveKey;
	meta_engfuncs.pfnGetPhysicsKeyValue = pfnGetPhysicsKeyValue;
	meta_engfuncs.pfnSetPhysicsKeyValue = pfnSetPhysicsKeyValue;
	meta_engfuncs.pfnGetPhysicsInfoString = pfnGetPhysicsInfoString;
	meta_engfuncs.pfnPrecacheEvent = pfnPrecacheEvent;
	meta_engfuncs.pfnPlaybackEvent = pfnPlaybackEvent;
	meta_engfuncs.pfnSetFatPVS = pfnSetFatPVS;
	meta_engfuncs.pfnSetFatPAS = pfnSetFatPAS;
	meta_engfuncs.pfnCheckVisibility = pfnCheckVisibility;
	meta_engfuncs.pfnDeltaSetField = pfnDeltaSetField;
	meta_engfuncs.pfnDeltaUnsetField = pfnDeltaUnsetField;
	meta_engfuncs.pfnDeltaAddEncoder = pfnDeltaAddEncoder;
	meta_engfuncs.pfnGetCurrentPlayer = pfnGetCurrentPlayer;
	meta_engfuncs.pfnCanSkipPlayer = pfnCanSkipPlayer;
	meta_engfuncs.pfnDeltaFindField = pfnDeltaFindField;
	meta_engfuncs.pfnDeltaSetFieldByIndex = pfnDeltaSetFieldByIndex;
	meta_engfuncs.pfnDeltaUnsetFieldByIndex = pfnDeltaUnsetFieldByIndex;
	meta_engfuncs.pfnSetGroupMask = pfnSetGroupMask;
	meta_engfuncs.pfnCreateInstancedBaseline = pfnCreateInstancedBaseline;
	meta_engfuncs.pfnCvar_DirectSet = pfnCvar_DirectSet;
	meta_engfuncs.pfnForceUnmodified = pfnForceUnmodified;
	meta_engfuncs.pfnGetPlayerStats = pfnGetPlayerStats;
	// Two slots the port had no wrapper for at all, so Metamod never routed
	// them (engine.cpp 0011D53C / 0011D574).
	meta_engfuncs.pfnVoice_GetClientListening = pfnVoice_GetClientListening;
	meta_engfuncs.pfnVoice_SetClientListening = pfnVoice_SetClientListening;
	meta_engfuncs.pfnGetPlayerAuthId = pfnGetPlayerAuthId;
	meta_engfuncs_post.pfnRegUserMsg = pfnRegUserMsg_Post;
}

C_DLLEXPORT int GetEngineFunctions(enginefuncs_t *pengfuncsFromEngine, int *interfaceVersion)
{
	InitMetaEngineFuncs();
	if(pengfuncsFromEngine)
	{
		if(*interfaceVersion == 138)   // ENGINE_INTERFACE_VERSION
		{
			memcpy(pengfuncsFromEngine, &meta_engfuncs, sizeof(enginefuncs_t));
			return TRUE;
		}
		*interfaceVersion = 138;
	}
	return FALSE;
}

C_DLLEXPORT int GetEngineFunctions_Post(enginefuncs_t *pengfuncsFromEngine, int *interfaceVersion)
{
	InitMetaEngineFuncs();
	if(pengfuncsFromEngine)
	{
		if(*interfaceVersion == 138)
		{
			memcpy(pengfuncsFromEngine, &meta_engfuncs_post, sizeof(enginefuncs_t));
			return TRUE;
		}
		*interfaceVersion = 138;
	}
	return FALSE;
}
