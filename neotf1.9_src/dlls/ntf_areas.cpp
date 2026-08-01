//=============================================================================
// ntf_areas.cpp - FoXBot .far area support (NeoTF 1.9.0)
//
// NeoTF 1.5.1 replaced the old .nli "beacon" location system with FoXBot's
// area files. The geometry routines below are FoXBot's own code, taken from
// foxbot/waypoint.cpp so that the float maths is exact -- GCC 2.95 x87 output
// does not decompile into anything worth trusting, and NeoTF imported these
// functions unmodified.
//
// NeoTF's own changes on top of FoXBot, read out of the 1.9.0 binary:
//   * UTIL_BuildFileName() grew a mode argument giving a 3-way search path
//     (NeoTF dir, then foxbot/tfc, then foxbot toplevel)   @ 000... see below
//   * AreaDefLoad() logs to the server console when called with no pEntity
//   * NeoTFGetAreaByTeam() picks one of the four per-team area names
//
// Verified against the shipped area files: 48 + numAreas*308 == filesize
// exactly for 2fort(96), rock2(96), well(100), dustbowl(34).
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

area_t areas[NTF_MAX_AREAS];
int num_areas;
float a_display_time[NTF_MAX_AREAS];

//-----------------------------------------------------------------------------
// Build a NeoTF/FoXBot relative file name.
//
// mode 0 -> "tfc/addons/NeoTF/"   (NeoTF's own addon directory)
// mode 1 -> "foxbot/tfc/"         (FoXBot installed under tfc)
// mode 2 -> "foxbot/"             (FoXBot at the mod toplevel)
//
// The mode 2 prefix is stored inline in the binary as the two dwords
// 0x62786F66 ("foxb") and 0x002F746F ("ot/"), which is where those constants
// in UTIL_BuildFileName come from.
//
// When both dir and file are non-empty the result is <prefix><dir>/<file>;
// when only dir is given the result is <prefix><dir>.
//-----------------------------------------------------------------------------
void UTIL_BuildFileName(char *dest, char *dir, char *file, int mode){
	dest[0] = '\0';

	if(mode == 0)
		strcpy(dest, "tfc/addons/NeoTF/");
	else if(mode == 1)
		strcpy(dest, "foxbot/tfc/");
	else
		strcpy(dest, "foxbot/");

	if(dir)
	{
		if(dir[0] && file && file[0])
		{
			strcat(dest, dir);
			strcat(dest, "/");
			strcat(dest, file);
		}
		else if(dir[0])
		{
			strcat(dest, dir);
		}
	}
}

