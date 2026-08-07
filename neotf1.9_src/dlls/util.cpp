/***
*
*	Copyright (c) 1999, 2000 Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
/*

===== util.cpp ========================================================

  Utility code.  Really not optional after all.

*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "saverestore.h"
#include <time.h>
#include "../engine/shake.h"
#include "decals.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"

// Same shim ntf_admin.cpp uses; UTIL_IsSubstring needs the n-limited form.
#ifdef _WIN32
#define ntf_strnicmp _strnicmp
#else
#define ntf_strnicmp strncasecmp
#endif

// NTF_GetDecalIndex @ 00113a44 (NTF_GetDecalIndex__Fi) lives in ntf_misc.cpp and
// has no header of its own; 1.9 routes every decal index through it instead of
// reading gDecals[].index directly (see 001293FC, 0012957E).
extern int NTF_GetDecalIndex( int iDecal );

//
// Moved here verbatim from the pre-Steam ../engine/studio.h, where it sat
// outside the include guard as a definition. Declared in util.h; see the note
// there. Body is unchanged from the SDK.
//
int LookupActivity( void *pmodel, entvars_t *pev, int activity )
{
	studiohdr_t *pstudiohdr;

	pstudiohdr = (studiohdr_t *)pmodel;
	if (! pstudiohdr)
		return 0;

	mstudioseqdesc_t	*pseqdesc;

	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex);

	int weighttotal = 0;
	int seq = ACTIVITY_NOT_AVAILABLE;
	for (int i = 0; i < pstudiohdr->numseq; i++)
	{
		if (pseqdesc[i].activity == activity)
		{
			weighttotal += pseqdesc[i].actweight;
			if (!weighttotal || RANDOM_LONG(0,weighttotal-1) < pseqdesc[i].actweight)
				seq = i;
		}
	}

	return seq;
}

Vector GetGunPosition(edict_t *pEdict)
{
   return (pEdict->v.origin + pEdict->v.view_ofs);
}

/*
=====================
UTIL_WeaponTimeBase

Time basis for weapons ( zero based of predicting client weapons )
=====================
*/
float UTIL_WeaponTimeBase( void )
{
#if defined( CLIENT_WEAPONS )
	return 0.0;
#else
	return gpGlobals->time;
#endif
}

static unsigned int glSeed = 0; 

unsigned int seed_table[ 256 ] =
{
	28985, 27138, 26457, 9451, 17764, 10909, 28790, 8716, 6361, 4853, 17798, 21977, 19643, 20662, 10834, 20103,
	27067, 28634, 18623, 25849, 8576, 26234, 23887, 18228, 32587, 4836, 3306, 1811, 3035, 24559, 18399, 315,
	26766, 907, 24102, 12370, 9674, 2972, 10472, 16492, 22683, 11529, 27968, 30406, 13213, 2319, 23620, 16823,
	10013, 23772, 21567, 1251, 19579, 20313, 18241, 30130, 8402, 20807, 27354, 7169, 21211, 17293, 5410, 19223,
	10255, 22480, 27388, 9946, 15628, 24389, 17308, 2370, 9530, 31683, 25927, 23567, 11694, 26397, 32602, 15031,
	18255, 17582, 1422, 28835, 23607, 12597, 20602, 10138, 5212, 1252, 10074, 23166, 19823, 31667, 5902, 24630,
	18948, 14330, 14950, 8939, 23540, 21311, 22428, 22391, 3583, 29004, 30498, 18714, 4278, 2437, 22430, 3439,
	28313, 23161, 25396, 13471, 19324, 15287, 2563, 18901, 13103, 16867, 9714, 14322, 15197, 26889, 19372, 26241,
	31925, 14640, 11497, 8941, 10056, 6451, 28656, 10737, 13874, 17356, 8281, 25937, 1661, 4850, 7448, 12744,
	21826, 5477, 10167, 16705, 26897, 8839, 30947, 27978, 27283, 24685, 32298, 3525, 12398, 28726, 9475, 10208,
	617, 13467, 22287, 2376, 6097, 26312, 2974, 9114, 21787, 28010, 4725, 15387, 3274, 10762, 31695, 17320,
	18324, 12441, 16801, 27376, 22464, 7500, 5666, 18144, 15314, 31914, 31627, 6495, 5226, 31203, 2331, 4668,
	12650, 18275, 351, 7268, 31319, 30119, 7600, 2905, 13826, 11343, 13053, 15583, 30055, 31093, 5067, 761,
	9685, 11070, 21369, 27155, 3663, 26542, 20169, 12161, 15411, 30401, 7580, 31784, 8985, 29367, 20989, 14203,
	29694, 21167, 10337, 1706, 28578, 887, 3373, 19477, 14382, 675, 7033, 15111, 26138, 12252, 30996, 21409,
	25678, 18555, 13256, 23316, 22407, 16727, 991, 9236, 5373, 29402, 6117, 15241, 27715, 19291, 19888, 19847
};

unsigned int U_Random( void ) 
{ 
	glSeed *= 69069; 
	glSeed += seed_table[ glSeed & 0xff ];
 
	return ( ++glSeed & 0x0fffffff ); 
} 

void U_Srand( unsigned int seed )
{
	glSeed = seed_table[ seed & 0xff ];
}

/*
=====================
UTIL_SharedRandomLong
=====================
*/
int UTIL_SharedRandomLong( unsigned int seed, int low, int high )
{

	unsigned int range;

	U_Srand( (int)seed + low + high );

	range = high - low + 1;
	if ( !(range - 1) )
	{
		return low;
	}
	else
	{
		int offset;
		int rnum;

		rnum = U_Random();

		offset = rnum % range;

		return (low + offset);
	}
}

/*
=====================
UTIL_SharedRandomFloat
=====================
*/
float UTIL_SharedRandomFloat( unsigned int seed, float low, float high )
{
	//
	unsigned int range;

	U_Srand( (int)seed + *(int *)&low + *(int *)&high );

	U_Random();
	U_Random();

	range = high - low;
	if ( !range )
	{
		return low;
	}
	else
	{
		int tensixrand;
		float offset;

		tensixrand = U_Random() & 65535;

		offset = (float)tensixrand / 65536.0;

		return (low + offset * range );
	}
}

void UTIL_ParametricRocket( entvars_t *pev, Vector vecOrigin, Vector vecAngles, edict_t *owner )
{	
	pev->startpos = vecOrigin;
	// Trace out line to end pos
	TraceResult tr;
	UTIL_MakeVectors( vecAngles );
	UTIL_TraceLine( pev->startpos, pev->startpos + gpGlobals->v_forward * 8192, ignore_monsters, owner, &tr);
	pev->endpos = tr.vecEndPos;

	// Now compute how long it will take based on current velocity
	Vector vecTravel = pev->endpos - pev->startpos;
	float travelTime = 0.0;
	if ( pev->velocity.Length() > 0 )
	{
		travelTime = vecTravel.Length() / pev->velocity.Length();
	}
	pev->starttime = gpGlobals->time;
	pev->impacttime = gpGlobals->time + travelTime;
}

int g_groupmask = 0;
int g_groupop = 0;

// Normal overrides
void UTIL_SetGroupTrace( int groupmask, int op )
{
	g_groupmask		= groupmask;
	g_groupop		= op;

	ENGINE_SETGROUPMASK( g_groupmask, g_groupop );
}

void UTIL_UnsetGroupTrace( void )
{
	g_groupmask		= 0;
	g_groupop		= 0;

	ENGINE_SETGROUPMASK( 0, 0 );
}

// Smart version, it'll clean itself up when it pops off stack
UTIL_GroupTrace::UTIL_GroupTrace( int groupmask, int op )
{
	m_oldgroupmask	= g_groupmask;
	m_oldgroupop	= g_groupop;

	g_groupmask		= groupmask;
	g_groupop		= op;

	ENGINE_SETGROUPMASK( g_groupmask, g_groupop );
}

UTIL_GroupTrace::~UTIL_GroupTrace( void )
{
	g_groupmask		=	m_oldgroupmask;
	g_groupop		=	m_oldgroupop;

	ENGINE_SETGROUPMASK( g_groupmask, g_groupop );
}

