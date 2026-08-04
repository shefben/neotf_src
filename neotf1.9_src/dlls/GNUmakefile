#
# NeoTF 1.9 makefile for Linux
#
# Grown from the HPB_bot makefile (created 12/16/2000 botman), which is what
# NeoTF 1.1 still shipped. Updated for the 1.9 port: the object list here was
# still the 1.1 seven-file one and did not build most of the tree.
#
# The shipped binary is NeoTF_i486.so -- note i486, built by GCC 2.95.
#

# the following specifies the path to your MOD...
MOD_DIR = /usr/hlds_l/tfc

CPP = gcc

BASEFLAGS = -Dstricmp=strcasecmp -Dstrcmpi=strcasecmp

CPPFLAGS = ${BASEFLAGS} -m486 -O2 -w -I../engine -I../common -I../pm_shared -traditional

# ../metamod is deliberately NOT in CPPFLAGS.
#
# dlls/util.h and metamod/sdk_util.h both define ENT / OFFSET / FStrEq as
# inline functions, so any translation unit that reaches both gets a
# duplicate-definition storm. meta_api.cpp is the only TU that needs the
# Metamod headers -- verified by compiling all fifteen without them -- so it
# gets its own rule below and nothing else sees them.
METAFLAGS = ${CPPFLAGS} -I. -I../metamod

OBJ =	neotf.o dll.o engine.o h_export.o linkfunc.o util.o meta_api.o \
	ntf_admin.o ntf_anim.o ntf_areas.o ntf_monsters.o ntf_multigun.o \
	ntf_specials.o ntf_svcmd.o ntf_trails.o

NeoTF_i486.so: ${OBJ}
	${CPP} -fPIC -shared -o $@ ${OBJ} -ldl
	cp -f NeoTF_i486.so ${MOD_DIR}/dlls

clean:
	-rm -f *.o
	-rm -f *.so

meta_api.o:	meta_api.cpp
	${CPP} ${METAFLAGS} -c $< -o $@

%.o:	%.cpp
	${CPP} ${CPPFLAGS} -c $< -o $@

%.o:	%.c
	${CPP} ${CPPFLAGS} -c $< -o $@

#
# Notes
# -----
# * waypoint.o was in the 1.1 object list but there is no waypoint.cpp in this
#   tree -- the area code that needed it lives in ntf_areas.cpp. Dropped.
#
# * The Windows-side syntax check is scratchpad/build.bat, which applies the
#   same per-file include split. Keep the two in agreement.
#
