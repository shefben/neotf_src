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
// Signature note: the shipped symbol is AreaInside__FP7edict_si -- "P7edict_s",
// NOT "PC7edict_s". Both this and AreaInsideClosest take a NON-const edict_t *.
// ntf_admin.h:363 already had it right; neotf.h:552-553 still says const.
bool AreaInside(edict_t *pEntity, int i)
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
// AreaInsideClosest @ 0009b600 (320 bytes).
//
// Of all areas containing pEntity in XY, return the one whose vertical mid
// point is nearest the player's origin. -1 if none. This is what disambiguates
// stacked areas (a spiral over water, etc).
//
// Verified instruction by instruction against the listing:
//   0009b624  edi = areas+0x14 (b.z), 0009b64e edx = areas+8 (a.z),
//             0009b665 areas+0x20 (c.z), 0009b67b areas+0x2c (d.z);
//             loop stride 0x134 == 308 == sizeof(area_t)  @ 0009b718
//   0009b658  and ah,45h / jnz            -> a.z > b.z   (min accumulator)
//   0009b66d  and ah,45h / cmp ah,1       -> c.z < min
//   0009b681  and ah,45h / cmp ah,1       -> d.z < min
//   0009b694  and ah,45h / cmp ah,1       -> a.z < b.z   (max accumulator)
//   0009b6a8  and ah,45h / jnz            -> c.z > max
//   0009b6b7  and ah,45h / jnz            -> d.z > max
//   0009b6c6  fsub st(1),st = max-min, fmul flt_13822C (= 0.5f, read out of
//             the ELF at VA 13822c), faddp -> min + (max-min)*0.5
//   0009b6d5  fsub [edx+90h] -- edict+0x90 is pev+0x10, origin.z; this is the
//             independent confirmation that edict_t::v sits at 0x80
//   0009b703  and ah,45h / cmp ah,1       -> dist < best (STRICT)
//   flt_138228 (the initial best) is 9999.0f.
//
// FAITHFUL QUIRK: the binary does NOT compare floats here. At 0009b6db it
// reloads the x87 control word with |0x0C00 (round toward zero) and fistp's
// the vertical delta into an int, negates it if negative (0009b6f7..0009b6fb),
// then fild's it back (0009b700) before the compare. So the distance is
// TRUNCATED TO A WHOLE UNIT. That quantisation is observable: two stacked
// areas whose mid points are 3.2 and 3.9 units away both score 3, and the
// strict "<" at 0009b703 keeps the FIRST of them. The float version this file
// used to carry would have picked the second. Reproduced, not fixed.
//-----------------------------------------------------------------------------
int AreaInsideClosest(edict_t *pEntity)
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

			// mid point between hz and lz, measured from the player, then
			// truncated toward zero and made positive -- see the note above.
			int iDist = (int)(lz + (hz - lz) * 0.5f - pEntity->v.origin.z);
			if(iDist < 0)
				iDist = -iDist;

			float a = (float)iDist;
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
// AreaDefPointFindNearest @ 0009b740 (711 bytes).
//
// Find the area whose corner `iCorner` (1 = a, 2 = b, 4 = c, 8 = d -- the same
// A_FL_* bit numbering) is nearest to the player, within flRadius, and visible
// from the player's eye. -1 if none.
//
// Evidence:
//   0009b790  cmp dword [esi+130h],0 / jl  -- 0x130 == 304 == area_t::flags,
//             SIGNED >= 0. This gate can never fire for a well formed area
//             file (flags only ever holds A_FL_1..A_FL_4), so it is a no-op in
//             practice. FoxBot presumably meant a per-corner bit test. Kept as
//             written -- reproducing the dead test, not the intent.
//   0009b7a3/0009b800/... four independent `cmp [ebp+arg_8],N` blocks for
//             1 / 2 / 4 / 8; each one is a plain `if`, not an else-if, so an
//             iCorner of e.g. 3 would fall through both and keep the LAST hit.
//   0009b920  fucomp / and ah,45h / cmp ah,40h / jz skip  -> proceed when the
//             distance is != 9999.0, i.e. one of the four blocks ran
//   0009b930  and ah,45h / cmp ah,1 / jnz skip            -> dist < best
//   0009b940  and ah,45h / cmp ah,1 / jnz skip            -> dist < flRadius
//   0009b95d  start = origin (edict+0x88) + view_ofs (edict+0x1f4)
//   0009b98b  the trace entity is edict+0x288 == pev->pContainingEntity
//   0009b9c4  and ah,05h / jnz skip  (no cmp)             -> flFraction >= 1.0
//-----------------------------------------------------------------------------
int AreaDefPointFindNearest(edict_t *pEntity, float flRadius, int iCorner)
{
	if(num_areas <= 0)
		return -1;

	int   index = -1;
	float best  = 9999.0;

	for(int i = 0; i < num_areas; i++)
	{
		if(areas[i].flags < 0)          // 0009b790 -- see note above
			continue;

		float  distance = 9999.0;
		Vector corner(0, 0, 0);

		if(iCorner == 1)
		{
			corner   = areas[i].a;
			distance = (float)sqrt((areas[i].a.x - pEntity->v.origin.x) * (areas[i].a.x - pEntity->v.origin.x) +
			                       (areas[i].a.y - pEntity->v.origin.y) * (areas[i].a.y - pEntity->v.origin.y) +
			                       (areas[i].a.z - pEntity->v.origin.z) * (areas[i].a.z - pEntity->v.origin.z));
		}
		if(iCorner == 2)
		{
			corner   = areas[i].b;
			distance = (float)sqrt((areas[i].b.x - pEntity->v.origin.x) * (areas[i].b.x - pEntity->v.origin.x) +
			                       (areas[i].b.y - pEntity->v.origin.y) * (areas[i].b.y - pEntity->v.origin.y) +
			                       (areas[i].b.z - pEntity->v.origin.z) * (areas[i].b.z - pEntity->v.origin.z));
		}
		if(iCorner == 4)
		{
			corner   = areas[i].c;
			distance = (float)sqrt((areas[i].c.x - pEntity->v.origin.x) * (areas[i].c.x - pEntity->v.origin.x) +
			                       (areas[i].c.y - pEntity->v.origin.y) * (areas[i].c.y - pEntity->v.origin.y) +
			                       (areas[i].c.z - pEntity->v.origin.z) * (areas[i].c.z - pEntity->v.origin.z));
		}
		if(iCorner == 8)
		{
			corner   = areas[i].d;
			distance = (float)sqrt((areas[i].d.x - pEntity->v.origin.x) * (areas[i].d.x - pEntity->v.origin.x) +
			                       (areas[i].d.y - pEntity->v.origin.y) * (areas[i].d.y - pEntity->v.origin.y) +
			                       (areas[i].d.z - pEntity->v.origin.z) * (areas[i].d.z - pEntity->v.origin.z));
		}

		if(distance == 9999.0)
			continue;
		if(!(distance < best))
			continue;
		if(!(distance < flRadius))
			continue;

		TraceResult tr;
		UTIL_TraceLine(pEntity->v.origin + pEntity->v.view_ofs, corner,
		               ignore_monsters, pEntity->v.pContainingEntity, &tr);

		if(tr.flFraction >= 1.0)
		{
			best  = distance;
			index = i;
		}
	}

	return index;
}