TYPEDESCRIPTION	gEntvarsDescription[] = 
{
	DEFINE_ENTITY_FIELD( classname, FIELD_STRING ),
	DEFINE_ENTITY_GLOBAL_FIELD( globalname, FIELD_STRING ),
	
	DEFINE_ENTITY_FIELD( origin, FIELD_POSITION_VECTOR ),
	DEFINE_ENTITY_FIELD( oldorigin, FIELD_POSITION_VECTOR ),
	DEFINE_ENTITY_FIELD( velocity, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( basevelocity, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( movedir, FIELD_VECTOR ),

	DEFINE_ENTITY_FIELD( angles, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( avelocity, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( punchangle, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( v_angle, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( fixangle, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( idealpitch, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( pitch_speed, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( ideal_yaw, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( yaw_speed, FIELD_FLOAT ),

	DEFINE_ENTITY_FIELD( modelindex, FIELD_INTEGER ),
	DEFINE_ENTITY_GLOBAL_FIELD( model, FIELD_MODELNAME ),

	DEFINE_ENTITY_FIELD( viewmodel, FIELD_MODELNAME ),
	DEFINE_ENTITY_FIELD( weaponmodel, FIELD_MODELNAME ),

	DEFINE_ENTITY_FIELD( absmin, FIELD_POSITION_VECTOR ),
	DEFINE_ENTITY_FIELD( absmax, FIELD_POSITION_VECTOR ),
	DEFINE_ENTITY_GLOBAL_FIELD( mins, FIELD_VECTOR ),
	DEFINE_ENTITY_GLOBAL_FIELD( maxs, FIELD_VECTOR ),
	DEFINE_ENTITY_GLOBAL_FIELD( size, FIELD_VECTOR ),

	DEFINE_ENTITY_FIELD( ltime, FIELD_TIME ),
	DEFINE_ENTITY_FIELD( nextthink, FIELD_TIME ),

	DEFINE_ENTITY_FIELD( solid, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( movetype, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( skin, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( body, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( effects, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( gravity, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( friction, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( light_level, FIELD_FLOAT ),

	DEFINE_ENTITY_FIELD( frame, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( scale, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( sequence, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( animtime, FIELD_TIME ),
	DEFINE_ENTITY_FIELD( framerate, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( controller, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( blending, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( rendermode, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( renderamt, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( rendercolor, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( renderfx, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( health, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( frags, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( weapons, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( takedamage, FIELD_FLOAT ),

	DEFINE_ENTITY_FIELD( deadflag, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( view_ofs, FIELD_VECTOR ),
	DEFINE_ENTITY_FIELD( button, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( impulse, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( chain, FIELD_EDICT ),
	DEFINE_ENTITY_FIELD( dmg_inflictor, FIELD_EDICT ),
	DEFINE_ENTITY_FIELD( enemy, FIELD_EDICT ),
	DEFINE_ENTITY_FIELD( aiment, FIELD_EDICT ),
	DEFINE_ENTITY_FIELD( owner, FIELD_EDICT ),
	DEFINE_ENTITY_FIELD( groundentity, FIELD_EDICT ),

	DEFINE_ENTITY_FIELD( spawnflags, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( flags, FIELD_FLOAT ),

	DEFINE_ENTITY_FIELD( colormap, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( team, FIELD_INTEGER ),

	DEFINE_ENTITY_FIELD( max_health, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( teleport_time, FIELD_TIME ),
	DEFINE_ENTITY_FIELD( armortype, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( armorvalue, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( waterlevel, FIELD_INTEGER ),
	DEFINE_ENTITY_FIELD( watertype, FIELD_INTEGER ),

	// Having these fields be local to the individual levels makes it easier to test those levels individually.
	DEFINE_ENTITY_GLOBAL_FIELD( target, FIELD_STRING ),
	DEFINE_ENTITY_GLOBAL_FIELD( targetname, FIELD_STRING ),
	DEFINE_ENTITY_FIELD( netname, FIELD_STRING ),
	DEFINE_ENTITY_FIELD( message, FIELD_STRING ),

	DEFINE_ENTITY_FIELD( dmg_take, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( dmg_save, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( dmg, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( dmgtime, FIELD_TIME ),

	DEFINE_ENTITY_FIELD( noise, FIELD_SOUNDNAME ),
	DEFINE_ENTITY_FIELD( noise1, FIELD_SOUNDNAME ),
	DEFINE_ENTITY_FIELD( noise2, FIELD_SOUNDNAME ),
	DEFINE_ENTITY_FIELD( noise3, FIELD_SOUNDNAME ),
	DEFINE_ENTITY_FIELD( speed, FIELD_FLOAT ),
	DEFINE_ENTITY_FIELD( air_finished, FIELD_TIME ),
	DEFINE_ENTITY_FIELD( pain_finished, FIELD_TIME ),
	DEFINE_ENTITY_FIELD( radsuit_finished, FIELD_TIME ),
};

#define ENTVARS_COUNT		(sizeof(gEntvarsDescription)/sizeof(gEntvarsDescription[0]))


#ifdef	DEBUG
edict_t *DBG_EntOfVars( const entvars_t *pev )
{
	if (pev->pContainingEntity != NULL)
		return pev->pContainingEntity;
	ALERT(at_console, "entvars_t pContainingEntity is NULL, calling into engine");
	edict_t* pent = (*g_engfuncs.pfnFindEntityByVars)((entvars_t*)pev);
	if (pent == NULL)
		ALERT(at_console, "DAMN!  Even the engine couldn't FindEntityByVars!");
	((entvars_t *)pev)->pContainingEntity = pent;
	return pent;
}
#endif //DEBUG


#ifdef	DEBUG
	void
DBG_AssertFunction(
	BOOL		fExpr,
	const char*	szExpr,
	const char*	szFile,
	int			szLine,
	const char*	szMessage)
	{
	if (fExpr)
		return;
	char szOut[512];
	if (szMessage != NULL)
		sprintf(szOut, "ASSERT FAILED:\n %s \n(%s@%d)\n%s", szExpr, szFile, szLine, szMessage);
	else
		sprintf(szOut, "ASSERT FAILED:\n %s \n(%s@%d)", szExpr, szFile, szLine);
	ALERT(at_console, szOut);
	}
#endif	// DEBUG

BOOL UTIL_GetNextBestWeapon( CBasePlayer *pPlayer, CBasePlayerItem *pCurrentWeapon )
{
	return g_pGameRules->GetNextBestWeapon( pPlayer, pCurrentWeapon );
}

// ripped this out of the engine
float	UTIL_AngleMod(float a)
{
	if (a < 0)
	{
		a = a + 360 * ((int)(a / 360) + 1);
	}
	else if (a >= 360)
	{
		a = a - 360 * ((int)(a / 360));
	}
	// a = (360.0/65536) * ((int)(a*(65536/360.0)) & 65535);
	return a;
}

float UTIL_AngleDiff( float destAngle, float srcAngle )
{
	float delta;

	delta = destAngle - srcAngle;
	if ( destAngle > srcAngle )
	{
		if ( delta >= 180 )
			delta -= 360;
	}
	else
	{
		if ( delta <= -180 )
			delta += 360;
	}
	return delta;
}

Vector UTIL_VecToAngles( const Vector &vec )
{
	float rgflVecOut[3];
	VEC_TO_ANGLES(vec, rgflVecOut);
	return Vector(rgflVecOut);
}
	
//	float UTIL_MoveToOrigin( edict_t *pent, const Vector vecGoal, float flDist, int iMoveType )
void UTIL_MoveToOrigin( edict_t *pent, const Vector &vecGoal, float flDist, int iMoveType )
{
	float rgfl[3];
	vecGoal.CopyToArray(rgfl);
//		return MOVE_TO_ORIGIN ( pent, rgfl, flDist, iMoveType ); 
	MOVE_TO_ORIGIN ( pent, rgfl, flDist, iMoveType ); 
}


int UTIL_EntitiesInBox( CBaseEntity **pList, int listMax, const Vector &mins, const Vector &maxs, int flagMask )
{
	edict_t		*pEdict = g_engfuncs.pfnPEntityOfEntIndex( 1 );
	CBaseEntity *pEntity;
	int			count;

	count = 0;

	if ( !pEdict )
		return count;

	for ( int i = 1; i < gpGlobals->maxEntities; i++, pEdict++ )
	{
		if ( pEdict->free )	// Not in use
			continue;
		
		if ( flagMask && !(pEdict->v.flags & flagMask) )	// Does it meet the criteria?
			continue;

		if ( mins.x > pEdict->v.absmax.x ||
			 mins.y > pEdict->v.absmax.y ||
			 mins.z > pEdict->v.absmax.z ||
			 maxs.x < pEdict->v.absmin.x ||
			 maxs.y < pEdict->v.absmin.y ||
			 maxs.z < pEdict->v.absmin.z )
			 continue;

		pEntity = CBaseEntity::Instance(pEdict);
		if ( !pEntity )
			continue;

		pList[ count ] = pEntity;
		count++;

		if ( count >= listMax )
			return count;
	}

	return count;
}


int UTIL_MonstersInSphere( CBaseEntity **pList, int listMax, const Vector &center, float radius )
{
	edict_t		*pEdict = g_engfuncs.pfnPEntityOfEntIndex( 1 );
	CBaseEntity *pEntity;
	int			count;
	float		distance, delta;

	count = 0;
	float radiusSquared = radius * radius;

	if ( !pEdict )
		return count;

	for ( int i = 1; i < gpGlobals->maxEntities; i++, pEdict++ )
	{
		if ( pEdict->free )	// Not in use
			continue;
		
		if ( !(pEdict->v.flags & (FL_CLIENT|FL_MONSTER)) )	// Not a client/monster ?
			continue;

		// Use origin for X & Y since they are centered for all monsters
		// Now X
		delta = center.x - pEdict->v.origin.x;//(pEdict->v.absmin.x + pEdict->v.absmax.x)*0.5;
		delta *= delta;

		if ( delta > radiusSquared )
			continue;
		distance = delta;
		
		// Now Y
		delta = center.y - pEdict->v.origin.y;//(pEdict->v.absmin.y + pEdict->v.absmax.y)*0.5;
		delta *= delta;

		distance += delta;
		if ( distance > radiusSquared )
			continue;

		// Now Z
		delta = center.z - (pEdict->v.absmin.z + pEdict->v.absmax.z)*0.5;
		delta *= delta;

		distance += delta;
		if ( distance > radiusSquared )
			continue;

		pEntity = CBaseEntity::Instance(pEdict);
		if ( !pEntity )
			continue;

		pList[ count ] = pEntity;
		count++;

		if ( count >= listMax )
			return count;
	}


	return count;
}


CBaseEntity *UTIL_FindEntityInSphere( CBaseEntity *pStartEntity, const Vector &vecCenter, float flRadius )
{
	edict_t	*pentEntity;

	if (pStartEntity)
		pentEntity = pStartEntity->edict();
	else
		pentEntity = NULL;

	pentEntity = FIND_ENTITY_IN_SPHERE( pentEntity, vecCenter, flRadius);

	if (!FNullEnt(pentEntity))
		return CBaseEntity::Instance(pentEntity);
	return NULL;
}


CBaseEntity *UTIL_FindEntityByString( CBaseEntity *pStartEntity, const char *szKeyword, const char *szValue )
{
	edict_t	*pentEntity;

	if (pStartEntity)
		pentEntity = pStartEntity->edict();
	else
		pentEntity = NULL;

	pentEntity = FIND_ENTITY_BY_STRING( pentEntity, szKeyword, szValue );

	if (!FNullEnt(pentEntity))
		return CBaseEntity::Instance(pentEntity);
	return NULL;
}

CBaseEntity *UTIL_FindEntityByClassname( CBaseEntity *pStartEntity, const char *szName )
{
	return UTIL_FindEntityByString( pStartEntity, "classname", szName );
}

CBaseEntity *UTIL_FindEntityByTargetname( CBaseEntity *pStartEntity, const char *szName )
{
	return UTIL_FindEntityByString( pStartEntity, "targetname", szName );
}


CBaseEntity *UTIL_FindEntityGeneric( const char *szWhatever, Vector &vecSrc, float flRadius )
{
	CBaseEntity *pEntity = NULL;

	pEntity = UTIL_FindEntityByTargetname( NULL, szWhatever );
	if (pEntity)
		return pEntity;

	CBaseEntity *pSearch = NULL;
	float flMaxDist2 = flRadius * flRadius;
	while ((pSearch = UTIL_FindEntityByClassname( pSearch, szWhatever )) != NULL)
	{
		float flDist2 = (pSearch->pev->origin - vecSrc).Length();
		flDist2 = flDist2 * flDist2;
		if (flMaxDist2 > flDist2)
		{
			pEntity = pSearch;
			flMaxDist2 = flDist2;
		}
	}
	return pEntity;
}


// returns a CBaseEntity pointer to a player by index.  Only returns if the player is spawned and connected
// otherwise returns NULL
// Index is 1 based
CBaseEntity	*UTIL_PlayerByIndex( int playerIndex )
{
	CBaseEntity *pPlayer = NULL;

	if ( playerIndex > 0 && playerIndex <= gpGlobals->maxClients )
	{
		edict_t *pPlayerEdict = INDEXENT( playerIndex );
		if ( pPlayerEdict && !pPlayerEdict->free )
		{
			pPlayer = CBaseEntity::Instance( pPlayerEdict );
		}
	}
	
	return pPlayer;
}


void UTIL_MakeVectors( const Vector &vecAngles )
{
	MAKE_VECTORS( vecAngles );
}


void UTIL_MakeAimVectors( const Vector &vecAngles )
{
	float rgflVec[3];
	vecAngles.CopyToArray(rgflVec);
	rgflVec[0] = -rgflVec[0];
	MAKE_VECTORS(rgflVec);
}


#define SWAP(a,b,temp)	((temp)=(a),(a)=(b),(b)=(temp))

void UTIL_MakeInvVectors( const Vector &vec, globalvars_t *pgv )
{
	MAKE_VECTORS(vec);

	float tmp;
	pgv->v_right = pgv->v_right * -1;

	SWAP(pgv->v_forward.y, pgv->v_right.x, tmp);
	SWAP(pgv->v_forward.z, pgv->v_up.x, tmp);
	SWAP(pgv->v_right.z, pgv->v_up.y, tmp);
}


void UTIL_EmitAmbientSound( edict_t *entity, const Vector &vecOrigin, const char *samp, float vol, float attenuation, int fFlags, int pitch )
{
	float rgfl[3];
	vecOrigin.CopyToArray(rgfl);

	if (samp && *samp == '!')
	{
		char name[32];
		if (SENTENCEG_Lookup(samp, name) >= 0)
			EMIT_AMBIENT_SOUND(entity, rgfl, name, vol, attenuation, fFlags, pitch);
	}
	else
		EMIT_AMBIENT_SOUND(entity, rgfl, samp, vol, attenuation, fFlags, pitch);
}

/* *** In util.h ***
static unsigned short FixedUnsigned16( float value, float scale )
{
	int output;

	output = value * scale;
	if ( output < 0 )
		output = 0;
	if ( output > 0xFFFF )
		output = 0xFFFF;

	return (unsigned short)output;
}

static short FixedSigned16( float value, float scale )
{
	int output;

	output = value * scale;

	if ( output > 32767 )
		output = 32767;

	if ( output < -32768 )
		output = -32768;

	return (short)output;
}

*/

// Shake the screen of all clients within radius
// radius == 0, shake all clients
// UNDONE: Allow caller to shake clients not ONGROUND?
// UNDONE: Fix falloff model (disabled)?
// UNDONE: Affect user controls?
//  UTIL_ScreenShake @ 0012bbbc  (UTIL_ScreenShake__FRC6Vectorffff)
void UTIL_ScreenShake( const Vector &center, float amplitude, float frequency, float duration, float radius )
{
	int			i;
	float		localAmplitude;
	ScreenShake	shake;

	// 0012bbc8: NeoTF registers the message lazily here rather than in
	// ServerActivate -- gmsgShake is tested against 0 on every call and
	// REG_USER_MSG("ScreenShake", 6) fills it on the first one.
	if ( !gmsgShake )
		gmsgShake = REG_USER_MSG( "ScreenShake", 6 );

	shake.duration = FixedUnsigned16( duration, 1<<12 );		// 4.12 fixed
	shake.frequency = FixedUnsigned16( frequency, 1<<8 );	// 8.8 fixed

	for ( i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );

		if ( !pPlayer || !(pPlayer->pev->flags & FL_ONGROUND) )	// Don't shake if not onground
			continue;

		localAmplitude = 0;

		if ( radius <= 0 )
			localAmplitude = amplitude;
		else
		{
			Vector delta = center - pPlayer->pev->origin;
			float distance = delta.Length();
	
			// Had to get rid of this falloff - it didn't work well
			if ( distance < radius )
				localAmplitude = amplitude;//radius - distance;
		}
		if ( localAmplitude )
		{
			shake.amplitude = FixedUnsigned16( localAmplitude, 1<<12 );		// 4.12 fixed

			MESSAGE_BEGIN( MSG_ONE, gmsgShake, NULL, pPlayer->edict() );		// use the magic #1 for "one client"

				WRITE_SHORT( shake.amplitude );				// shake amount
				WRITE_SHORT( shake.duration );				// shake lasts this long
				WRITE_SHORT( shake.frequency );				// shake noise frequency

			MESSAGE_END();
		}
	}
}



void UTIL_ScreenShakeAll( const Vector &center, float amplitude, float frequency, float duration )
{
	UTIL_ScreenShake( center, amplitude, frequency, duration, 0 );
}


void UTIL_ScreenFadeBuild( ScreenFade &fade, const Vector &color, float fadeTime, float fadeHold, int alpha, int flags )
{
	fade.duration = FixedUnsigned16( fadeTime, 1<<12 );		// 4.12 fixed
	fade.holdTime = FixedUnsigned16( fadeHold, 1<<12 );		// 4.12 fixed
	fade.r = (int)color.x;
	fade.g = (int)color.y;
	fade.b = (int)color.z;
	fade.a = alpha;
	fade.fadeFlags = flags;
}


void UTIL_ScreenFadeWrite( const ScreenFade &fade, CBaseEntity *pEntity )
{
	if ( !pEntity || !pEntity->IsNetClient() )
		return;

	MESSAGE_BEGIN( MSG_ONE, REG_USER_MSG("ScreenFade", sizeof(ScreenFade)), NULL, pEntity->edict() );		// use the magic #1 for "one client"
		WRITE_SHORT( fade.duration );		// fade lasts this long
		WRITE_SHORT( fade.holdTime );		// fade lasts this long
		WRITE_SHORT( fade.fadeFlags );		// fade type (in / out)
		WRITE_BYTE( fade.r );				// fade red
		WRITE_BYTE( fade.g );				// fade green
		WRITE_BYTE( fade.b );				// fade blue
		WRITE_BYTE( fade.a );				// fade blue

	MESSAGE_END();
}


void UTIL_ScreenFadeAll( const Vector &color, float fadeTime, float fadeHold, int alpha, int flags )
{
	int			i;
	ScreenFade	fade;


	UTIL_ScreenFadeBuild( fade, color, fadeTime, fadeHold, alpha, flags );

	for ( i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );

		UTIL_ScreenFadeWrite( fade, pPlayer );
	}
}


void UTIL_ScreenFade( CBaseEntity *pEntity, const Vector &color, float fadeTime, float fadeHold, int alpha, int flags )
{
	ScreenFade	fade;

	UTIL_ScreenFadeBuild( fade, color, fadeTime, fadeHold, alpha, flags );
	UTIL_ScreenFadeWrite( fade, pEntity );
}


void UTIL_HudMessage( CBaseEntity *pEntity, const hudtextparms_t &textparms, const char *pMessage )
{
	if ( !pEntity || !pEntity->IsNetClient() )
		return;

	MESSAGE_BEGIN( MSG_ONE, SVC_TEMPENTITY, NULL, pEntity->edict() );
		WRITE_BYTE( TE_TEXTMESSAGE );
		WRITE_BYTE( textparms.channel & 0xFF );

		WRITE_SHORT( FixedSigned16( textparms.x, 1<<13 ) );
		WRITE_SHORT( FixedSigned16( textparms.y, 1<<13 ) );
		WRITE_BYTE( textparms.effect );

		WRITE_BYTE( textparms.r1 );
		WRITE_BYTE( textparms.g1 );
		WRITE_BYTE( textparms.b1 );
		WRITE_BYTE( textparms.a1 );

		WRITE_BYTE( textparms.r2 );
		WRITE_BYTE( textparms.g2 );
		WRITE_BYTE( textparms.b2 );
		WRITE_BYTE( textparms.a2 );

		WRITE_SHORT( FixedUnsigned16( textparms.fadeinTime, 1<<8 ) );
		WRITE_SHORT( FixedUnsigned16( textparms.fadeoutTime, 1<<8 ) );
		WRITE_SHORT( FixedUnsigned16( textparms.holdTime, 1<<8 ) );

		if ( textparms.effect == 2 )
			WRITE_SHORT( FixedUnsigned16( textparms.fxTime, 1<<8 ) );
		
		if ( strlen( pMessage ) < 512 )
		{
			WRITE_STRING( pMessage );
		}
		else
		{
			char tmp[512];
			strncpy( tmp, pMessage, 511 );
			tmp[511] = 0;
			WRITE_STRING( tmp );
		}
	MESSAGE_END();
}

void UTIL_HudMessageAll( const hudtextparms_t &textparms, const char *pMessage )
{
	int			i;

	for ( i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
		if ( pPlayer )
			UTIL_HudMessage( pPlayer, textparms, pMessage );
	}
}


int gmsgTextMsg=0;
int gmsgSayText=0;
int gmsgShowMenu=0;
int gmsgHudText=0;
int gmsgShake=0;

// HL SDK gamedll globals. NeoTF_i486.so carries no symbol for any of these --
// the ported UTIL_* helpers below reference them but NeoTF's own code never
// reaches those paths, so the engine defaults (0 / NULL) are the faithful init.
DLL_GLOBAL int          g_Language = 0;
DLL_GLOBAL CGameRules  *g_pGameRules = NULL;
DLL_GLOBAL short        g_sModelIndexBloodDrop = 0;
DLL_GLOBAL short        g_sModelIndexBloodSpray = 0;
DLL_GLOBAL short        g_sModelIndexBubbles = 0;

// Canonical HL SDK decal table, enum order per decals.h. NeoTF carries no
// symbol for gDecals; only the ported UTIL_DecalIndex/DecalGunshot helpers
// index it, so the stock Valve table is the faithful definition.
DLL_DECALLIST gDecals[] = {
	{ "{shot1",     0 },	// DECAL_GUNSHOT1
	{ "{shot2",     0 },	// DECAL_GUNSHOT2
	{ "{shot3",     0 },	// DECAL_GUNSHOT3
	{ "{shot4",     0 },	// DECAL_GUNSHOT4
	{ "{shot5",     0 },	// DECAL_GUNSHOT5
	{ "{lambda01",  0 },	// DECAL_LAMBDA1
	{ "{lambda02",  0 },	// DECAL_LAMBDA2
	{ "{lambda03",  0 },	// DECAL_LAMBDA3
	{ "{lambda04",  0 },	// DECAL_LAMBDA4
	{ "{lambda05",  0 },	// DECAL_LAMBDA5
	{ "{lambda06",  0 },	// DECAL_LAMBDA6
	{ "{scorch1",   0 },	// DECAL_SCORCH1
	{ "{scorch2",   0 },	// DECAL_SCORCH2
	{ "{blood1",    0 },	// DECAL_BLOOD1
	{ "{blood2",    0 },	// DECAL_BLOOD2
	{ "{blood3",    0 },	// DECAL_BLOOD3
	{ "{blood4",    0 },	// DECAL_BLOOD4
	{ "{blood5",    0 },	// DECAL_BLOOD5
	{ "{blood6",    0 },	// DECAL_BLOOD6
	{ "{yblood1",   0 },	// DECAL_YBLOOD1
	{ "{yblood2",   0 },	// DECAL_YBLOOD2
	{ "{yblood3",   0 },	// DECAL_YBLOOD3
	{ "{yblood4",   0 },	// DECAL_YBLOOD4
	{ "{yblood5",   0 },	// DECAL_YBLOOD5
	{ "{yblood6",   0 },	// DECAL_YBLOOD6
	{ "{break1",    0 },	// DECAL_GLASSBREAK1
	{ "{break2",    0 },	// DECAL_GLASSBREAK2
	{ "{break3",    0 },	// DECAL_GLASSBREAK3
	{ "{bigshot1",  0 },	// DECAL_BIGSHOT1
	{ "{bigshot2",  0 },	// DECAL_BIGSHOT2
	{ "{bigshot3",  0 },	// DECAL_BIGSHOT3
	{ "{bigshot4",  0 },	// DECAL_BIGSHOT4
	{ "{bigshot5",  0 },	// DECAL_BIGSHOT5
	{ "{spit1",     0 },	// DECAL_SPIT1
	{ "{spit2",     0 },	// DECAL_SPIT2
	{ "{bproof1",   0 },	// DECAL_BPROOF1
	{ "{gargstomp", 0 },	// DECAL_GARGSTOMP1
	{ "{smscorch1", 0 },	// DECAL_SMALLSCORCH1
	{ "{smscorch2", 0 },	// DECAL_SMALLSCORCH2
	{ "{smscorch3", 0 },	// DECAL_SMALLSCORCH3
	{ "{mommablob", 0 },	// DECAL_MOMMABIRTH
	{ "{mommablob", 0 },	// DECAL_MOMMASPLAT
};
void UTIL_ClientPrintAll( int msg_dest, const char *msg_name, const char *param1, const char *param2, const char *param3, const char *param4 )
{
   if (gmsgTextMsg == 0)
      gmsgTextMsg = REG_USER_MSG( "TextMsg", -1 );

	MESSAGE_BEGIN( MSG_ALL, gmsgTextMsg );
		WRITE_BYTE( msg_dest );
		WRITE_STRING( msg_name );

		if ( param1 )
			WRITE_STRING( param1 );
		if ( param2 )
			WRITE_STRING( param2 );
		if ( param3 )
			WRITE_STRING( param3 );
		if ( param4 )
			WRITE_STRING( param4 );

	MESSAGE_END();
}

void ClientPrint( entvars_t *client, int msg_dest, const char *msg_name, const char *param1, const char *param2, const char *param3, const char *param4 )
{
   if (gmsgTextMsg == 0)
      gmsgTextMsg = REG_USER_MSG( "TextMsg", -1 );

	MESSAGE_BEGIN( MSG_ONE, gmsgTextMsg, NULL, client );
		WRITE_BYTE( msg_dest );
		WRITE_STRING( msg_name );

		if ( param1 )
			WRITE_STRING( param1 );
		if ( param2 )
			WRITE_STRING( param2 );
		if ( param3 )
			WRITE_STRING( param3 );
		if ( param4 )
			WRITE_STRING( param4 );

	MESSAGE_END();
}

void UTIL_SayText( const char *pText, CBaseEntity *pEntity )
{
   if (gmsgSayText == 0)
      gmsgSayText = REG_USER_MSG( "SayText", -1 );

	if ( !pEntity->IsNetClient() )
		return;

	MESSAGE_BEGIN( MSG_ONE, gmsgSayText, NULL, pEntity->edict() );
		WRITE_BYTE( pEntity->entindex() );
		WRITE_STRING( pText );
	MESSAGE_END();
}

void UTIL_SayTextAll( const char *pText, CBaseEntity *pEntity )
{
   if (gmsgSayText == 0)
      gmsgSayText = REG_USER_MSG( "SayText", -1 );

	MESSAGE_BEGIN( MSG_ALL, gmsgSayText, NULL );
		WRITE_BYTE( pEntity->entindex() );
		WRITE_STRING( pText );
	MESSAGE_END();
}


//=============================================================================
// The fvox number-to-sentence family.
//
// UTIL_FvoxGetTime (0012d854, in ntf_admin.cpp) builds a HL vox sentence from
// a number of seconds; these five are what it stands on. All of them were
// declared but undefined until now, so ntf_admin.cpp's NTF_ShowTimeleft could
// never have linked.
//
// In the binary each of the four word tables is an array of char[80] built on
// the STACK by a run of strcpy/immediate stores every single call -- 800 bytes
// of copying to look up one word. That is faithfully pointless, so they are
// static const tables here; the observable result is identical.
//
// The short words appear in IDA as bare integers and `unk_` symbols because
// they fit in an immediate: 0x656E6F is "one", 0x6F7774 is "two", 0x786973 is
// "six", 0x6E6574 is "ten". They are not pointers.
//
// "fourty" is the binary's spelling. Left alone -- it names a real sound file.
//
// Every one of these returns a pointer to a local buffer in the original.
// Ported as `static` for the same reason as NTF_RANDOM_STRING: a dangling
// return is UB, not behaviour, and there is nothing to be faithful to. The
// property call sites depend on -- valid until the next call -- is preserved.
//=============================================================================

// UTIL_FvoxDigits @ 0012d1d4. Out of range collapses to index 0, "blip".
char *UTIL_FvoxDigits( int iValue )
{
	static const char *const szDigits[10] =
	{
		"blip", "one", "two", "three", "four",
		"five", "six", "seven", "eight", "nine"
	};
	static char szBuf[192];

	if( (unsigned int)iValue > 9 )
		iValue = 0;

	szBuf[0] = 0;
	sprintf( szBuf, "%s", szDigits[iValue] );
	return szBuf;
}

// UTIL_FvoxTens @ 0012d2d4. The guard at 0012d3xx is
// `(unsigned)(iValue - 20) > 0x4F`, i.e. anything outside 20..99 -> "blip".
char *UTIL_FvoxTens( int iValue )
{
	static const char *const szTens[10] =
	{
		"blip", "ten", "twenty", "thirty", "fourty",
		"fifty", "sixty", "seventy", "eighty", "ninety"
	};
	static char szBuf[192];

	if( (unsigned int)(iValue - 20) > 0x4F )
		iValue = 0;

	szBuf[0] = 0;
	sprintf( szBuf, "%s", szTens[iValue / 10] );
	return szBuf;
}

// UTIL_FvoxTeens @ 0012d440. Note the out-of-range value here is 10, not 0 --
// this table starts at "ten" and has no "blip" entry.
char *UTIL_FvoxTeens( int iValue )
{
	static const char *const szTeens[10] =
	{
		"ten", "eleven", "twelve", "thirteen", "fourteen",
		"fifteen", "sixteen", "seventeen", "eighteen", "nineteen"
	};
	static char szBuf[192];

	if( (unsigned int)(iValue - 10) > 9 )
		iValue = 10;

	szBuf[0] = 0;
	sprintf( szBuf, "%s", szTeens[iValue - 10] );
	return szBuf;
}

// UTIL_FvoxHundreds @ 0012d5b0.
//
// The guard is `(unsigned)(iValue - 100) > 0x63`, so the ONLY accepted range is
// 100..199 and the only non-"blip" answer is "onehundred". There is no "two
// hundred" in the table at all. That is consistent rather than broken:
// UTIL_FvoxGetNumber's own entry guard is `(unsigned)(n - 1) <= 0xC6`, which
// caps the whole family at 199.
char *UTIL_FvoxHundreds( int iValue )
{
	static const char *const szHundreds[2] = { "blip", "onehundred" };
	static char szBuf[192];

	if( (unsigned int)(iValue - 100) > 0x63 )
		iValue = 0;

	szBuf[0] = 0;
	sprintf( szBuf, "%s", szHundreds[iValue / 100] );
	return szBuf;
}

// UTIL_FvoxGetNumber @ 0012d63c (UTIL_FvoxGetNumber__Fib -- second parameter
// is a bool).
//
// Spells iValue as vox words joined by '.'. bNoPrefix suppresses the "fvox/"
// path prefix, for when the caller is appending to a sentence that already has
// one.
//
// The teens arm is guarded on `!bTens`, so 10..19 is only reached when the tens
// arm did not fire -- correct, since "ten".."nineteen" have no tens word.
char *UTIL_FvoxGetNumber( int iValue, bool bNoPrefix )
{
	static char szOut[8192];
	char szPart[8192];
	int  iRest = iValue;
	bool bHundreds = false;
	bool bTens = false;
	bool bTeens = false;

	szOut[0] = 0;
	szPart[0] = 0;

	// (unsigned)(iValue - 1) <= 0xC6 == 1..199
	if( (unsigned int)(iValue - 1) > 0xC6 )
	{
		sprintf( szOut, "fvox/blip\n" );
		return szOut;
	}

	if( bNoPrefix )
		szOut[0] = 0;
	else
		strcpy( szOut, "fvox/" );

	if( iValue > 99 )
	{
		sprintf( szPart, "%s", UTIL_FvoxHundreds( iValue ) );
		strcat( szOut, szPart );
		bHundreds = true;
		iRest = iValue % 100;
	}

	if( iRest > 19 )
	{
		if( bHundreds )
			strcat( szOut, "." );
		sprintf( szPart, "%s", UTIL_FvoxTens( iRest ) );
		strcat( szOut, szPart );
		bTens = true;
		// NOTE: the original re-derives this from iValue, not iRest. Same
		// answer for every value it accepts, but reproduced as written.
		iRest = iValue % 10;
	}

	if( (unsigned int)(iRest - 10) <= 9 && !bTens )
	{
		if( bHundreds )
			strcat( szOut, "." );
		sprintf( szPart, "%s", UTIL_FvoxTeens( iRest ) );
		strcat( szOut, szPart );
		bTeens = true;
	}

	if( (unsigned int)(iRest - 1) <= 8 && !bTeens )
	{
		if( bTens || bHundreds )
			strcat( szOut, "." );
		sprintf( szPart, "%s", UTIL_FvoxDigits( iRest ) );
		strcat( szOut, szPart );
	}

	return szOut;
}

// UTIL_IsSubstring @ 0012c348 (UTIL_IsSubstring__FPCcT0b -- the third
// parameter is `b`, a bool, not an int).
//
// Walks pszHaystack one character at a time and reports whether pszNeedle
// occurs anywhere in it. The needle length comes from an inlined strlen at
// 0012c351..0012c39a -- the run of `cmp [esi],ah` / `test eax,0FF0000h` there
// is GCC 2.95's aligned strlen expansion, nothing more.
//
// Two original oddities, both reproduced rather than fixed:
//
//  * bEnable == false makes the function ALWAYS return false. The test at
//    0012c3a1 is inside the loop, so when it fails the body just walks ebx to
//    the end of the haystack and drops into `mov al,0` at 0012c3d6. Every
//    shipped call site passes 1, so this never fires in practice.
//  * The strncmp at 0012c3bf is dead. It is only reached when the strncasecmp
//    at 0012c3ad returned non-zero, and an exact match implies a
//    case-insensitive one, so it can never be the call that succeeds.
bool UTIL_IsSubstring( const char *pszHaystack, const char *pszNeedle, bool bEnable )
{
	size_t n = strlen( pszNeedle );

	for( const char *p = pszHaystack; *p; p++ )
	{
		if( !bEnable )
			continue;

		if( ntf_strnicmp( p, pszNeedle, n ) == 0 )
			return true;

		if( strncmp( p, pszNeedle, n ) == 0 )
			return true;
	}

	return false;
}

char *UTIL_dtos1( int d )
{
	static char buf[8];
	sprintf( buf, "%d", d );
	return buf;
}

char *UTIL_dtos2( int d )
{
	static char buf[8];
	sprintf( buf, "%d", d );
	return buf;
}

char *UTIL_dtos3( int d )
{
	static char buf[8];
	sprintf( buf, "%d", d );
	return buf;
}

char *UTIL_dtos4( int d )
{
	static char buf[8];
	sprintf( buf, "%d", d );
	return buf;
}

void UTIL_ShowMessage( const char *pString, CBaseEntity *pEntity )
{
	if ( !pEntity || !pEntity->IsNetClient() )
		return;

	MESSAGE_BEGIN( MSG_ONE, gmsgHudText, NULL, pEntity->edict() );
	WRITE_STRING( pString );
	MESSAGE_END();
}


void UTIL_ShowMessageAll( const char *pString )
{
	int		i;

	// loop through all players

	for ( i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *pPlayer = UTIL_PlayerByIndex( i );
		if ( pPlayer )
			UTIL_ShowMessage( pString, pPlayer );
	}
}

// Overloaded to add IGNORE_GLASS
void UTIL_TraceLine( const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, IGNORE_GLASS ignoreGlass, edict_t *pentIgnore, TraceResult *ptr )
{
	TRACE_LINE( vecStart, vecEnd, (igmon == ignore_monsters ? TRUE : FALSE) | (ignoreGlass?0x100:0), pentIgnore, ptr );
}


void UTIL_TraceLine( const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, edict_t *pentIgnore, TraceResult *ptr )
{
	TRACE_LINE( vecStart, vecEnd, (igmon == ignore_monsters ? TRUE : FALSE), pentIgnore, ptr );
}


void UTIL_TraceHull( const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, int hullNumber, edict_t *pentIgnore, TraceResult *ptr )
{
	TRACE_HULL( vecStart, vecEnd, (igmon == ignore_monsters ? TRUE : FALSE), hullNumber, pentIgnore, ptr );
}

void UTIL_TraceModel( const Vector &vecStart, const Vector &vecEnd, int hullNumber, edict_t *pentModel, TraceResult *ptr )
{
	g_engfuncs.pfnTraceModel( vecStart, vecEnd, hullNumber, pentModel, ptr );
}


TraceResult UTIL_GetGlobalTrace( )
{
	TraceResult tr;

	tr.fAllSolid		= gpGlobals->trace_allsolid;
	tr.fStartSolid		= gpGlobals->trace_startsolid;
	tr.fInOpen			= gpGlobals->trace_inopen;
	tr.fInWater			= gpGlobals->trace_inwater;
	tr.flFraction		= gpGlobals->trace_fraction;
	tr.flPlaneDist		= gpGlobals->trace_plane_dist;
	tr.pHit			= gpGlobals->trace_ent;
	tr.vecEndPos		= gpGlobals->trace_endpos;
	tr.vecPlaneNormal	= gpGlobals->trace_plane_normal;
	tr.iHitgroup		= gpGlobals->trace_hitgroup;
	return tr;
}


void UTIL_SetSize( entvars_t *pev, const Vector &vecMin, const Vector &vecMax )
{
	SET_SIZE( ENT(pev), vecMin, vecMax );
}


float UTIL_VecToYaw( const Vector &vec )
{
	return VEC_TO_YAW(vec);
}


void UTIL_SetOrigin( entvars_t *pev, const Vector &vecOrigin )
{
	SET_ORIGIN(ENT(pev), vecOrigin );
}

void UTIL_ParticleEffect( const Vector &vecOrigin, const Vector &vecDirection, ULONG ulColor, ULONG ulCount )
{
	PARTICLE_EFFECT( vecOrigin, vecDirection, (float)ulColor, (float)ulCount );
}


float UTIL_Approach( float target, float value, float speed )
{
	float delta = target - value;

	if ( delta > speed )
		value += speed;
	else if ( delta < -speed )
		value -= speed;
	else 
		value = target;

	return value;
}


float UTIL_ApproachAngle( float target, float value, float speed )
{
	target = UTIL_AngleMod( target );
	value = UTIL_AngleMod( target );
	
	float delta = target - value;

	// Speed is assumed to be positive
	if ( speed < 0 )
		speed = -speed;

	if ( delta < -180 )
		delta += 360;
	else if ( delta > 180 )
		delta -= 360;

	if ( delta > speed )
		value += speed;
	else if ( delta < -speed )
		value -= speed;
	else 
		value = target;

	return value;
}


float UTIL_AngleDistance( float next, float cur )
{
	float delta = next - cur;

	if ( delta < -180 )
		delta += 360;
	else if ( delta > 180 )
		delta -= 360;

	return delta;
}


float UTIL_SplineFraction( float value, float scale )
{
	value = scale * value;
	float valueSquared = value * value;

	// Nice little ease-in, ease-out spline-like curve
	return 3 * valueSquared - 2 * valueSquared * value;
}


char* UTIL_VarArgs( char *format, ... )
{
	va_list		argptr;
	static char		string[1024];
	
	va_start (argptr, format);
	vsprintf (string, format,argptr);
	va_end (argptr);

	return string;	
}
	
Vector UTIL_GetAimVector( edict_t *pent, float flSpeed )
{
	Vector tmp;
	GET_AIM_VECTOR(pent, flSpeed, tmp);
	return tmp;
}

int UTIL_IsMasterTriggered(string_t sMaster, CBaseEntity *pActivator)
{
	if (sMaster)
	{
		edict_t *pentTarget = FIND_ENTITY_BY_TARGETNAME(NULL, STRING(sMaster));
	
		if ( !FNullEnt(pentTarget) )
		{
			CBaseEntity *pMaster = CBaseEntity::Instance(pentTarget);
			if ( pMaster && (pMaster->ObjectCaps() & FCAP_MASTER) )
				return pMaster->IsTriggered( pActivator );
		}

		ALERT(at_console, "Master was null or not a master!\n");
	}

	// if this isn't a master entity, just say yes.
	return 1;
}

BOOL UTIL_ShouldShowBlood( int color )
{
	if ( color != DONT_BLEED )
	{
		if ( color == BLOOD_COLOR_RED )
		{
			if ( CVAR_GET_FLOAT("violence_hblood") != 0 )
				return TRUE;
		}
		else
		{
			if ( CVAR_GET_FLOAT("violence_ablood") != 0 )
				return TRUE;
		}
	}
	return FALSE;
}

int UTIL_PointContents(	const Vector &vec )
{
	return POINT_CONTENTS(vec);
}

void UTIL_BloodStream( const Vector &origin, const Vector &direction, int color, int amount )
{
	if ( !UTIL_ShouldShowBlood( color ) )
		return;

	if ( g_Language == LANGUAGE_GERMAN && color == BLOOD_COLOR_RED )
		color = 0;

	
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, origin );
		WRITE_BYTE( TE_BLOODSTREAM );
		WRITE_COORD( origin.x );
		WRITE_COORD( origin.y );
		WRITE_COORD( origin.z );
		WRITE_COORD( direction.x );
		WRITE_COORD( direction.y );
		WRITE_COORD( direction.z );
		WRITE_BYTE( color );
		WRITE_BYTE( min( amount, 255 ) );
	MESSAGE_END();
}				

//=============================================================================
//  UTIL_BloodDrips @ 0012c74c  (UTIL_BloodDrips__FRC6VectorT0ii)
//
//  1.9 dropped every stock gate (UTIL_ShouldShowBlood / DONT_BLEED / amount==0 /
//  g_Language / IsMultiplayer) -- the doubling at 0012c75b is unconditional --
//  and resolves both sprite indices INLINE with pfnPrecacheModel (0012c780,
//  0012c792) rather than reading g_sModelIndexBloodSpray / g_sModelIndexBloodDrop,
//  which no NeoTF symbol ever assigns.  `direction` is accepted and unused.
//  The negative clamp at 0012c76c snaps to 1, not 0.
//=============================================================================
void UTIL_BloodDrips( const Vector &origin, const Vector &direction, int color, int amount )
{
	int iSprayIndex;
	int iDropIndex;

	// 0012c75b: unconditional doubling, then clamp high before clamp low.
	amount *= 2;

	if ( amount > 255 )
		amount = 255;

	if ( amount < 0 )
		amount = 1;

	iSprayIndex = PRECACHE_MODEL( "sprites/bloodspray.spr" );	// 0012c780
	iDropIndex  = PRECACHE_MODEL( "sprites/blood.spr" );		// 0012c792

	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, origin );
		WRITE_BYTE( TE_BLOODSPRITE );
		WRITE_COORD( origin.x);								// pos
		WRITE_COORD( origin.y);
		WRITE_COORD( origin.z);
		WRITE_SHORT( iSprayIndex );							// initial sprite model
		WRITE_SHORT( iDropIndex );							// droplet sprite models
		WRITE_BYTE( color );								// color index into host_basepal
		WRITE_BYTE( min( max( 3, amount / 10 ), 16 ) );		// size
	MESSAGE_END();
}

Vector UTIL_RandomBloodVector( void )
{
	Vector direction;

	direction.x = RANDOM_FLOAT ( -1, 1 );
	direction.y = RANDOM_FLOAT ( -1, 1 );
	direction.z = RANDOM_FLOAT ( 0, 1 );

	return direction;
}


void UTIL_BloodDecalTrace( TraceResult *pTrace, int bloodColor )
{
	if ( UTIL_ShouldShowBlood( bloodColor ) )
	{
		if ( bloodColor == BLOOD_COLOR_RED )
			UTIL_DecalTrace( pTrace, DECAL_BLOOD1 + RANDOM_LONG(0,5) );
		else
			UTIL_DecalTrace( pTrace, DECAL_YBLOOD1 + RANDOM_LONG(0,5) );
	}
}


//=============================================================================
//  UTIL_DecalTrace @ 001293e4  (UTIL_DecalTrace__FP11TraceResulti)
//
//  Stock Valve body with two 1.9 edits: the index comes from NTF_GetDecalIndex
//  (001293fc) instead of gDecals[].index, and a UTIL_IsValidEntity(pTrace->pHit)
//  gate (00129430) sits between the flFraction test and the BSP-model test.
//=============================================================================
void UTIL_DecalTrace( TraceResult *pTrace, int decalNumber )
{
	short entityIndex;
	int index;
	int message;

	if ( decalNumber < 0 )
		return;

	index = NTF_GetDecalIndex( decalNumber );

	if ( index < 0 )
		return;

	if (pTrace->flFraction == 1.0)
		return;

	// 00129430: 1.9 rejects the trace outright unless the hit edict is live.
	if ( !UTIL_IsValidEntity( pTrace->pHit ) )
		return;

	// Only decal BSP models
	if ( pTrace->pHit )
	{
		CBaseEntity *pEntity = CBaseEntity::Instance( pTrace->pHit );
		if ( pEntity && !pEntity->IsBSPModel() )
			return;
		entityIndex = ENTINDEX( pTrace->pHit );
	}
	else 
		entityIndex = 0;

	message = TE_DECAL;
	if ( entityIndex != 0 )
	{
		if ( index > 255 )
		{
			message = TE_DECALHIGH;
			index -= 256;
		}
	}
	else
	{
		message = TE_WORLDDECAL;
		if ( index > 255 )
		{
			message = TE_WORLDDECALHIGH;
			index -= 256;
		}
	}
	
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( message );
		WRITE_COORD( pTrace->vecEndPos.x );
		WRITE_COORD( pTrace->vecEndPos.y );
		WRITE_COORD( pTrace->vecEndPos.z );
		WRITE_BYTE( index );
		if ( entityIndex )
			WRITE_SHORT( entityIndex );
	MESSAGE_END();
}

/*
==============
UTIL_PlayerDecalTrace

A player is trying to apply his custom decal for the spray can.
Tell connected clients to display it, or use the default spray can decal
if the custom can't be loaded.
==============
*/
void UTIL_PlayerDecalTrace( TraceResult *pTrace, int playernum, int decalNumber, BOOL bIsCustom )
{
	int index;

	if (!bIsCustom)
	{
		if ( decalNumber < 0 )
			return;

		index = gDecals[ decalNumber ].index;
		if ( index < 0 )
			return;
	}
	else
		index = decalNumber;

	if (pTrace->flFraction == 1.0)
		return;

	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_PLAYERDECAL );
		WRITE_BYTE ( playernum );
		WRITE_COORD( pTrace->vecEndPos.x );
		WRITE_COORD( pTrace->vecEndPos.y );
		WRITE_COORD( pTrace->vecEndPos.z );
		WRITE_SHORT( (short)ENTINDEX(pTrace->pHit) );
		WRITE_BYTE( index );
	MESSAGE_END();
}

//=============================================================================
//  UTIL_GunshotDecalTrace @ 00129564  (UTIL_GunshotDecalTrace__FP11TraceResulti)
//
//  Stock Valve body; the only 1.9 edit is NTF_GetDecalIndex at 0012957e.
//=============================================================================
void UTIL_GunshotDecalTrace( TraceResult *pTrace, int decalNumber )
{
	if ( decalNumber < 0 )
		return;

	int index = NTF_GetDecalIndex( decalNumber );
	if ( index < 0 )
		return;

	if (pTrace->flFraction == 1.0)
		return;

	MESSAGE_BEGIN( MSG_PAS, SVC_TEMPENTITY, pTrace->vecEndPos );
		WRITE_BYTE( TE_GUNSHOTDECAL );
		WRITE_COORD( pTrace->vecEndPos.x );
		WRITE_COORD( pTrace->vecEndPos.y );
		WRITE_COORD( pTrace->vecEndPos.z );
		WRITE_SHORT( (short)ENTINDEX(pTrace->pHit) );
		WRITE_BYTE( index );
	MESSAGE_END();
}


void UTIL_Sparks( const Vector &position )
{
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, position );
		WRITE_BYTE( TE_SPARKS );
		WRITE_COORD( position.x );
		WRITE_COORD( position.y );
		WRITE_COORD( position.z );
	MESSAGE_END();
}


void UTIL_Ricochet( const Vector &position, float scale )
{
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, position );
		WRITE_BYTE( TE_ARMOR_RICOCHET );
		WRITE_COORD( position.x );
		WRITE_COORD( position.y );
		WRITE_COORD( position.z );
		WRITE_BYTE( (int)(scale*10) );
	MESSAGE_END();
}


BOOL UTIL_TeamsMatch( const char *pTeamName1, const char *pTeamName2 )
{
	// Everyone matches unless it's teamplay
	if ( !g_pGameRules->IsTeamplay() )
		return TRUE;

	// Both on a team?
	if ( *pTeamName1 != 0 && *pTeamName2 != 0 )
	{
		if ( !stricmp( pTeamName1, pTeamName2 ) )	// Same Team?
			return TRUE;
	}

	return FALSE;
}


void UTIL_StringToVector( float *pVector, const char *pString )
{
	char *pstr, *pfront, tempString[128];
	int	j;

	strcpy( tempString, pString );
	pstr = pfront = tempString;

	for ( j = 0; j < 3; j++ )			// lifted from pr_edict.c
	{
		pVector[j] = atof( pfront );

		while ( *pstr && *pstr != ' ' )
			pstr++;
		if (!*pstr)
			break;
		pstr++;
		pfront = pstr;
	}
	if (j < 2)
	{
		/*
		ALERT( at_error, "Bad field in entity!! %s:%s == \"%s\"\n",
			pkvd->szClassName, pkvd->szKeyName, pkvd->szValue );
		*/
		for (j = j+1;j < 3; j++)
			pVector[j] = 0;
	}
}


void UTIL_StringToIntArray( int *pVector, int count, const char *pString )
{
	char *pstr, *pfront, tempString[128];
	int	j;

	strcpy( tempString, pString );
	pstr = pfront = tempString;

	for ( j = 0; j < count; j++ )			// lifted from pr_edict.c
	{
		pVector[j] = atoi( pfront );

		while ( *pstr && *pstr != ' ' )
			pstr++;
		if (!*pstr)
			break;
		pstr++;
		pfront = pstr;
	}

	for ( j++; j < count; j++ )
	{
		pVector[j] = 0;
	}
}

Vector UTIL_ClampVectorToBox( const Vector &input, const Vector &clampSize )
{
	Vector sourceVector = input;

	if ( sourceVector.x > clampSize.x )
		sourceVector.x -= clampSize.x;
	else if ( sourceVector.x < -clampSize.x )
		sourceVector.x += clampSize.x;
	else
		sourceVector.x = 0;

	if ( sourceVector.y > clampSize.y )
		sourceVector.y -= clampSize.y;
	else if ( sourceVector.y < -clampSize.y )
		sourceVector.y += clampSize.y;
	else
		sourceVector.y = 0;
	
	if ( sourceVector.z > clampSize.z )
		sourceVector.z -= clampSize.z;
	else if ( sourceVector.z < -clampSize.z )
		sourceVector.z += clampSize.z;
	else
		sourceVector.z = 0;

	return sourceVector.Normalize();
}


float UTIL_WaterLevel( const Vector &position, float minz, float maxz )
{
	Vector midUp = position;
	midUp.z = minz;

	if (UTIL_PointContents(midUp) != CONTENTS_WATER)
		return minz;

	midUp.z = maxz;
	if (UTIL_PointContents(midUp) == CONTENTS_WATER)
		return maxz;

	float diff = maxz - minz;
	while (diff > 1.0)
	{
		midUp.z = minz + diff/2.0;
		if (UTIL_PointContents(midUp) == CONTENTS_WATER)
		{
			minz = midUp.z;
		}
		else
		{
			maxz = midUp.z;
		}
		diff = maxz - minz;
	}

	return midUp.z;
}


extern DLL_GLOBAL	short	g_sModelIndexBubbles;// holds the index for the bubbles model

void UTIL_Bubbles( Vector mins, Vector maxs, int count )
{
	Vector mid =  (mins + maxs) * 0.5;

	float flHeight = UTIL_WaterLevel( mid,  mid.z, mid.z + 1024 );
	flHeight = flHeight - mins.z;

	MESSAGE_BEGIN( MSG_PAS, SVC_TEMPENTITY, mid );
		WRITE_BYTE( TE_BUBBLES );
		WRITE_COORD( mins.x );	// mins
		WRITE_COORD( mins.y );
		WRITE_COORD( mins.z );
		WRITE_COORD( maxs.x );	// maxz
		WRITE_COORD( maxs.y );
		WRITE_COORD( maxs.z );
		WRITE_COORD( flHeight );			// height
		WRITE_SHORT( g_sModelIndexBubbles );
		WRITE_BYTE( count ); // count
		WRITE_COORD( 8 ); // speed
	MESSAGE_END();
}

void UTIL_BubbleTrail( Vector from, Vector to, int count )
{
	float flHeight = UTIL_WaterLevel( from,  from.z, from.z + 256 );
	flHeight = flHeight - from.z;

	if (flHeight < 8)
	{
		flHeight = UTIL_WaterLevel( to,  to.z, to.z + 256 );
		flHeight = flHeight - to.z;
		if (flHeight < 8)
			return;

		// UNDONE: do a ploink sound
		flHeight = flHeight + to.z - from.z;
	}

	if (count > 255) 
		count = 255;

	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_BUBBLETRAIL );
		WRITE_COORD( from.x );	// mins
		WRITE_COORD( from.y );
		WRITE_COORD( from.z );
		WRITE_COORD( to.x );	// maxz
		WRITE_COORD( to.y );
		WRITE_COORD( to.z );
		WRITE_COORD( flHeight );			// height
		WRITE_SHORT( g_sModelIndexBubbles );
		WRITE_BYTE( count ); // count
		WRITE_COORD( 8 ); // speed
	MESSAGE_END();
}


void UTIL_Remove( CBaseEntity *pEntity )
{
	if ( !pEntity )
		return;

	pEntity->UpdateOnRemove();
	pEntity->pev->flags |= FL_KILLME;
	pEntity->pev->targetname = 0;
}


BOOL UTIL_IsValidEntity( edict_t *pent )
{
	if ( !pent || pent->free || (pent->v.flags & FL_KILLME) )
		return FALSE;
	return TRUE;
}


void UTIL_PrecacheOther( const char *szClassname )
{
	edict_t	*pent;

	pent = CREATE_NAMED_ENTITY( MAKE_STRING( szClassname ) );
	if ( FNullEnt( pent ) )
	{
		ALERT ( at_console, "NULL Ent in UTIL_PrecacheOther\n" );
		return;
	}
	
	CBaseEntity *pEntity = CBaseEntity::Instance (VARS( pent ));
	if (pEntity)
		pEntity->Precache( );
	REMOVE_ENTITY(pent);
}

//=========================================================
// UTIL_LogPrintf - Prints a logged message to console.
// Preceded by LOG: ( timestamp ) < message >
//=========================================================
void UTIL_LogPrintf( char *fmt, ... )
{
	va_list			argptr;
	static char		string[1024];
	
	va_start ( argptr, fmt );
	vsprintf ( string, fmt, argptr );
	va_end   ( argptr );

	// Print to server console
	ALERT( at_logged, "%s", string );
}

//=========================================================
// UTIL_DotPoints - returns the dot product of a line from
// src to check and vecdir.
//=========================================================
float UTIL_DotPoints ( const Vector &vecSrc, const Vector &vecCheck, const Vector &vecDir )
{
	Vector2D	vec2LOS;

	vec2LOS = ( vecCheck - vecSrc ).Make2D();
	vec2LOS = vec2LOS.Normalize();

	return DotProduct (vec2LOS , ( vecDir.Make2D() ) );
}


//=========================================================
// UTIL_StripToken - for redundant keynames
//=========================================================
void UTIL_StripToken( const char *pKey, char *pDest )
{
	int i = 0;

	while ( pKey[i] && pKey[i] != '#' )
	{
		pDest[i] = pKey[i];
		i++;
	}
	pDest[i] = 0;
}


// --------------------------------------------------------------
//
// CSave
//
// --------------------------------------------------------------
static int gSizes[FIELD_TYPECOUNT] = 
{
	sizeof(float),		// FIELD_FLOAT
	sizeof(int),		// FIELD_STRING
	sizeof(int),		// FIELD_ENTITY
	sizeof(int),		// FIELD_CLASSPTR
	sizeof(int),		// FIELD_EHANDLE
	sizeof(int),		// FIELD_entvars_t
	sizeof(int),		// FIELD_EDICT
	sizeof(float)*3,	// FIELD_VECTOR
	sizeof(float)*3,	// FIELD_POSITION_VECTOR
	sizeof(int *),		// FIELD_POINTER
	sizeof(int),		// FIELD_INTEGER
	sizeof(int *),		// FIELD_FUNCTION
	sizeof(int),		// FIELD_BOOLEAN
	sizeof(short),		// FIELD_SHORT
	sizeof(char),		// FIELD_CHARACTER
	sizeof(float),		// FIELD_TIME
	sizeof(int),		// FIELD_MODELNAME
	sizeof(int),		// FIELD_SOUNDNAME
};


// Base class includes common SAVERESTOREDATA pointer, and manages the entity table
CSaveRestoreBuffer :: CSaveRestoreBuffer( void )
{
	m_pdata = NULL;
}


CSaveRestoreBuffer :: CSaveRestoreBuffer( SAVERESTOREDATA *pdata )
{
	m_pdata = pdata;
}


CSaveRestoreBuffer :: ~CSaveRestoreBuffer( void )
{
}

int	CSaveRestoreBuffer :: EntityIndex( CBaseEntity *pEntity )
{
	if ( pEntity == NULL )
		return -1;
	return EntityIndex( pEntity->pev );
}


int	CSaveRestoreBuffer :: EntityIndex( entvars_t *pevLookup )
{
	if ( pevLookup == NULL )
		return -1;
	return EntityIndex( ENT( pevLookup ) );
}

int	CSaveRestoreBuffer :: EntityIndex( EOFFSET eoLookup )
{
	return EntityIndex( ENT( eoLookup ) );
}


int	CSaveRestoreBuffer :: EntityIndex( edict_t *pentLookup )
{
	if ( !m_pdata || pentLookup == NULL )
		return -1;

	int i;
	ENTITYTABLE *pTable;

	for ( i = 0; i < m_pdata->tableCount; i++ )
	{
		pTable = m_pdata->pTable + i;
		if ( pTable->pent == pentLookup )
			return i;
	}
	return -1;
}


edict_t *CSaveRestoreBuffer :: EntityFromIndex( int entityIndex )
{
	if ( !m_pdata || entityIndex < 0 )
		return NULL;

	int i;
	ENTITYTABLE *pTable;

	for ( i = 0; i < m_pdata->tableCount; i++ )
	{
		pTable = m_pdata->pTable + i;
		if ( pTable->id == entityIndex )
			return pTable->pent;
	}
	return NULL;
}


int	CSaveRestoreBuffer :: EntityFlagsSet( int entityIndex, int flags )
{
	if ( !m_pdata || entityIndex < 0 )
		return 0;
	if ( entityIndex > m_pdata->tableCount )
		return 0;

	m_pdata->pTable[ entityIndex ].flags |= flags;

	return m_pdata->pTable[ entityIndex ].flags;
}


void CSaveRestoreBuffer :: BufferRewind( int size )
{
	if ( !m_pdata )
		return;

	if ( m_pdata->size < size )
		size = m_pdata->size;

	m_pdata->pCurrentData -= size;
	m_pdata->size -= size;
}

#ifdef __GNUC__
extern "C" {
    unsigned _rotr ( unsigned val, int shift) {
        register unsigned lobit;        /* non-zero means lo bit set */
        register unsigned num = val;    /* number to rotate */

        shift &= 0x1f;                  /* modulo 32 -- this will also make
                                           negative shifts work */

        while (shift--) {
                lobit = num & 1;        /* get high bit */
                num >>= 1;              /* shift right one bit */
                if (lobit)
                        num |= 0x80000000;  /* set hi bit if lo bit was set */
        }

        return num;
    }
}
#endif

unsigned int CSaveRestoreBuffer :: HashString( const char *pszToken )
{
	unsigned int	hash = 0;

	while ( *pszToken )
		hash = _rotr( hash, 4 ) ^ *pszToken++;

	return hash;
}

unsigned short CSaveRestoreBuffer :: TokenHash( const char *pszToken )
{
	unsigned short	hash = (unsigned short)(HashString( pszToken ) % (unsigned)m_pdata->tokenCount );
	
#if _DEBUG
	static int tokensparsed = 0;
	tokensparsed++;
	if ( !m_pdata->tokenCount || !m_pdata->pTokens )
		ALERT( at_error, "No token table array in TokenHash()!" );
#endif

	for ( int i=0; i<m_pdata->tokenCount; i++ )
	{
#if _DEBUG
		static qboolean beentheredonethat = FALSE;
		if ( i > 50 && !beentheredonethat )
		{
			beentheredonethat = TRUE;
			ALERT( at_error, "CSaveRestoreBuffer :: TokenHash() is getting too full!" );
		}
#endif

		int	index = hash + i;
		if ( index >= m_pdata->tokenCount )
			index -= m_pdata->tokenCount;

		if ( !m_pdata->pTokens[index] || strcmp( pszToken, m_pdata->pTokens[index] ) == 0 )
		{
			m_pdata->pTokens[index] = (char *)pszToken;
			return index;
		}
	}
		
	// Token hash table full!!! 
	// [Consider doing overflow table(s) after the main table & limiting linear hash table search]
	ALERT( at_error, "CSaveRestoreBuffer :: TokenHash() is COMPLETELY FULL!" );
	return 0;
}

void CSave :: WriteData( const char *pname, int size, const char *pdata )
{
	BufferField( pname, size, pdata );
}


void CSave :: WriteShort( const char *pname, const short *data, int count )
{
	BufferField( pname, sizeof(short) * count, (const char *)data );
}


void CSave :: WriteInt( const char *pname, const int *data, int count )
{
	BufferField( pname, sizeof(int) * count, (const char *)data );
}


void CSave :: WriteFloat( const char *pname, const float *data, int count )
{
	BufferField( pname, sizeof(float) * count, (const char *)data );
}


void CSave :: WriteTime( const char *pname, const float *data, int count )
{
	int i;
	Vector tmp, input;

	BufferHeader( pname, sizeof(float) * count );
	for ( i = 0; i < count; i++ )
	{
		float tmp = data[0];

		// Always encode time as a delta from the current time so it can be re-based if loaded in a new level
		// Times of 0 are never written to the file, so they will be restored as 0, not a relative time
		if ( m_pdata )
			tmp -= m_pdata->time;

		BufferData( (const char *)&tmp, sizeof(float) );
		data ++;
	}
}


void CSave :: WriteString( const char *pname, const char *pdata )
{
#ifdef TOKENIZE
	short	token = (short)TokenHash( pdata );
	WriteShort( pname, &token, 1 );
#else
	BufferField( pname, strlen(pdata) + 1, pdata );
#endif
}


void CSave :: WriteString( const char *pname, const int *stringId, int count )
{
	int i, size;

#ifdef TOKENIZE
	short	token = (short)TokenHash( STRING( *stringId ) );
	WriteShort( pname, &token, 1 );
#else
#if 0
	if ( count != 1 )
		ALERT( at_error, "No string arrays!\n" );
	WriteString( pname, (char *)STRING(*stringId) );
#endif

	size = 0;
	for ( i = 0; i < count; i++ )
		size += strlen( STRING( stringId[i] ) ) + 1;

	BufferHeader( pname, size );
	for ( i = 0; i < count; i++ )
	{
		const char *pString = STRING(stringId[i]);
		BufferData( pString, strlen(pString)+1 );
	}
#endif
}


void CSave :: WriteVector( const char *pname, const Vector &value )
{
	WriteVector( pname, &value.x, 1 );
}


void CSave :: WriteVector( const char *pname, const float *value, int count )
{
	BufferHeader( pname, sizeof(float) * 3 * count );
	BufferData( (const char *)value, sizeof(float) * 3 * count );
}



void CSave :: WritePositionVector( const char *pname, const Vector &value )
{

	if ( m_pdata && m_pdata->fUseLandmark )
	{
		Vector tmp = value - m_pdata->vecLandmarkOffset;
		WriteVector( pname, tmp );
	}

	WriteVector( pname, value );
}


void CSave :: WritePositionVector( const char *pname, const float *value, int count )
{
	int i;
	Vector tmp, input;

	BufferHeader( pname, sizeof(float) * 3 * count );
	for ( i = 0; i < count; i++ )
	{
		Vector tmp( value[0], value[1], value[2] );

		if ( m_pdata && m_pdata->fUseLandmark )
			tmp = tmp - m_pdata->vecLandmarkOffset;

		BufferData( (const char *)&tmp.x, sizeof(float) * 3 );
		value += 3;
	}
}


void CSave :: WriteFunction( const char *pname, const int *data, int count )
{
	const char *functionName;

	functionName = NAME_FOR_FUNCTION( *data );
	if ( functionName )
		BufferField( pname, strlen(functionName) + 1, functionName );
	else
		ALERT( at_error, "Invalid function pointer in entity!" );
}


void EntvarsKeyvalue( entvars_t *pev, KeyValueData *pkvd )
{
	int i;
	TYPEDESCRIPTION		*pField;

	for ( i = 0; i < ENTVARS_COUNT; i++ )
	{
		pField = &gEntvarsDescription[i];

		if ( !stricmp( pField->fieldName, pkvd->szKeyName ) )
		{
			switch( pField->fieldType )
			{
			case FIELD_MODELNAME:
			case FIELD_SOUNDNAME:
			case FIELD_STRING:
				(*(int *)((char *)pev + pField->fieldOffset)) = ALLOC_STRING( pkvd->szValue );
				break;

			case FIELD_TIME:
			case FIELD_FLOAT:
				(*(float *)((char *)pev + pField->fieldOffset)) = atof( pkvd->szValue );
				break;

			case FIELD_INTEGER:
				(*(int *)((char *)pev + pField->fieldOffset)) = atoi( pkvd->szValue );
				break;

			case FIELD_POSITION_VECTOR:
			case FIELD_VECTOR:
				UTIL_StringToVector( (float *)((char *)pev + pField->fieldOffset), pkvd->szValue );
				break;

			default:
			case FIELD_EVARS:
			case FIELD_CLASSPTR:
			case FIELD_EDICT:
			case FIELD_ENTITY:
			case FIELD_POINTER:
				ALERT( at_error, "Bad field in entity!!\n" );
				break;
			}
			pkvd->fHandled = TRUE;
			return;
		}
	}
}



int CSave :: WriteEntVars( const char *pname, entvars_t *pev )
{
	return WriteFields( pname, pev, gEntvarsDescription, ENTVARS_COUNT );
}



int CSave :: WriteFields( const char *pname, void *pBaseData, TYPEDESCRIPTION *pFields, int fieldCount )
{
	int				i, j, actualCount, emptyCount;
	TYPEDESCRIPTION	*pTest;
	int				entityArray[MAX_ENTITYARRAY];

	// Precalculate the number of empty fields
	emptyCount = 0;
	for ( i = 0; i < fieldCount; i++ )
	{
		void *pOutputData;
		pOutputData = ((char *)pBaseData + pFields[i].fieldOffset );
		if ( DataEmpty( (const char *)pOutputData, pFields[i].fieldSize * gSizes[pFields[i].fieldType] ) )
			emptyCount++;
	}

	// Empty fields will not be written, write out the actual number of fields to be written
	actualCount = fieldCount - emptyCount;
	WriteInt( pname, &actualCount, 1 );

	for ( i = 0; i < fieldCount; i++ )
	{
		void *pOutputData;
		pTest = &pFields[ i ];
		pOutputData = ((char *)pBaseData + pTest->fieldOffset );

		// UNDONE: Must we do this twice?
		if ( DataEmpty( (const char *)pOutputData, pTest->fieldSize * gSizes[pTest->fieldType] ) )
			continue;

		switch( pTest->fieldType )
		{
		case FIELD_FLOAT:
			WriteFloat( pTest->fieldName, (float *)pOutputData, pTest->fieldSize );
		break;
		case FIELD_TIME:
			WriteTime( pTest->fieldName, (float *)pOutputData, pTest->fieldSize );
		break;
		case FIELD_MODELNAME:
		case FIELD_SOUNDNAME:
		case FIELD_STRING:
			WriteString( pTest->fieldName, (int *)pOutputData, pTest->fieldSize );
		break;
		case FIELD_CLASSPTR:
		case FIELD_EVARS:
		case FIELD_EDICT:
		case FIELD_ENTITY:
		case FIELD_EHANDLE:
			if ( pTest->fieldSize > MAX_ENTITYARRAY )
				ALERT( at_error, "Can't save more than %d entities in an array!!!\n", MAX_ENTITYARRAY );
			for ( j = 0; j < pTest->fieldSize; j++ )
			{
				switch( pTest->fieldType )
				{
					case FIELD_EVARS:
						entityArray[j] = EntityIndex( ((entvars_t **)pOutputData)[j] );
					break;
					case FIELD_CLASSPTR:
						entityArray[j] = EntityIndex( ((CBaseEntity **)pOutputData)[j] );
					break;
					case FIELD_EDICT:
						entityArray[j] = EntityIndex( ((edict_t **)pOutputData)[j] );
					break;
					case FIELD_ENTITY:
						entityArray[j] = EntityIndex( ((EOFFSET *)pOutputData)[j] );
					break;
					case FIELD_EHANDLE:
						entityArray[j] = EntityIndex( (CBaseEntity *)(((EHANDLE *)pOutputData)[j]) );
					break;
				}
			}
			WriteInt( pTest->fieldName, entityArray, pTest->fieldSize );
		break;
		case FIELD_POSITION_VECTOR:
			WritePositionVector( pTest->fieldName, (float *)pOutputData, pTest->fieldSize );
		break;
		case FIELD_VECTOR:
			WriteVector( pTest->fieldName, (float *)pOutputData, pTest->fieldSize );
		break;

		case FIELD_BOOLEAN:
		case FIELD_INTEGER:
			WriteInt( pTest->fieldName, (int *)pOutputData, pTest->fieldSize );
		break;

		case FIELD_SHORT:
			WriteData( pTest->fieldName, 2 * pTest->fieldSize, ((char *)pOutputData) );
		break;

		case FIELD_CHARACTER:
			WriteData( pTest->fieldName, pTest->fieldSize, ((char *)pOutputData) );
		break;

		// For now, just write the address out, we're not going to change memory while doing this yet!
		case FIELD_POINTER:
			WriteInt( pTest->fieldName, (int *)(char *)pOutputData, pTest->fieldSize );
		break;

		case FIELD_FUNCTION:
			WriteFunction( pTest->fieldName, (int *)(char *)pOutputData, pTest->fieldSize );
		break;
		default:
			ALERT( at_error, "Bad field type\n" );
		}
	}

	return 1;
}


void CSave :: BufferString( char *pdata, int len )
{
	char c = 0;

	BufferData( pdata, len );		// Write the string
	BufferData( &c, 1 );			// Write a null terminator
}


int CSave :: DataEmpty( const char *pdata, int size )
{
	for ( int i = 0; i < size; i++ )
	{
		if ( pdata[i] )
			return 0;
	}
	return 1;
}


void CSave :: BufferField( const char *pname, int size, const char *pdata )
{
	BufferHeader( pname, size );
	BufferData( pdata, size );
}


void CSave :: BufferHeader( const char *pname, int size )
{
	short	hashvalue = TokenHash( pname );
	if ( size > 1<<(sizeof(short)*8) )
		ALERT( at_error, "CSave :: BufferHeader() size parameter exceeds 'short'!" );
	BufferData( (const char *)&size, sizeof(short) );
	BufferData( (const char *)&hashvalue, sizeof(short) );
}


void CSave :: BufferData( const char *pdata, int size )
{
	if ( !m_pdata )
		return;

	if ( m_pdata->size + size > m_pdata->bufferSize )
	{
		ALERT( at_error, "Save/Restore overflow!" );
		m_pdata->size = m_pdata->bufferSize;
		return;
	}

	memcpy( m_pdata->pCurrentData, pdata, size );
	m_pdata->pCurrentData += size;
	m_pdata->size += size;
}



// --------------------------------------------------------------
//
// CRestore
//
// --------------------------------------------------------------

int CRestore::ReadField( void *pBaseData, TYPEDESCRIPTION *pFields, int fieldCount, int startField, int size, char *pName, void *pData )
{
	int i, j, stringCount, fieldNumber, entityIndex;
	TYPEDESCRIPTION *pTest;
	float	time, timeData;
	Vector	position;
	edict_t	*pent;
	char	*pString;

	time = 0;
	position = Vector(0,0,0);

	if ( m_pdata )
	{
		time = m_pdata->time;
		if ( m_pdata->fUseLandmark )
			position = m_pdata->vecLandmarkOffset;
	}

	for ( i = 0; i < fieldCount; i++ )
	{
		fieldNumber = (i+startField)%fieldCount;
		pTest = &pFields[ fieldNumber ];
		if ( !stricmp( pTest->fieldName, pName ) )
		{
			if ( !m_global || !(pTest->flags & FTYPEDESC_GLOBAL) )
			{
				for ( j = 0; j < pTest->fieldSize; j++ )
				{
					void *pOutputData = ((char *)pBaseData + pTest->fieldOffset + (j*gSizes[pTest->fieldType]) );
					void *pInputData = (char *)pData + j * gSizes[pTest->fieldType];

					switch( pTest->fieldType )
					{
					case FIELD_TIME:
						timeData = *(float *)pInputData;
						// Re-base time variables
						timeData += time;
						*((float *)pOutputData) = timeData;
					break;
					case FIELD_FLOAT:
						*((float *)pOutputData) = *(float *)pInputData;
					break;
					case FIELD_MODELNAME:
					case FIELD_SOUNDNAME:
					case FIELD_STRING:
						// Skip over j strings
						pString = (char *)pData;
						for ( stringCount = 0; stringCount < j; stringCount++ )
						{
							while (*pString)
								pString++;
							pString++;
						}
						pInputData = pString;
						if ( strlen( (char *)pInputData ) == 0 )
							*((int *)pOutputData) = 0;
						else
						{
							int string;

							string = ALLOC_STRING( (char *)pInputData );
							
							*((int *)pOutputData) = string;

							if ( !FStringNull( string ) && m_precache )
							{
								if ( pTest->fieldType == FIELD_MODELNAME )
									PRECACHE_MODEL( (char *)STRING( string ) );
								else if ( pTest->fieldType == FIELD_SOUNDNAME )
									PRECACHE_SOUND( (char *)STRING( string ) );
							}
						}
					break;
					case FIELD_EVARS:
						entityIndex = *( int *)pInputData;
						pent = EntityFromIndex( entityIndex );
						if ( pent )
							*((entvars_t **)pOutputData) = VARS(pent);
						else
							*((entvars_t **)pOutputData) = NULL;
					break;
					case FIELD_CLASSPTR:
						entityIndex = *( int *)pInputData;
						pent = EntityFromIndex( entityIndex );
						if ( pent )
							*((CBaseEntity **)pOutputData) = CBaseEntity::Instance(pent);
						else
							*((CBaseEntity **)pOutputData) = NULL;
					break;
					case FIELD_EDICT:
						entityIndex = *( int *)pInputData;
						pent = EntityFromIndex( entityIndex );
						*((edict_t **)pOutputData) = pent;
					break;
					case FIELD_EHANDLE:
						// Input and Output sizes are different!
						pOutputData = (char *)pOutputData + j*(sizeof(EHANDLE) - gSizes[pTest->fieldType]);
						entityIndex = *( int *)pInputData;
						pent = EntityFromIndex( entityIndex );
						if ( pent )
							*((EHANDLE *)pOutputData) = CBaseEntity::Instance(pent);
						else
							*((EHANDLE *)pOutputData) = NULL;
					break;
					case FIELD_ENTITY:
						entityIndex = *( int *)pInputData;
						pent = EntityFromIndex( entityIndex );
						if ( pent )
							*((EOFFSET *)pOutputData) = OFFSET(pent);
						else
							*((EOFFSET *)pOutputData) = 0;
					break;
					case FIELD_VECTOR:
						((float *)pOutputData)[0] = ((float *)pInputData)[0];
						((float *)pOutputData)[1] = ((float *)pInputData)[1];
						((float *)pOutputData)[2] = ((float *)pInputData)[2];
					break;
					case FIELD_POSITION_VECTOR:
						((float *)pOutputData)[0] = ((float *)pInputData)[0] + position.x;
						((float *)pOutputData)[1] = ((float *)pInputData)[1] + position.y;
						((float *)pOutputData)[2] = ((float *)pInputData)[2] + position.z;
					break;

					case FIELD_BOOLEAN:
					case FIELD_INTEGER:
						*((int *)pOutputData) = *( int *)pInputData;
					break;

					case FIELD_SHORT:
						*((short *)pOutputData) = *( short *)pInputData;
					break;

					case FIELD_CHARACTER:
						*((char *)pOutputData) = *( char *)pInputData;
					break;

					case FIELD_POINTER:
						*((int *)pOutputData) = *( int *)pInputData;
					break;
					case FIELD_FUNCTION:
						if ( strlen( (char *)pInputData ) == 0 )
							*((int *)pOutputData) = 0;
						else
							*((int *)pOutputData) = FUNCTION_FROM_NAME( (char *)pInputData );
					break;

					default:
						ALERT( at_error, "Bad field type\n" );
					}
				}
			}
#if 0
			else
			{
				ALERT( at_console, "Skipping global field %s\n", pName );
			}
#endif
			return fieldNumber;
		}
	}

	return -1;
}


int CRestore::ReadEntVars( const char *pname, entvars_t *pev )
{
	return ReadFields( pname, pev, gEntvarsDescription, ENTVARS_COUNT );
}


int CRestore::ReadFields( const char *pname, void *pBaseData, TYPEDESCRIPTION *pFields, int fieldCount )
{
	unsigned short	i, token;
	int		lastField, fileCount;
	HEADER	header;

	i = ReadShort();
	ASSERT( i == sizeof(int) );			// First entry should be an int

	token = ReadShort();

	// Check the struct name
	if ( token != TokenHash(pname) )			// Field Set marker
	{
//		ALERT( at_error, "Expected %s found %s!\n", pname, BufferPointer() );
		BufferRewind( 2*sizeof(short) );
		return 0;
	}

	// Skip over the struct name
	fileCount = ReadInt();						// Read field count

	lastField = 0;								// Make searches faster, most data is read/written in the same order

	// Clear out base data
	for ( i = 0; i < fieldCount; i++ )
	{
		// Don't clear global fields
		if ( !m_global || !(pFields[i].flags & FTYPEDESC_GLOBAL) )
			memset( ((char *)pBaseData + pFields[i].fieldOffset), 0, pFields[i].fieldSize * gSizes[pFields[i].fieldType] );
	}

	for ( i = 0; i < fileCount; i++ )
	{
		BufferReadHeader( &header );
		lastField = ReadField( pBaseData, pFields, fieldCount, lastField, header.size, m_pdata->pTokens[header.token], header.pData );
		lastField++;
	}
	
	return 1;
}


void CRestore::BufferReadHeader( HEADER *pheader )
{
	ASSERT( pheader!=NULL );
	pheader->size = ReadShort();				// Read field size
	pheader->token = ReadShort();				// Read field name token
	pheader->pData = BufferPointer();			// Field Data is next
	BufferSkipBytes( pheader->size );			// Advance to next field
}


short	CRestore::ReadShort( void )
{
	short tmp = 0;

	BufferReadBytes( (char *)&tmp, sizeof(short) );

	return tmp;
}

int	CRestore::ReadInt( void )
{
	int tmp = 0;

	BufferReadBytes( (char *)&tmp, sizeof(int) );

	return tmp;
}

int CRestore::ReadNamedInt( const char *pName )
{
	HEADER header;

	BufferReadHeader( &header );
	return ((int *)header.pData)[0];
}

char *CRestore::ReadNamedString( const char *pName )
{
	HEADER header;

	BufferReadHeader( &header );
#ifdef TOKENIZE
	return (char *)(m_pdata->pTokens[*(short *)header.pData]);
#else
	return (char *)header.pData;
#endif
}


char *CRestore::BufferPointer( void )
{
	if ( !m_pdata )
		return NULL;

	return m_pdata->pCurrentData;
}

void CRestore::BufferReadBytes( char *pOutput, int size )
{
	ASSERT( m_pdata !=NULL );

	if ( !m_pdata || Empty() )
		return;

	if ( (m_pdata->size + size) > m_pdata->bufferSize )
	{
		ALERT( at_error, "Restore overflow!" );
		m_pdata->size = m_pdata->bufferSize;
		return;
	}

	if ( pOutput )
		memcpy( pOutput, m_pdata->pCurrentData, size );
	m_pdata->pCurrentData += size;
	m_pdata->size += size;
}


void CRestore::BufferSkipBytes( int bytes )
{
	BufferReadBytes( NULL, bytes );
}

int CRestore::BufferSkipZString( void )
{
	char *pszSearch;
	int	 len;

	if ( !m_pdata )
		return 0;

	int maxLen = m_pdata->bufferSize - m_pdata->size;

	len = 0;
	pszSearch = m_pdata->pCurrentData;
	while ( *pszSearch++ && len < maxLen )
		len++;

	len++;

	BufferSkipBytes( len );

	return len;
}

int	CRestore::BufferCheckZString( const char *string )
{
	if ( !m_pdata )
		return 0;

	int maxLen = m_pdata->bufferSize - m_pdata->size;
	int len = strlen( string );
	if ( len <= maxLen )
	{
		if ( !strncmp( string, m_pdata->pCurrentData, len ) )
			return 1;
	}
	return 0;
}

// *************************
// ****** NeoTF Stuff ******
// *************************

// void UTIL_TraceLine(const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, IGNORE_GLASS ignoreGlass, edict_t *pentIgnore, TraceResult *ptr)
// int Reflect is the reflection line that is actually to be traced, thus a number of calls are required
void UTIL_TraceReflect(const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, IGNORE_GLASS ignoreGlass, edict_t *pentIgnore, TraceResult *ptr, int Reflect)
{
	Vector tVector, tStart, tEnd;
    TraceResult ttr;
    int counter;

    tStart = vecStart;
    tEnd = vecEnd;
    ttr = *ptr;
    
    for(counter = 0;counter<Reflect;counter++)
    {
    	UTIL_TraceLine(tStart, tEnd, igmon, ignoreGlass, pentIgnore, &ttr);
		tEnd = ((tEnd-tStart).Length())*((2*DotProduct(-(tEnd-tStart).Normalize(),ttr.vecPlaneNormal)*ttr.vecPlaneNormal)+(tEnd-tStart).Normalize());
        tStart = ttr.vecEndPos;
   		if (ttr.flFraction >= 1.0)
        	break;
    }

    *ptr = ttr;
}

void UTIL_TraceReflect(const Vector &vecStart, const Vector &vecEnd, IGNORE_MONSTERS igmon, edict_t *pentIgnore, TraceResult *ptr, int Reflect)
{
	Vector tVector, tStart, tEnd;
    TraceResult ttr;
    int counter;

    tStart = vecStart;
    tEnd = vecEnd;
    ttr = *ptr;

    for(counter = 0;counter<Reflect;counter++)
    {
    	UTIL_TraceLine(tStart, tEnd, igmon, pentIgnore, &ttr);
		tEnd = ((tEnd-tStart).Length())*((2*DotProduct(-(tEnd-tStart).Normalize(),ttr.vecPlaneNormal)*ttr.vecPlaneNormal)+(tEnd-tStart).Normalize());
        tStart = ttr.vecEndPos;
   		if (ttr.flFraction >= 1.0)
        	break;
    }

    *ptr = ttr;
}


char *UTIL_StringSearchReplace(const char *Search, const char *Replace, const char *Input)
{
	static char Output[8192], Temp[8192];
    char *ptr;
    sprintf(Output, "%s", Input);
    while(ptr = strstr(Output, Search))
    {
        *ptr = '\0';
    	sprintf(Temp, "%s%s%s", Output, Replace, ptr + strlen(Search));
        sprintf(Output, "%s", Temp);
    }
    return Output;
}

bool UTIL_CheckBox(Vector Origin, Vector Dimensions)
{
	// This function checks up, down, left, right, front and back in Dimensions/2 units in each direction from the origin. It's for establishing
    // whether it's OK for items to be placed in a certain position, but it isn't foolproof -- doesn't check diagolnals or slope of land etc.

    TraceResult tr;
    UTIL_TraceLine(Origin, Origin + Vector(Dimensions.x/2, 0, 0), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;
    UTIL_TraceLine(Origin, Origin - Vector(Dimensions.x/2, 0, 0), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;
    UTIL_TraceLine(Origin, Origin + Vector(0, Dimensions.y/2, 0), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;
    UTIL_TraceLine(Origin, Origin - Vector(0, Dimensions.y/2, 0), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;
    UTIL_TraceLine(Origin, Origin + Vector(0, 0, Dimensions.z/2), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;
    UTIL_TraceLine(Origin, Origin - Vector(0, 0, Dimensions.z/2), dont_ignore_monsters, NULL, &tr);
    if(tr.flFraction!=1.0) return 0;

    return 1;
}

float UTIL_TossAngleFromSpeed(Vector Origin, Vector Target, float Speed)
{
	// Projectile motion equation:
    // y = utsin(theta) - (gt^2)/2
    // x = utcos(theta)
    // y = xtan(theta) - (gx^2)/(2(v^2)(cos(theta)^2))

    // NOTE: I wasn't able to solve for angle knowing velocity and position. Could be unsolvable.

    float x = sqrt((Target.x - Origin.x)*(Target.x - Origin.x) + (Target.y - Origin.y)*(Target.y - Origin.y));
    float y = Target.z - Origin.z;
    float v = Speed;

    // Still unfinished in 1.9.0: UTIL_TossAngleFromSpeed @ the shipped binary
    // decompiles to a bare "return 0.0", so the whole computation above is dead
    // and the function always yields 0. Made explicit here -- 1.1 fell off the
    // end of a non-void function, which is undefined behaviour.
    return 0;
}

float UTIL_TossSpeedFromAngle(Vector Origin, Vector Target, float Theta)
{
	float speed;
    float speedsq;
	float Alpha = atan((Target.z - Origin.z) / sqrt((Target.x - Origin.x)*(Target.x - Origin.x) + (Target.y - Origin.y)*(Target.y - Origin.y)));
    // ALERT(at_console, "> From UTIL: Theta %d\n", (int)(Theta*180/M_PI));
    if((Theta + Alpha) >= M_PI/2) Theta = 0;
    speedsq = ((Target - Origin).Length() * CVAR_GET_FLOAT("sv_gravity") * 0.65 * pow(cos(Alpha),2)) / (2 * sin(Theta) * cos(Theta + Alpha));
    // ALERT(at_console, "> From UTIL: speedsq %d\n", (int)speedsq);
    if(speedsq >= 0)
    {
    	speed = sqrt(speedsq);
        return speed;
    }
    else
    {
    	// ALERT(at_console, "> ERROR: Negative speedsq in Toss\n");
		speed = sqrt(-speedsq);
	    return speed;
    }
}

// ********************************
// ****** End of NeoTF Stuff ******
// ********************************

bool FInViewCone(Vector *pOrigin, edict_t *pEdict)
{
   Vector2D vec2LOS;
   float    flDot;

   UTIL_MakeVectors ( pEdict->v.angles );

   vec2LOS = ( *pOrigin - pEdict->v.origin ).Make2D();
   vec2LOS = vec2LOS.Normalize();

   flDot = DotProduct (vec2LOS , gpGlobals->v_forward.Make2D() );

   if ( flDot > 0.50 )  // 60 degree field of view 
   {
      return TRUE;
   }
   else
   {
      return FALSE;
   }
}


bool FVisible( const Vector &vecOrigin, edict_t *pEdict )
{
   TraceResult tr;
   Vector      vecLookerOrigin;

   // look through caller's eyes
   vecLookerOrigin = pEdict->v.origin + pEdict->v.view_ofs;

   int bInWater = (UTIL_PointContents (vecOrigin) == CONTENTS_WATER);
   int bLookerInWater = (UTIL_PointContents (vecLookerOrigin) == CONTENTS_WATER);

   // don't look through water
   if (bInWater != bLookerInWater)
      return FALSE;

   UTIL_TraceLine(vecLookerOrigin, vecOrigin, ignore_monsters, ignore_glass, pEdict, &tr);

   if (tr.flFraction != 1.0)
   {
      return FALSE;  // Line of sight is not established
   }
   else
   {
      return TRUE;  // line of sight is valid.
   }
}


// ===========================================================================
// FVisible @ 0012a150  (FVisible__FRC6VectorT0b)
//
// Point-to-point overload with an explicit "don't care about water" flag; it
// was missing from the tree entirely. Same shape as the edict form above,
// except the water mismatch is only fatal when bIgnoreWater is false
// (0012A1A2 jz straight to the trace, 0012A1A4 cmp arg_8,0 / jz to the false
// exit) and the ignore entity is the global g_pBodyQueueHead (0012A1B1)
// rather than a looker.
//
// The result test at 0012A1CB is `and ah,44h / xor ah,40h / jnz` -- the
// NOT-EQUAL form -- so line of sight is established only on an exactly
// unobstructed trace.
// ===========================================================================
bool FVisible( const Vector &vecOrigin, const Vector &vecDest, bool bIgnoreWater )
{
   extern edict_t *g_pBodyQueueHead;   // ntf_svcmd.cpp -- no header declares it
   TraceResult tr;

   int bDestInWater   = (UTIL_PointContents (vecDest)   == CONTENTS_WATER);
   int bOriginInWater = (UTIL_PointContents (vecOrigin) == CONTENTS_WATER);

   if (bDestInWater != bOriginInWater && !bIgnoreWater)
      return false;

   UTIL_TraceLine(vecOrigin, vecDest, ignore_monsters, ignore_glass,
                  g_pBodyQueueHead, &tr);

   return tr.flFraction == 1.0;
}


void UTIL_DumpEntity(edict_t *pEntity, int iIndent)
{
	char  szIndent[128];
	char *p = szIndent;
	int   n = iIndent + 1;

	if(n > 0)
	{
		do
		{
			*p++ = ' ';
			n--;
		}
		while(n);
	}

	*p = '\0';

	iIndent += 5;	// 0012b22e -- the parameter itself is bumped

	UTIL_LogPrintf("%s ---- entity dump of 0x%x ----\n", szIndent, (unsigned int)pEntity);
	UTIL_LogPrintf("%sClassname     : %s\n", szIndent, STRING(pEntity->v.classname));
	UTIL_LogPrintf("%sNetname       : %s\n", szIndent, STRING(pEntity->v.netname));
	UTIL_LogPrintf("%sGlobalname    : %s\n", szIndent, STRING(pEntity->v.globalname));
	UTIL_LogPrintf("%sImpacttime : %f, Starttime: %f\n", szIndent,
	               pEntity->v.impacttime, pEntity->v.starttime);
	UTIL_LogPrintf("%sFixangle : %d, Idealpitch: %f, Pitch_speed: %f, Idealyaw: %f, Yaw_speed: %f\n",
	               szIndent, pEntity->v.fixangle, pEntity->v.idealpitch,
	               pEntity->v.pitch_speed, pEntity->v.ideal_yaw, pEntity->v.yaw_speed);
	UTIL_LogPrintf("%sModelindex    : %d\n", szIndent, pEntity->v.modelindex);
	UTIL_LogPrintf("%sModel         : %s\n", szIndent, STRING(pEntity->v.model));
	UTIL_LogPrintf("%sViewmodel     : %d\n", szIndent, pEntity->v.viewmodel);
	UTIL_LogPrintf("%sWeaponmodel   : %d\n", szIndent, pEntity->v.weaponmodel);
	UTIL_LogPrintf("%sltime         : %f\n", szIndent, pEntity->v.ltime);
	UTIL_LogPrintf("%sNextThink     : %f\n", szIndent, pEntity->v.nextthink);
	UTIL_LogPrintf("%sMovetype: %d, Solid: %d, Skin: %d, Body: %d, Effects: %d\n",
	               szIndent, pEntity->v.movetype, pEntity->v.solid,
	               pEntity->v.skin, pEntity->v.body, pEntity->v.effects);
	UTIL_LogPrintf("%sGravity       : %f\n", szIndent, pEntity->v.gravity);
	UTIL_LogPrintf("%sFriction      : %f\n", szIndent, pEntity->v.friction);
	UTIL_LogPrintf("%sLight_level   : %d\n", szIndent, pEntity->v.light_level);
	UTIL_LogPrintf("%sSequence : %d, Gaitsequence: %d\n", szIndent,
	               pEntity->v.sequence, pEntity->v.gaitsequence);
	UTIL_LogPrintf("%sFrame : %f, Animtime: %f, Framerate: %f\n", szIndent,
	               pEntity->v.frame, pEntity->v.animtime, pEntity->v.framerate);
	UTIL_LogPrintf("%sHealth        : %f\n", szIndent, pEntity->v.health);
	UTIL_LogPrintf("%sFrags         : %f\n", szIndent, pEntity->v.frags);
	UTIL_LogPrintf("%sWeapons       : %d\n", szIndent, pEntity->v.weapons);
	UTIL_LogPrintf("%sDeadFlag      : %d\n", szIndent, pEntity->v.deadflag);

	UTIL_LogPrintf("%sChain         : 0x%x\n", szIndent, (unsigned int)pEntity->v.chain);
	if(!FNullEnt(pEntity->v.chain))
		UTIL_DumpEntity(pEntity->v.chain, iIndent);

	UTIL_LogPrintf("%sDmgInflictor  : 0x%x\n", szIndent, (unsigned int)pEntity->v.dmg_inflictor);
	if(!FNullEnt(pEntity->v.dmg_inflictor))
		UTIL_DumpEntity(pEntity->v.dmg_inflictor, iIndent);

	UTIL_LogPrintf("%sEnemy         : 0x%x\n", szIndent, (unsigned int)pEntity->v.enemy);
	if(!FNullEnt(pEntity->v.enemy))
		UTIL_DumpEntity(pEntity->v.enemy, iIndent);

	UTIL_LogPrintf("%sAiment        : 0x%x\n", szIndent, (unsigned int)pEntity->v.aiment);
	if(!FNullEnt(pEntity->v.aiment))
		UTIL_DumpEntity(pEntity->v.aiment, iIndent);

	UTIL_LogPrintf("%sOwner         : 0x%x\n", szIndent, (unsigned int)pEntity->v.owner);
	if(!FNullEnt(pEntity->v.owner))
		UTIL_DumpEntity(pEntity->v.owner, iIndent);

	UTIL_LogPrintf("%sGroundentity  : 0x%x\n", szIndent, (unsigned int)pEntity->v.groundentity);
	if(!FNullEnt(pEntity->v.groundentity))
		UTIL_DumpEntity(pEntity->v.groundentity, iIndent);

	UTIL_LogPrintf("%sSpawnflags     : 0x%x\n", szIndent, pEntity->v.spawnflags);
	UTIL_LogPrintf("%sFlags          : 0x%x\n", szIndent, pEntity->v.flags);
	UTIL_LogPrintf("%sColormap       : 0x%x\n", szIndent, pEntity->v.colormap);
	UTIL_LogPrintf("%sTeam           : %d\n", szIndent, pEntity->v.team);
	UTIL_LogPrintf("%smax_health     : %f\n", szIndent, pEntity->v.max_health);
	UTIL_LogPrintf("%steleport_time  : %f\n", szIndent, pEntity->v.teleport_time);
	UTIL_LogPrintf("%sarmortype : %f, armorvalue :%f\n", szIndent,
	               pEntity->v.armortype, pEntity->v.armorvalue);
	UTIL_LogPrintf("%swaterlevel: %d, watertype :%d\n", szIndent,
	               pEntity->v.waterlevel, pEntity->v.watertype);
	UTIL_LogPrintf("%sTarget         : %s\n", szIndent, STRING(pEntity->v.target));
	UTIL_LogPrintf("%sTarget Name    : %s\n", szIndent, STRING(pEntity->v.targetname));
	UTIL_LogPrintf("%sNetname        : %s\n", szIndent, STRING(pEntity->v.netname));
	UTIL_LogPrintf("%sMessage        : %s\n", szIndent, STRING(pEntity->v.message));
	UTIL_LogPrintf("%sdmg_take : %f, dmg_save: %f, dmg: %f, dmgtime: %f\n", szIndent,
	               pEntity->v.dmg_take, pEntity->v.dmg_save,
	               pEntity->v.dmg, pEntity->v.dmgtime);
	UTIL_LogPrintf("%snoise : %s, noise1: %s, noise2: %s, noise3: %s\n", szIndent,
	               STRING(pEntity->v.noise), STRING(pEntity->v.noise1),
	               STRING(pEntity->v.noise2), STRING(pEntity->v.noise3));
	UTIL_LogPrintf("%sspeed : %f, air_finished: %f, pain_finished: %f, radsuit_finished: %f\n",
	               szIndent, pEntity->v.speed, pEntity->v.air_finished,
	               pEntity->v.pain_finished, pEntity->v.radsuit_finished);
	UTIL_LogPrintf("%sPlayer Class   : %d\n", szIndent, pEntity->v.playerclass);
	UTIL_LogPrintf("%sMax Speed      : %f\n", szIndent, pEntity->v.maxspeed);
	UTIL_LogPrintf("%sFOV            : %f\n", szIndent, pEntity->v.fov);
	UTIL_LogPrintf("%sWeaponanim: %d, pushmsec: %d, bInDuck: %d\n", szIndent,
	               pEntity->v.weaponanim, pEntity->v.pushmsec, pEntity->v.bInDuck);
	UTIL_LogPrintf("%sflTimeStepSound: %d, flSwimTime: %d, flDuckTime: %d, iStepLeft: %d, flFallVelocity: %f\n",
	               szIndent, pEntity->v.flTimeStepSound, pEntity->v.flSwimTime,
	               pEntity->v.flDuckTime, pEntity->v.iStepLeft, pEntity->v.flFallVelocity);
	UTIL_LogPrintf("%sgamestate: %d, oldbuttons: %d, gropuinfo: %d\n", szIndent,
	               pEntity->v.gamestate, pEntity->v.oldbuttons, pEntity->v.groupinfo);
	UTIL_LogPrintf("%siuser1         : %d\n", szIndent, pEntity->v.iuser1);
	UTIL_LogPrintf("%siuser2         : %d\n", szIndent, pEntity->v.iuser2);
	UTIL_LogPrintf("%siuser3         : %d\n", szIndent, pEntity->v.iuser3);
	UTIL_LogPrintf("%siuser4         : %d\n", szIndent, pEntity->v.iuser4);
	UTIL_LogPrintf("%sfuser1         : %f\n", szIndent, pEntity->v.fuser1);
	UTIL_LogPrintf("%sfuser2         : %f\n", szIndent, pEntity->v.fuser2);
	UTIL_LogPrintf("%sfuser3         : %f\n", szIndent, pEntity->v.fuser3);
	UTIL_LogPrintf("%sfuser4         : %f\n", szIndent, pEntity->v.fuser4);

	UTIL_LogPrintf("%seuser1         : 0x%x\n", szIndent, (unsigned int)pEntity->v.euser1);
	if(pEntity->v.euser1)
		UTIL_DumpEntity(pEntity->v.euser1, iIndent);

	UTIL_LogPrintf("%seuser2         : 0x%x\n", szIndent, (unsigned int)pEntity->v.euser2);
	if(!FNullEnt(pEntity->v.euser2))
		UTIL_DumpEntity(pEntity->v.euser2, iIndent);

	UTIL_LogPrintf("%seuser3         : 0x%x\n", szIndent, (unsigned int)pEntity->v.euser3);
	if(!FNullEnt(pEntity->v.euser3))
		UTIL_DumpEntity(pEntity->v.euser3, iIndent);

	UTIL_LogPrintf("%seuser4         : 0x%x\n", szIndent, (unsigned int)pEntity->v.euser4);
	if(!FNullEnt(pEntity->v.euser4))
		UTIL_DumpEntity(pEntity->v.euser4, iIndent);
}

// UTIL_IsInputNumber @ 0012c620 -- valid number: >=1 digit, at most one '.',
// optional single leading '-'.
bool UTIL_IsInputNumber(const char *pszInput)
{
	int digits = 0, dots = 0, minus = 0;
	for(const char *p = pszInput; *p; ++p)
	{
		char c = *p;
		if((unsigned char)(c - '0') > 9)
		{
			if(c == '.')
			{
				if(dots > 0) return false;
				++dots;
			}
			else
			{
				if(c != '-' || digits > 0 || dots > 0 || minus > 0) return false;
				++minus;
			}
		}
		else
			++digits;
	}
	return digits != 0;
}

// VecBModelOrigin @ 0012a224 -- brush-model centre = absmin + size/2.
Vector VecBModelOrigin(entvars_t *pevBModel)
{
	return pevBModel->absmin + pevBModel->size * 0.5;
}

Vector VecBModelOrigin(edict_t *pEdict)
{
	return pEdict->v.absmin + pEdict->v.size * 0.5;
}

// ClientPrint @ 00129dd8 -- 3-arg TextMsg to one client (NeoTF form).
void ClientPrint(edict_t *pEdict, int iDest, const char *pszMsg)
{
	if(!gmsgTextMsg)
		gmsgTextMsg = REG_USER_MSG("TextMsg", -1);
	MESSAGE_BEGIN(MSG_ONE, gmsgTextMsg, NULL, pEdict);
		WRITE_BYTE(iDest);
		WRITE_STRING(pszMsg);
	MESSAGE_END();
}

// UTIL_HudPrintAll @ 00116f8c -- ClientPrint to every connected client.
void UTIL_HudPrintAll(int iDest, const char *pszText, int iTeam, bool bUnused)
{
	if(iTeam <= 4 && (unsigned)(iDest - 1) <= 3)
	{
		for(int i = 1; i <= gpGlobals->maxClients; ++i)
		{
			edict_t *pClient = INDEXENT(i);
			if(pClient && pClient->v.netname)
				ClientPrint(pClient, iDest, pszText);
		}
	}
}

// UTIL_CeilingZ @ 0012dd68 -- trace straight up 4096u; ceiling hit Z or the cap.
float UTIL_CeilingZ(const Vector &vecStart)
{
	Vector vecEnd = vecStart;
	vecEnd.z += 4096.0;
	TraceResult tr;
	UTIL_TraceLine(vecStart, vecEnd, ignore_monsters, NULL, &tr);
	return (tr.flFraction != 1.0) ? tr.vecEndPos.z : vecEnd.z;
}

// UTIL_FindEntityByString2 @ 00129c60 -- FIND_ENTITY_BY_STRING, NULL if invalid.
edict_t *UTIL_FindEntityByString2(edict_t *pentStart, const char *pszField, const char *pszValue)
{
	edict_t *pFound = FIND_ENTITY_BY_STRING(pentStart, pszField, pszValue);
	if(!pFound || !(*g_engfuncs.pfnEntOffsetOfPEntity)(pFound))
		return NULL;
	return pFound;
}

// NeoTFGetEntityHealthPercent @ 0010e730 -- building health scaled to a percent.
float NeoTFGetEntityHealthPercent(float flHealth, int iMax)
{
	float v = (1000000.0 - flHealth) / (float)(-iMax) * -100.0;
	return 100.0 - v;
}

// UTIL_ParametricRocket2 @ 00128bac -- the edict_t* form (the entvars_t* one
// above is the SDK's). Sets up a parametric flight path: trace 8192u along
// vecAngles from vecStart, store start/end, and derive impacttime from the
// distance divided by the current speed.
void UTIL_ParametricRocket2(edict_t *pEntity, Vector vecStart, Vector vecAngles, edict_t *pIgnore)
{
	pEntity->v.startpos = vecStart;

	UTIL_MakeVectors(vecAngles);
	Vector vecEnd = pEntity->v.startpos + gpGlobals->v_forward * 8192.0;

	TraceResult tr;
	UTIL_TraceLine(pEntity->v.startpos, vecEnd, ignore_monsters, pIgnore, &tr);
	pEntity->v.endpos = tr.vecEndPos;

	float flSpeed  = pEntity->v.velocity.Length();
	float flTravel = 0.0;
	if(flSpeed > 0.0)
		flTravel = (pEntity->v.endpos - pEntity->v.startpos).Length() / flSpeed;

	pEntity->v.starttime  = gpGlobals->time;
	pEntity->v.impacttime = gpGlobals->time + flTravel;
}