//-----------------------------------------------------------------------------
// Is pEntity standing inside area i?
//
// FoXBot's code: reject unless all four corners are defined, take the XY
// bounding box (padded by one unit against float rounding), then run an
// even-odd crossing test against the four edges. Note this is a 2D test --
// height is resolved by AreaInsideClosest() below, not here.
//-----------------------------------------------------------------------------
bool AreaInside(const edict_t *pEntity, int i)
{
	bool inside = false;

	if((areas[i].flags & A_FL_1) == A_FL_1 && (areas[i].flags & A_FL_2) == A_FL_2 &&
	   (areas[i].flags & A_FL_3) == A_FL_3 && (areas[i].flags & A_FL_4) == A_FL_4)
	{
		float x = pEntity->v.origin.x;
		float y = pEntity->v.origin.y;

		float lx = areas[i].a.x;
		if(areas[i].b.x < lx) lx = areas[i].b.x;
		if(areas[i].c.x < lx) lx = areas[i].c.x;
		if(areas[i].d.x < lx) lx = areas[i].d.x;

		float ly = areas[i].a.y;
		if(areas[i].b.y < ly) ly = areas[i].b.y;
		if(areas[i].c.y < ly) ly = areas[i].c.y;
		if(areas[i].d.y < ly) ly = areas[i].d.y;

		float hx = areas[i].a.x;
		if(areas[i].b.x > hx) hx = areas[i].b.x;
		if(areas[i].c.x > hx) hx = areas[i].c.x;
		if(areas[i].d.x > hx) hx = areas[i].d.x;

		float hy = areas[i].a.y;
		if(areas[i].b.y > hy) hy = areas[i].b.y;
		if(areas[i].c.y > hy) hy = areas[i].c.y;
		if(areas[i].d.y > hy) hy = areas[i].d.y;

		// make sure there's no rounding errors
		lx = lx - 1;
		hx = hx + 1;
		ly = ly - 1;
		hy = hy + 1;

		// now the in-bounds check..
		if(x >= lx && x <= hx && y >= ly && y <= hy)
		{
			if((areas[i].a.y < y && areas[i].b.y >= y) || (areas[i].b.y < y && areas[i].a.y >= y))
			{
				if(areas[i].a.x + (y - areas[i].a.y) / (areas[i].b.y - areas[i].a.y) * (areas[i].b.x - areas[i].a.x) < x)
					inside = !inside;
			}
			if((areas[i].b.y < y && areas[i].c.y >= y) || (areas[i].c.y < y && areas[i].b.y >= y))
			{
				if(areas[i].b.x + (y - areas[i].b.y) / (areas[i].c.y - areas[i].b.y) * (areas[i].c.x - areas[i].b.x) < x)
					inside = !inside;
			}
			if((areas[i].c.y < y && areas[i].d.y >= y) || (areas[i].d.y < y && areas[i].c.y >= y))
			{
				if(areas[i].c.x + (y - areas[i].c.y) / (areas[i].d.y - areas[i].c.y) * (areas[i].d.x - areas[i].c.x) < x)
					inside = !inside;
			}
			if((areas[i].d.y < y && areas[i].a.y >= y) || (areas[i].a.y < y && areas[i].d.y >= y))
			{
				if(areas[i].d.x + (y - areas[i].d.y) / (areas[i].a.y - areas[i].d.y) * (areas[i].a.x - areas[i].d.x) < x)
					inside = !inside;
			}
		}
	}

	return inside;
}

//-----------------------------------------------------------------------------
// Of all areas containing pEntity in XY, return the one whose vertical mid
// point is nearest the player's origin. -1 if none. This is what disambiguates
// stacked areas (a spiral over water, etc).
//-----------------------------------------------------------------------------
int AreaInsideClosest(const edict_t *pEntity)
{
	int index = -1;
	float distance = 9999.0;

	for(int i = 0; i < num_areas; i++)
	{
		if(AreaInside(pEntity, i))
		{
			float lz = areas[i].a.z;
			if(areas[i].b.z < lz) lz = areas[i].b.z;
			if(areas[i].c.z < lz) lz = areas[i].c.z;
			if(areas[i].d.z < lz) lz = areas[i].d.z;

			float hz = areas[i].a.z;
			if(areas[i].b.z > hz) hz = areas[i].b.z;
			if(areas[i].c.z > hz) hz = areas[i].c.z;
			if(areas[i].d.z > hz) hz = areas[i].d.z;

			// mid point between hz and lz, measured from the player
			float a = (float)fabs((hz - lz) / 2 + lz - pEntity->v.origin.z);
			if(a < distance)
			{
				distance = a;
				index = i;
			}
		}
	}

	return index;
}

//-----------------------------------------------------------------------------
// Return team's name for area i, or "unknown location".
//
// The four names live at area+48/+112/+176/+240 for teams 1..4 respectively.
// An empty name also yields "unknown location".
//
// DEVIATION FROM 1.9.0: the shipped NeoTFGetAreaByTeam() builds the string in
// a stack local and returns a pointer to it, which is undefined behaviour that
// happens to work under GCC 2.95 because every caller copies the result
// immediately. A function-static buffer is used here instead -- same observable
// behaviour for all existing callers, without the UB.
//-----------------------------------------------------------------------------
char *NeoTFGetAreaByTeam(int team, int index)
{
	static char dest[128];

	if(team == 1)
		strncpy(dest, areas[index].namea, 63);
	else if(team == 2)
		strncpy(dest, areas[index].nameb, 63);
	else if(team == 3)
		strncpy(dest, areas[index].namec, 63);
	else if(team == 4)
		strncpy(dest, areas[index].named, 63);
	else
		strcpy(dest, "unknown location");

	dest[63] = '\0';

	if(dest[0] == '\0')
		strcpy(dest, "unknown location");

	return dest;
}

