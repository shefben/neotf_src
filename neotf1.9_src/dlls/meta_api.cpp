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