//-----------------------------------------------------------------------------
// AreaDefPrintInfo @ 0009bf54 (740 bytes). The body of the "area" command.
//
// First: if the player is standing inside an area, print its index and all
// four per-team names. The four name reads are at 0009bfd7 / 0009c00b /
// 0009c03f / 0009c073 and use areas+0x30 / +0x70 / +0xb0 / +0xf0 -- i.e. the
// SAME base+offsets as NeoTFGetAreaByTeam, confirming namea..named.
//
// Then: if the player is within 50 units of a defined corner (and can see it),
// print the area index and which corner it is. The four probes are strictly
// nested else-branches in the binary -- corner 1 wins over 2 wins over 4 wins
// over 8 -- and each one RETURNS, so at most one corner line is ever printed.
//
// The binary calls the edict_t * flavour of ClientPrint with msg_dest 1
// (HUD_PRINTNOTIFY). This file already routes through the entvars_t * flavour
// that util.cpp actually defines; same message, same destination.
//
// FAITHFUL QUIRK: the first block uses snprintf(s, 0x3FC, ...) but the corner
// blocks use a bare sprintf() into the same 1024-byte buffer (0009c0a4 etc).
// Reproduced.
//-----------------------------------------------------------------------------
void AreaDefPrintInfo(edict_t *pEntity)
{
	char s[1024];
	int  i;

	i = AreaInsideClosest(pEntity);

	if(i != -1)
	{
		snprintf(s, 0x3FC, "Area %d of %d total\n", i, num_areas);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		snprintf(s, 0x3FC, "Name1 = %s\n", areas[i].namea);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		snprintf(s, 0x3FC, "Name2 = %s\n", areas[i].nameb);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		snprintf(s, 0x3FC, "Name3 = %s\n", areas[i].namec);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		snprintf(s, 0x3FC, "Name4 = %s\n", areas[i].named);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
	}

	i = AreaDefPointFindNearest(pEntity, 50.0, A_FL_1);
	if(i != -1)
	{
		sprintf(s, "Area %d of %d total\n", i, num_areas);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Area corner 1\n");
		return;
	}

	i = AreaDefPointFindNearest(pEntity, 50.0, A_FL_2);
	if(i != -1)
	{
		sprintf(s, "Area %d of %d total\n", i, num_areas);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Area corner 2\n");
		return;
	}

	i = AreaDefPointFindNearest(pEntity, 50.0, A_FL_3);
	if(i != -1)
	{
		sprintf(s, "Area %d of %d total\n", i, num_areas);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Area corner 3\n");
		return;
	}

	i = AreaDefPointFindNearest(pEntity, 50.0, A_FL_4);
	if(i != -1)
	{
		sprintf(s, "Area %d of %d total\n", i, num_areas);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, s);
		ClientPrint(&pEntity->v, HUD_PRINTNOTIFY, "Area corner 4\n");
	}
}