//-----------------------------------------------------------------------------
// Clear every area slot.
//-----------------------------------------------------------------------------
void AreaDefInit(void)
{
	num_areas = 0;

	for(int i = 0; i < NTF_MAX_AREAS; i++)
	{
		a_display_time[i] = 0.0;
		areas[i].flags = 0;
		areas[i].a = Vector(0, 0, 0);
		areas[i].b = Vector(0, 0, 0);
		areas[i].c = Vector(0, 0, 0);
		areas[i].d = Vector(0, 0, 0);
		areas[i].namea[0] = '\0';
		areas[i].nameb[0] = '\0';
		areas[i].namec[0] = '\0';
		areas[i].named[0] = '\0';
	}
}

//-----------------------------------------------------------------------------
// Load <map>.far, searching NeoTF's own areas dir first, then FoXBot's.
// pEntity may be NULL, in which case progress is logged to the server console
// instead of being printed to a client.
//-----------------------------------------------------------------------------
bool AreaDefLoad(edict_t *pEntity)
{
	char mapname[64];
	char filename[256];
	char msg[256];
	area_hdr_t header;
	FILE *bfp;

	strcpy(mapname, STRING(gpGlobals->mapname));
	strcat(mapname, ".far");

	// 1) tfc/addons/NeoTF/areas/
	UTIL_BuildFileName(filename, "areas", mapname, 0);
	bfp = fopen(filename, "rb");

	// 2) foxbot/tfc/areas/
	if(!bfp)
	{
		if(Features & FEAT_DEVMODE)
			UTIL_LogPrintf("[NEOTF] Didn't find area file under NeoTF, checking Foxbot...\n");

		UTIL_BuildFileName(filename, "areas", mapname, 1);
		bfp = fopen(filename, "rb");
	}

	// 3) foxbot/areas/
	if(!bfp)
	{
		UTIL_LogPrintf("[NEOTF] Didn't find area file under foxbot tfc, checking foxbot toplevel...");

		UTIL_BuildFileName(filename, "areas", mapname, 2);
		bfp = fopen(filename, "rb");
	}

	if(!bfp)
		return true;

	fread(&header, sizeof(header), 1, bfp);
	header.filetype[7] = 0;

	if(strcmp(header.filetype, "FoXBot") != 0)
	{
		if(pEntity)
		{
			sprintf(msg, "%s is not a FoXBot area file\n", filename);
			ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, msg);
		}
		fclose(bfp);
		return false;
	}

	if(header.area_file_version != AREA_VERSION)
	{
		if(pEntity)
			ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Incompatible FoXBot area file version!\nAreas not loaded!\n");
		else
			UTIL_LogPrintf("[NEOTF] Incompatible FoXBot area file version!\nAreas not loaded!\n");
		fclose(bfp);
		return false;
	}

	header.mapname[31] = 0;

	if(stricmp(header.mapname, STRING(gpGlobals->mapname)) != 0)
	{
		if(pEntity)
		{
			sprintf(msg, "%s FoXBot areas aren't for this map\n", filename);
			ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, msg);
		}
		fclose(bfp);
		return false;
	}

	AreaDefInit();

	if(pEntity)
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Loading FoXBot area file\n");
	else
		UTIL_LogPrintf("[NEOTF] Loading FoXBot area file %s\n", filename);

	for(int i = 0; i < header.number_of_areas && i < NTF_MAX_AREAS; i++)
	{
		fread(&areas[i], sizeof(areas[0]), 1, bfp);
		num_areas++;
	}

	fclose(bfp);
	return true;
}