//-----------------------------------------------------------------------------
// NeoTFGetAreaByTeam @ 0009c238 (265 bytes).
//
// Return team's name for area i, or "unknown location".
//
// LAYOUT, SETTLED FROM THE BINARY -- there is NO record overrun here. The four
// lea's that build the source pointer are:
//     0009c27e  lea eax, (areas+30h)[eax*4]   team 1
//     0009c295  lea eax, (areas+70h)[eax*4]   team 2
//     0009c2ae  lea eax, (areas+0B0h)[eax*4]  team 3
//     0009c2c5  lea eax, (areas+0F0h)[eax*4]  team 4
// with eax already holding index*77 (the 8d04d2 / 8d0442 / 8d0482 chain), so
// the scale-4 lea makes it index*308. The four displacements are 48 / 112 /
// 176 / 240, exactly namea / nameb / namec / named of a 308-byte record; the
// last one ends at 240+64 = 304, which is where area_t::flags starts. Any
// reading in which "the base is areas+112" would put team 4 at +304 is simply
// the wrong base -- IDA's byte_16FA70 IS areas+0x30, not areas+0x70.
//
// An empty name also yields "unknown location": the binary open-codes strlen
// over the destination (0009c2f6..0009c31b) and compares the end pointer with
// the start (0009c31c), which is just dest[0] == '\0'.
//
// TWO DEVIATIONS, both deliberate:
//  1. The shipped function builds the string in a 128-byte stack local at
//     ebp-0x80 and returns it (mov eax,edx at 0009c338). That is undefined
//     behaviour with no behaviour to be faithful to -- it only works under GCC
//     2.95 because every caller copies immediately. A function-static buffer
//     is used instead.
//  2. strncpy() with n = 0x3F does not terminate, and the binary never writes
//     a terminator either -- a 63+ character area name would run into whatever
//     the stack happened to hold. The explicit dest[63] = '\0' below closes
//     that, again because the original has no defined behaviour to copy.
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

	// The binary logs this rather than failing silently, and it formats the
	// bare "<map>.far" name, NOT the full path that the three probes built.
	if(!bfp)
	{
		UTIL_LogPrintf("[NEOTF] Area file %s not found -- locations will be flagged 'unknown'\n", mapname);
		return true;
	}

	fread(&header, sizeof(header), 1, bfp);
	header.filetype[7] = 0;

	// Both of the "bad file" arms below share one shape in the binary: sprintf
	// into the scratch buffer, then UTIL_LogPrintf(s) when there is no calling
	// player and ClientPrint otherwise. The port only had the player arm, so a
	// server-console caller got no diagnostic at all.
	if(strcmp(header.filetype, "FoXBot") != 0)
	{
		sprintf(msg, "%s is not a FoXBot area file!\n", filename);
		if(pEntity)
			ClientPrint(pEntity, HUD_PRINTNOTIFY, msg);
		else
			UTIL_LogPrintf(msg);
		fclose(bfp);
		return false;
	}

	if(header.area_file_version != AREA_VERSION)
	{
		if(pEntity)
			ClientPrint(pEntity, HUD_PRINTNOTIFY, "Incompatible FoXBot area file version!\nAreas not loaded!\n");
		else
			UTIL_LogPrintf("[NEOTF] Incompatible FoXBot area file version!\nAreas not loaded!\n");
		fclose(bfp);
		return false;
	}

	header.mapname[31] = 0;

	// strcmp, not stricmp: the binary's compare at the mapname test is the
	// case-SENSITIVE one, so an area file whose stored map name differs only
	// in case is rejected. Reproduced as shipped.
	if(strcmp(header.mapname, STRING(gpGlobals->mapname)) != 0)
	{
		sprintf(msg, "%s FoXBot areas are not for this map!\n", filename);
		if(pEntity)
			ClientPrint(pEntity, HUD_PRINTNOTIFY, msg);
		else
			UTIL_LogPrintf(msg);
		fclose(bfp);
		return false;
	}

	AreaDefInit();

	if(pEntity)
		ClientPrint(pEntity, HUD_PRINTNOTIFY, "Loading FoXBot area file\n");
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
