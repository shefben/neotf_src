
#define SF_FADE_IN				0x0001		// Fade in, not out
#define SF_FADE_MODULATE		0x0002		// Modulate, don't blend
#define SF_FADE_ONLYONE			0x0004


// Various constants

// NeoTF 1.9.0 raised the per-entity table size from 1024 to 4096. Confirmed
// independently for every per-entity array: each array's .bss size divides
// exactly by 4096 at the stride Hex-Rays inferred from its indexing code
// (EntTimes 786432/192, EntInfo 376832/92, EntInfo2 344064/84, EntChar
// 2236416/546, EntBool 77824/19, Anim 196608/48, CurrAmmo 655360/160,
// LinkList 524288/128, SpyInfo 49152/12).
#define NTF_MAX_ENTS 4096

// 1.9 dropped the .nli "beacon" location system entirely in favour of FoxBot
// .far area files; beacon_t / Beacon[] / BeaconCount have no symbols in the
// 1.9 binary. See area_t below.
#define NTF_MAX_AREAS 1024

// ---------------------------------------------------------------------------
// Feature bitfields.
//
// 1.9 needs more than 32 bits, so there are two words. Every value below was
// read out of NeoTFSetFeatures() and NeoTFSetFeaturesAtMapChange() -- Hex-Rays
// renders the sets as LOBYTE/BYTE1/BYTE2/HIBYTE partial-word ORs, which have
// been folded back to full 32-bit masks here.
//
// NOTE the reshuffle vs 1.1: bit 0 was SPYCHAT and is now FLARE; SPYCHAT moved
// to bit 11 (1.1's FLAMEGUN). Bits 0-15 are otherwise 1.1's layout, and
// everything from bit 16 up was reassigned. Do not assume a 1.1 FEAT_ constant
// still means the same thing.
//
// The MG-upgrade features (flamegun, teslacoil, grenlaunch, rocklaunch,
// lrlaunch, crowbarmg, displacer, biocannon) and hlmp3 / loadconfig / voxtime /
// bouncepad have NO bit in either word -- 1.9 reads those cvars directly at the
// point of use rather than caching them here.
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// precached_models[] / precached_sounds[] slots.
// Slots 0..26 and 0..45 are the exact fill order of 1.9's NeoTFPrecacheModels()
// @00089df8 and NeoTFPrecacheSounds() @0008a0a4 (.bss 006c5800 / 006c5c00).
// Conditional slots are only filled when their feature bit is set; reading one
// while the feature is off yields 0, exactly as in the binary.
// ---------------------------------------------------------------------------
#define PMDL_LASERBEAM       0  // sprites/laserbeam.spr
#define PMDL_WHGUN           1  // models/w_hgun.mdl
#define PMDL_MEDDISP         2  // models/neotf/med-disp.mdl      (FEAT_CUSTOMMODELS)
#define PMDL_LGTNING         3  // sprites/lgtning.spr
#define PMDL_TESLA           4  // models/neotf/neo_tesla.mdl     (FEAT_CUSTOMMODELS)
#define PMDL_ROCKLAUNCH      5  // models/neotf/neo_rocklaunch.mdl(FEAT_CUSTOMMODELS)
#define PMDL_SENTRY          6  // models/sentry.mdl
#define PMDL_WCROWBAR        7  // models/w_crowbar.mdl
#define PMDL_GWAVE1          8  // sprites/gwave1.spr
#define PMDL_APACHE          9  // models/neotf/neo_apache.mdl
#define PMDL_OSPREY         10  // models/neotf/neo_osprey.mdl
#define PMDL_LANDMINE       11  // models/neotf/neo_landmine.mdl
#define PMDL_CAGE           12  // models/neotf/neo_cage.mdl
#define PMDL_GARG           13  // models/garg.mdl
#define PMDL_BLAST          14  // sprites/blast.spr
#define PMDL_XSPARK4        15  // sprites/xspark4.spr
#define PMDL_FLARE6         16  // sprites/flare6.spr
#define PMDL_XENOBEAM       17  // sprites/xenobeam.spr
#define PMDL_EXIT1          18  // sprites/exit1.spr
#define PMDL_HOVERBOARD     19  // models/neotf/neo_hoverboard.mdl
#define PMDL_WSQUEAK        20  // models/w_squeak.mdl
#define PMDL_DISCHARD       21  // models/neotf/disc_hard.mdl
#define PMDL_GASBAG         22  // models/gasbag.mdl
#define PMDL_VTRIPMINE      23  // models/v_tripmine.mdl
#define PMDL_TENTACLE2      24  // models/tentacle2.mdl           (FEAT2_TENTACLE)
#define PMDL_BARNACLE       25  // models/barnacle.mdl            (FEAT2_BARNACLE)
#define PMDL_TREE           26  // models/tree.mdl                (FEAT2_XENTREE)
// Port-side extension slots: 1.9 precaches these somewhere other than
// NeoTFPrecacheModels(), but ported tree code still needs a valid index/precache.
#define PMDL_BUBBLE         27  // sprites/bubble.spr  (TE_BUBBLES, aquajet)
#define PMDL_PMEDKIT        28  // models/p_medkit.mdl (medic dispenser add-on)
#define PMDL_FTHROW         29  // sprites/fthrow.spr  (flamegun flame)

#define PSND_BELL1           0  // buttons/bell1.wav
#define PSND_BEAMSTART15     1  // debris/beamstart15.wav
#define PSND_DOORMOVE2       2  // doors/doormove2.wav
#define PSND_ELECTRO5        3  // weapons/electro5.wav
#define PSND_BUILDING        4  // weapons/building.wav
#define PSND_PARTICLESUCK1   5  // ambience/particle_suck1.wav
#define PSND_BEAMSTART9      6  // debris/beamstart9.wav
#define PSND_BEAMSTART10     7  // debris/beamstart10.wav
#define PSND_BEAMSTART11     8  // debris/beamstart11.wav
#define PSND_MORTAR          9  // weapons/mortar.wav
#define PSND_MINEDEPLOY     10  // weapons/mine_deploy.wav
#define PSND_BEAMSTART2     11  // debris/beamstart2.wav
#define PSND_AGFIRE1        12  // agrunt/ag_fire1.wav
#define PSND_GARATTACK1     13  // garg/gar_attack1.wav
#define PSND_APROTOR4       14  // apache/ap_rotor4.wav
#define PSND_ALIENDOOR3     15  // doors/aliendoor3.wav
#define PSND_HEARTBEAT1     16  // player/heartbeat1.wav
#define PSND_BREATHE2       17  // player/breathe2.wav
#define PSND_BLEEEAT        18  // neotf/bleeeat.wav   (FEAT2_LLAMASOUNDS)
#define PSND_OOORGLE        19  // neotf/ooorgle.wav   (FEAT2_LLAMASOUNDS)
#define PSND_BRAWWRR        20  // neotf/brawwrr.wav   (FEAT2_LLAMASOUNDS)
#define PSND_SCREAM7        21  // scientist/scream7.wav
#define PSND_TUPING         22  // turret/tu_ping.wav
#define PSND_SQKDEPLOY1     23  // squeek/sqk_deploy1.wav
#define PSND_SQKHUNT2       24  // squeek/sqk_hunt2.wav
#define PSND_SQKDIE1        25  // squeek/sqk_die1.wav
#define PSND_AIRTANK1       26  // items/airtank1.wav
// 27..38 only when the map's wad list is NOT tfc.wad (see NeoTFPrecacheSounds)
#define PSND_ITEMBK2        27  // items/itembk2.wav
#define PSND_DAMAGE2        28  // items/damage2.wav
#define PSND_PROTECT        29  // items/protect.wav
#define PSND_PROTECT2       30  // items/protect2.wav
#define PSND_PROTECT3       31  // items/protect3.wav
#define PSND_HEVLOGON       32  // fvox/hev_logon.wav
#define PSND_HEVSHUTDOWN    33  // fvox/hev_shutdown.wav
#define PSND_INV1           34  // items/inv1.wav
#define PSND_INV2           35  // items/inv2.wav
#define PSND_INV3           36  // items/inv3.wav
#define PSND_DAMAGE         37  // items/damage.wav
#define PSND_DAMAGE3        38  // items/damage3.wav
#define PSND_TESING1        39  // tentacle/te_sing1.wav (FEAT2_TENTACLE)
#define PSND_TESING2        40  // tentacle/te_sing2.wav (FEAT2_TENTACLE)
#define PSND_CLAWSTRIKE1    41  // zombie/claw_strike1.wav (FEAT2_XENTREE)
#define PSND_CLAWSTRIKE2    42  // zombie/claw_strike2.wav (FEAT2_XENTREE)
#define PSND_CLAWSTRIKE3    43  // zombie/claw_strike3.wav (FEAT2_XENTREE)
#define PSND_CLAWMISS1      44  // zombie/claw_miss1.wav   (FEAT2_XENTREE)
#define PSND_CLAWMISS2      45  // zombie/claw_miss2.wav   (FEAT2_XENTREE)

#define FEAT_NONE 0

// Set every frame by NeoTFSetFeatures()
#define FEAT_FLARE          0x00000001
#define FEAT_RADAR          0x00000002
#define FEAT_GLYPHS         0x00000004  // map change only
#define FEAT_FLASHGREN      0x00000008
#define FEAT_NOPLAYERSCORES 0x00000010
#define FEAT_SGCAMERA       0x00000020
#define FEAT_LASERROCKET    0x00000040
#define FEAT_AQUASPY        0x00000080
#define FEAT_ANTIMISSILE    0x00000100
#define FEAT_DEVMODE        0x00000200
#define FEAT_MULTIGUN       0x00000400
#define FEAT_SPYCHAT        0x00000800
#define FEAT_LOCATION       0x00001000
#define FEAT_MEDDISP        0x00002000
#define FEAT_TELEDISK       0x00004000
#define FEAT_AIRSTRIKE      0x00008000
#define FEAT_FREEZETHROWER  0x00010000
#define FEAT_STATUSBAR      0x00020000
#define FEAT_SHADOWRING     0x00040000
#define FEAT_EXCLUSIVE      0x00080000  // master gate -- NOT a single feature.
                                        // ntf_cvars.cfg: '"exclusive" features -
                                        // many things are tied to this, just leave
                                        // this on, mmkay?'. NeoTFRoundOverRestore
                                        // gating the soldier remote counter on it is
                                        // intentional, not a mislabelled bit.
#define FEAT_CUSTOMMODELS   0x00100000  // map change only
#define FEAT_SHARE_SPY      0x00200000
#define FEAT_SHARE_HWGUY    0x00400000
#define FEAT_FUNKYTRAILS    0x00800000
#define FEAT_LANDMINE       0x01000000
#define FEAT_ANTIGREN       0x02000000
#define FEAT_DISABLED       0x04000000  // map change only, from "ntf_disabled"
#define FEAT_UNDISGUISE     0x08000000
#define FEAT_SENSORMINES    0x10000000
#define FEAT_JETPACK        0x20000000
//                          0x40000000    unassigned in 1.9.0
#define FEAT_ADMIN          0x80000000

// Second word.
//                          0x00000001    unassigned in 1.9.0
#define FEAT2_SAMLAUNCHER   0x00000002
#define FEAT2_HOVERBOARD    0x00000004
#define FEAT2_MORTAR        0x00000008
#define FEAT2_TRIPMINE      0x00000010
#define FEAT2_LLAMASOUNDS   0x00000020  // map change only
#define FEAT2_TOGGLEMENU    0x00000040  // map change only
#define FEAT2_ADMINTOOLS    0x00000080
#define FEAT2_HUDTARGET     0x00000100
#define FEAT2_SNARKS        0x00000200
#define FEAT2_SABERDISC     0x00000400
#define FEAT2_BEAMLADDER    0x00000800
#define FEAT2_AIRPOD        0x00001000
#define FEAT2_DEVTEST       0x00002000  // map change only
#define FEAT2_POWERUP       0x00004000
#define FEAT2_TENTACLE      0x00008000  // map change only
#define FEAT2_BARNACLE      0x00010000  // map change only
#define FEAT2_MAPPOWERUP    0x00020000
#define FEAT2_MAPWEAPON     0x00040000
#define FEAT2_XENTREE       0x00080000  // map change only

#define CLASS_SCOUT 1
#define CLASS_SNIPER 2
#define CLASS_SOLDIER 3
#define CLASS_DEMOMAN 4
#define CLASS_MEDIC 5
#define CLASS_HWGUY 6
#define CLASS_PYRO 7
#define CLASS_SPY 8
#define CLASS_ENGINEER 9
#define CLASS_CIVILIAN 11

#define RADAR_RANGE 1024
#define RADAR_INTERVAL 2

#define SPYCHAT_MAX_RANGE 8192

#define MAX_GLYPHS 64
#define GLYPH_TIME (2 * 10)
#define GLYPH_INTERVAL 2

#define FLASHGREN_RANGE 512
#define FLASHGREN_AMMO 2

#define LASERROCKET_INTERVAL 4
#define LASERROCKET_AMMO 1000
#define LASERROCKET_CLASS1 CLASS_SOLDIER
#define LASERROCKET_CLASS2 CLASS_DEMOMAN
#define LASERROCKET_DAMAGE 250

#define AQUAJET_SPEED 1024

#define ANTIMISSILE_RANGE 1024
#define ANTIMISSILE_HEALTH 50
#define ANTIMISSILE_BUILDUSES 1
#define ANTIMISSILE_REQUIREDARMOR 25

#define MULTIGUN_REQUIREDARMOR 50
#define MULTIGUN_HEALTH 400

#define MEDDISP_RANGE 256
#define MEDDISP_INTERVAL 1
#define MEDDISP_HEAL 5

#define FLAMEGUN_RANGE 512
#define FLAMEGUN_INTERVAL 0.2

#define TESLACOIL_RANGE 768
#define TESLACOIL_CHARGETIME 1
#define TESLACOIL_INTERVAL 4

// NOTE(1.9 port): AIRSTRIKE_INTERVAL is dead in 1.9 -- NeoTFCallAirStrike()
// now reads the "ntf_airstrike_interval" cvar clamped to [1, 3600] instead of
// this constant. Kept only so 1.1 diffs stay readable.
#define AIRSTRIKE_INTERVAL 180
#define AIRSTRIKE_CALLDELAY 5
#define AIRSTRIKE_STRIKEDELAY 0.3
#define AIRSTRIKE_STRIKES 10		// 1.1 fired 20; the 1.9 binary compares iuser1 against 10
#define AIRSTRIKE_DAMAGE 200
#define AIRSTRIKE_TARGET_SPREAD 128 // will be this much in each direction from centre
#define AIRSTRIKE_ORIGIN_SPREAD 128
#define AIRSTRIKE_MISSILE_VELOCITY 1024

#define GRENLAUNCH_INTERVAL 0.5
#define GRENLAUNCH_RANGE 1536
#define GRENLAUNCH_DAMAGE 100
#define GRENLAUNCH_PREDICT 0.5 // Seconds of velocity to predict on target

#define ROCKLAUNCH_INTERVAL 2
#define ROCKLAUNCH_BURST_INTERVAL 0.1
#define ROCKLAUNCH_BURST_COUNT 3
#define ROCKLAUNCH_RANGE 2048
#define ROCKLAUNCH_VELOCITY 1024
#define ROCKLAUNCH_DAMAGE 100
#define ROCKLAUNCH_PREDICT 0.5

#define LRLAUNCH_INTERVAL 3
#define LRLAUNCH_RANGE 4096
#define LRLAUNCH_DAMAGE 250

// ---------------------------------------------------------------------------
// 1.9 per-entity state. Layouts recovered from the binary; "(R)" fields are
// read from a sole-owner function, "(I)" are inferred from init order.
// Strides are authoritative: 192 / 92 / 84 / 19 / 12 bytes.
// Some 1.1 fields have no 1.9 equivalent. They are re-homed onto slots that the
// binary writes in its init/reset paths but never reads, verified against a
// per-offset xref of all 1315 decompiled functions. All strides now match the
// binary exactly: 192 / 92 / 84 / 19 / 12.
// ---------------------------------------------------------------------------
typedef struct enttimes_s
{
    float LastRadar;            //   0 (R) NeoTFRadar, NTF_MedicHealScanner
    float LastGlyph;            //   4 (R) NeoTFGlyph
    float LastSayEnemy;         //   8 (I) 1.1 name; 1.9 only ever inits it
    float LastAquaJet;          //  12 (I) 1.1 name; 1.9 only ever inits it
    float LastLaserRocket;      //  16 (R) NeoTFLaserRocket
    float LastMultigun;         //  20 (I) NeoTFMultigunBuild / NeoTFMultigunThink
    float LastPainSound;        //  24 (R) UTIL_EmitPlayerPainSound
    float SpawnTime;            //  28 1.1 field re-homed here. 1.9 reassigned
                                //         1.1's slot 20 to LastMultigun. Slot 28
                                //         is written by the four init/reset paths
                                //         (ClientPutInServer, ClientDisConnect,
                                //         DispatchSpawn, PlayerPreThink) and read
                                //         by NOTHING in 1.9, so it is free.
    float DieTime;              //  32 as SpawnTime: reset-only in 1.9, no reader.
    float FlashDetonateTime;    //  36 (R) indexed by the GRENADE entity, not the
                                //         player. NeoTFFlashGren @ 00105178 stores
                                //         EntInfo[player].FlashGrenPrimed + delay
                                //         here (fstp [edx+0x24], edx = 192*index)
                                //         and NeoTFFlashThink reads it back. This
                                //         is 1.1's EntTimes.EventTime role.
    float LastMedDisp;          //  40 (R) NeoTFMedDispThink
    float EventTime;            //  44 1.1 field re-homed here: reset-only in 1.9,
                                //         no reader. Do NOT use it for the
                                //         flashgren deadline -- that is slot 36
                                //         above. Kept only for the 1.1 respawn
                                //         reset path.
    float unk_48;               //  48
    float unk_52;               //  52
    float LastStatusBar;        //  56 (R) NeoTFUpdateStatusBar
    float unk_60;               //  60
    float LadderTouch1;         //  64 (R) NeoTFLadderTouch  (3 consecutive
    float LadderTouch2;         //  68 (R) NeoTFLadderTouch   slots, all three
    float LadderTouch3;         //  72 (R) NeoTFLadderTouch   only used there)
    float NextHudMessage;       //  76 (I) generic HUD-message spam gate
    float NextTalk;             //  80 (R) NeoTFNoSpamTalkEntity
    float unk_84;               //  84
    float LastLlamaSound;       //  88 (R) NTF_Llamasound
    float unk_92;               //  92
    float unk_96;               //  96
    float unk_100;              // 100
    float LastMP3;              // 104 (R) NTF_MP3Playlist
    float StatusBarA;           // 108 (R) NeoTFUpdateStatusBar
    float StatusBarB;           // 112 (R) NeoTFUpdateStatusBar
    float FreezeA;              // 116 (R) NeoTFFreezeThrower
    float FreezeB;              // 120 (R) NeoTFFreezeThrower
    float unk_124;              // 124
    float unk_128;              // 128
    float NextHeal;             // 132 (R) NeoTFAntiGrenHealThink, NeoTFFreezeThrower
    float AntiGrenShield;       // 136 (R) NeoTFAntiGrenShield / ...ShieldThink
    float NextLandMine;         // 140 (R) NeoTFLandMineDeploy / ...Think,
                                //         NTF_StickyLandMineDeploy, tripmines
    float NextSensorMine;       // 144 (R) NeoTFSensorMineDeploy / ...Think
    float NextBuild;            // 148 (R) shared build cooldown -- every single
                                //         *Deploy in the mod stamps this one
    float LlamaTime;            // 152 (R) NeoTFIsHunted, NeoTFLlamaPort, cage
    float NextFreeze;           // 156 (R) NeoTFFreezeThrower / ...Think
    float ShadowRingEnd;        // 160 (R) NeoTFShadowRing / ...Think
    float NextBouncePad;        // 164 (R) NeoTFBouncePadDeploy / ...Think
    float InfectionEnd;         // 168 (R) NeoTFBioCannonInfect / ...Think
    float SnarkA;               // 172 (R) NeoTFSnarkDeploy / Bite / HuntThink
    float SnarkB;               // 176 (R) NeoTFSnarkDeploy / HuntThink
    float unk_180;              // 180
    float InfectImmune;         // 184 (I) NeoTFBioCannonInfect gate, cleared to
                                //         0 on infect, also NeoTFMedicHeal
    float NextMGBox;            // 188 (R) NeoTFUpdateStatusBar -- engineer
                                //         multigun bounding-box refresh gate
                                //         (+5s when a box was drawn, else +3s)
} enttimes_t;                // 192 bytes

// ---------------------------------------------------------------------------
// EntInfo[] -- 23 ints. The four 1.1 "Used" counters survive but have moved to
// +20..+32; NeoTFRoundOverRestore @ 0010eb84 is what nails most of the rest,
// because it resets exactly one counter per (playerclass, feature-bit) pair.
// ---------------------------------------------------------------------------
typedef struct entinfo_s
{
    // 1.9: byte 0 of this int is the "respawn reset already done" flag, set by
    // NeoTFPlayerPostThink and cleared by DispatchSpawn / ClientPutInServer /
    // ClientDisConnect / PlayerPreThink. It is NOT the sentrygun-cam flag --
    // NeoTFSGCamera only ever touches +4 (SelectedSG) and +8 (SGCamFlags).
    // (1.1 called this slot SGCamOn; that role moved to SGCamFlags at +8.)
    int  DoneRespawnReset;      //   0 (R) NeoTFPlayerPostThink / ...PreThink
    int  SelectedSG;            //   4 (R) NeoTFGetNextSG / NeoTFSGCamera
    int  SGCamFlags;            //   8 (I) NeoTFSGCamera / NeoTFPlayerView;
                                //         two bytes zeroed at +8 and +9
    int  AquaJetOn;             //  12 1.1 field. Slot 12 has NO xref anywhere in
                                //         1.9 -- genuinely unused, so it is free.
    int  MGFlags;               //  16 (I) NeoTFKillMG / NeoTFUpgradeMG;
                                //         two bytes zeroed at +16 and +17
    int  UsedFlashGren;         //  20 (R) NeoTFFlashGren   (FEAT_FLASHGREN)
    int  UsedLaserRocket;       //  24 (R) NeoTFLaserRocket
    int  UsedAntiMissile;       //  28 (R) NeoTFAntiMissile (FEAT_ANTIMISSILE)
    int  UsedMultigun;          //  32 (R) NeoTFMultigunBuild (FEAT_MULTIGUN)
    int  UsedRemotes;           //  36 (R) NeoTFRemoteDeploy
    int  RemoteAmmo;            //  40 (R) NeoTFDisplayRemoteAmmo
    int  UsedLandMines;         //  44 (R) NeoTFLandMineDeploy (FEAT_LANDMINE)
    int  UsedCages;             //  48 (R) NeoTFLLamaCageBuild
    int  UsedAntiGren;          //  52 (R) NeoTFAntiGrenShield (FEAT_ANTIGREN)
    int  UsedSensorMines;       //  56 (R) NeoTFSensorMineDeploy (FEAT_SENSORMINES)
    int  JetpackOn;             //  60 (R) NeoTFJetpack / NeoTFJetpackThink
    int  UsedTeleDisks;         //  64 (R) NTF_UpdateTeleAmmo "Disks"
    int  UsedTeleCharges;       //  68 (R) NTF_UpdateTeleAmmo "Jumps left"
    int  UsedFreezeThrower;     //  72 (R) NeoTFFreezeThrower (FEAT_FREEZETHROWER)
    int  SavedMaxspeed;         //  76 (R) the victim's maxspeed, stashed while
                                //         frozen. NeoTFFreezeThrowerThink @ 0009a1a8
                                //         passes it straight into
                                //         NeoTFMaxspeedRestore(pev->euser2, this)
                                //         at +0x282 and +0x90c (mov [EntInfo+0x4c],
                                //         so an int, not a float).
    int  MortarMarker;          //  80 (R) NeoTFMarkerDeploy / NeoTFMortarMarkerThink
    int  UsedMortar;            //  84 (R) NeoTFMortarBuild (FEAT2_MORTAR)
    float FlashGrenPrimed;      //  88 (R) the PLAYER's prime timestamp -- a float
                                //         living in an int-sized slot. NeoTFFlashGren
                                //         @ 00105178 does fld [EntInfo+0x58] to test
                                //         it, folds it into the grenade's
                                //         EntTimes.FlashDetonateTime on throw, then
                                //         zeroes it. This is 1.1's
                                //         EntInfo[].Primed.FlashGren.

} entinfo_t;                 // 92 bytes

// ---------------------------------------------------------------------------
// EntInfo2[] -- 21 ints. Everything 1.9 added after EntInfo filled up.
// ---------------------------------------------------------------------------
typedef struct entinfo2_s
{
    int  Gagged;                //   0 (R) NeoTF_AdminCommands  (== EI2_GAGGED)
    int  Llama;                 //   4 (R) NTF_Llamasound       (== EI2_LLAMA)
    int  CurWeapon;             //   8 (R) NTF_MedicHealScanner tests == 3
    int  unk_12;                //  12 (I) NeoTFUpdateStatusBar
    int  SnarkCount;            //  16 (R) NeoTFSnarkDeploy / ...HuntThink
    int  HideWeapon;            //  20 (R) NTF_ClipBrushThink tests bit 0, writes 2
                                //        -- "weapons hidden because the player is
                                //        driving"
    int  UsedShadowRing;        //  24 (R) NeoTFShadowRing (FEAT_SHADOWRING)
    int  UsedBouncePad;         //  28 (R) NeoTFBouncePadDeploy
    int  SamLevel;              //  32 (I) NeoTFUpgradeSAM / NTF_DeployHWPowerUp
    int  UsedSAM;               //  36 (R) NeoTFDeploySAMLauncher (FEAT2_SAMLAUNCHER)
    int  UsedSnarks;            //  40 (R) NeoTFSnarkDeploy (FEAT2_SNARKS)
    int  UsedSaberDisc;         //  44 (R) NeoTFSaberDiscDeploy (FEAT2_SABERDISC)
    int  UsedLadder;            //  48 (R) NeoTFLadderDeploy (FEAT2_BEAMLADDER)
    int  AnimTest;              //  52 (R) NTF_AnimTestDeploy / ...Think
    int  UsedTripmines;         //  56 (R) NeoTFTripmineSpawn (FEAT2_TRIPMINE)
    int  TransBeacon;           //  60 (R) NTF_TransBeaconThink
    int  UsedPowerUp;           //  64 (R) NTF_DeployHWPowerUp (FEAT2_POWERUP),
                                //         shared with NTF_PyroGascan*
    int  unk_68;                //  68
    int  ForceTouchMG;          //  72 (R) NTF_ForceTouchMG
    int  UsedFlare;             //  76 (R) NTF_FlareDeploy
    int  ClassLock;             //  80 (R) NTF_ClassLock  (== EI2_CLASSLOCK)
} entinfo2_t;                // 84 bytes

// ---------------------------------------------------------------------------
// EntBool[] -- 19 bytes.
// ---------------------------------------------------------------------------
typedef struct entbool_s
{
    char unk_0;                 //   0
    char HoverBoardOn;          //   1 (R) NeoTFHoverBoardDeploy / ...Think
    char MsgReceived;           //   2 (R) NeoTFGetMsg / NeoTFReplyMsg
    char DoneRespawnReset;      //   3 1.1 field re-homed here. No 1.9
                                //         function touches EntBool+3, so this
                                //         is free -- and it keeps entinfo_t at
                                //         the binary's 92 bytes.
    char MenuA;                 //   4 (R) NeoTFTogglemenu
    char MenuB;                 //   5 (R) NeoTFTogglemenu / NeoTFAdminCamThink
    char unk_6;                 //   6
    char SaberDiscOut;          //   7 (R) NeoTFSaberDiscDeploy/Think/Touch
    char unk_8;                 //   8
    char Frozen;                //   9 (R) NeoTFFreezeThrower / ...Think
    char unk_10;                //  10
    char AirPodOut;             //  11 (R) NeoTFAirPodDeploy / ...Think
    // Was "SnarksOut", which was wrong: nothing about it tracks whether snarks
    // exist. It is the snark-CAM view flag -- set at 000bbc5d on +snarkcam,
    // cleared at 000bbdd9 on -snarkcam, force-cleared by NeoTFPlayerPreThink
    // @000ef75c, and read by NeoTFPlayerView.
    //
    // NeoTFSnarkHuntThink ALSO clears it, on two teardown paths (the snark is
    // destroyed while its owner is watching through it). Both are stores
    // through a base register loaded once at 000bbfe9 / 000bd172 --
    // `mov ebx, offset EntBool+0Ch` -- with the store itself carrying no
    // relocation of its own.
    //
    // That is the caveat on the .rel.text-addend method used to settle this
    // field: it enumerates relocations, and a function that loads the table
    // base into a register once and then stores through it contributes exactly
    // ONE relocation for any number of accesses. Read/write classification from
    // that single site is unreliable -- confirm against the listing.
    char SnarkCamOn;            //  12 (R) NeoTFSnarkDeploy / ...HuntThink
    char unk_13;                //  13 (I) NTF_RestockTouch / NeoTFFlashGren
    char unk_14;                //  14
    char DrivingVehicle;        //  15 (R) NTF_BansheeThink / NTF_TankThink set it
                                //        for as long as the player is seated;
                                //        CBarnacleTongueTouchEnt refuses to grab
                                //        anyone with it set
    char AntiGrenHeal;          //  16 (R) NeoTFAntiGrenHealThink
    char unk_17;                //  17
    char Barnacled;             //  18 (R) NTF_BarnacleThink
} entbool_t;                 // 19 bytes

// ---------------------------------------------------------------------------
// SpyInfo[] -- 3 ints. NeoTFHoverBoardThink reads [0] to decide whether to
// show the board's team skin, so [0] is the "currently disguised" team.
// ---------------------------------------------------------------------------
typedef struct spyinfo_s
{
    int  DisguiseTeam;          //   0 (R) NeoTFHoverBoardThink
    int  DisguiseClass;         //   4 (I) NeoTFPlayerPreThink
    int  DisguiseIndex;         //   8 (I) NeoTFPlayerPreThink
} spyinfo_t;

// ---------------------------------------------------------------------------
// Anim[] -- 48 bytes per entity, base 0060E8C0 (196608 / 48 == 4096 exactly).
//
// The studio-model animation state that the HL SDK kept in CBaseMonster /
// CTentacle members. Only offsets 0, 24, 28, 32, 36, 40 and 44 are ever
// touched by 1.9.0; 4..20 is dead space that no 1.9.0 code path reads or
// writes (verified by scanning all 1315 pseudocode files for Anim /
// dword_60E8D8). NTF_InitAnimVars @ 000c469c initialises the whole record and
// is the authority on the layout.
//
// Defined in ntf_anim.cpp. Owned by the monsters/animation subsystem, but
// NeoFlags is read and written by FNeoFlagged / NEOFLAG in util.cpp, which is
// why the declaration lives here.
// ---------------------------------------------------------------------------
typedef struct anim_s
{
    int  NeoFlags;              //   0 (R) FNeoFlagged @ 00113a0c returns
                                //         (iFlag & Anim[i].NeoFlags) != 0 and
                                //         NEOFLAG @ 001139b8 ORs iFlag in.
                                //         Not animation state -- it just
                                //         happens to live in this table.
    int  pad_4[5];              //   4..20  never touched by 1.9.0
    int  iDir;                  //  24 (R) CTentacle::m_iDir. Passed by address
                                //         to NTF_FindTransition as *piDir;
                                //         afterwards "if (iDir <= 0) frame =
                                //         255 else 0" and "framerate =
                                //         iDir * 1.5 + adj".
    int  unused28;              //  28 (I) written 0 by NTF_InitAnimVars, never
                                //         read by 1.9.0
    int  iGoalAnim;             //  32 (R) CTentacle::m_iGoalAnim. Compared
                                //         against pev->sequence, assigned from
                                //         NTF_LookupActivity(ACT_T_*).
    int  Activity;              //  36 (R) CBaseMonster::m_Activity.
                                //         NTF_SetActivity reads it as the
                                //         PREVIOUS activity for the SDK's
                                //         "don't reset frame between walk and
                                //         run" test ((v-3) <= 1) before
                                //         overwriting it; NTF_HgruntSetYawSpeed
                                //         switches on it.
    int  IdealActivity;         //  40 (R) CBaseMonster::m_IdealActivity.
                                //         Written alongside Activity with the
                                //         same value, exactly as SetActivity()
                                //         does.
    int  afCapability;          //  44 (R) CBaseMonster::m_afCapability.
                                //         NTF_ChangeYaw tests "& 0x400" ==
                                //         bits_CAP_TURN_HEAD before calling
                                //         SetBoneController(0, yaw).
} anim_t;                    // 48 bytes

extern anim_t Anim[NTF_MAX_ENTS];

// ---------------------------------------------------------------------------
// LinkList[] -- 128 bytes (32 edict_t *) per entity, base 0058E8C0
// (524288 / 128 == 4096 exactly).
//
// A per-entity list of the child entities a composite object owns.
// NTF_CreateTankGroup @ 000e0140 and NTF_CreateTankLaserGroup @ 000e0f78 fill
// slots [0]..[3] with the func_tank / func_tankcontrols / ambient_generic /
// env_laser they spawn, and NTF_ClipBrushThink @ 000de800 walks all 32 slots
// and stamps FL_KILLME on each surviving child when the clip brush dies.
// NTF_TransBeaconThink uses the same four slots.
//
// Defined in ntf_monsters.cpp.
// ---------------------------------------------------------------------------
typedef struct linklist_s
{
    edict_t *pChild[32];
} linklist_t;

extern linklist_t LinkList[NTF_MAX_ENTS];

typedef struct airstrike_s
{
	float NextCallTime;
} airstrike_t;

extern airstrike_t AirStrike[4];

extern enttimes_t EntTimes[NTF_MAX_ENTS];

extern entinfo_t EntInfo[NTF_MAX_ENTS];
extern entinfo2_t EntInfo2[NTF_MAX_ENTS];
extern entbool_t EntBool[NTF_MAX_ENTS];
extern spyinfo_t SpyInfo[NTF_MAX_ENTS];
extern char EntChar[NTF_MAX_ENTS][546];
extern int CurrAmmo[NTF_MAX_ENTS][40];

typedef struct glyph_s
{
	int SpriteIndex;
    int SoundIndex;
    char Name[32];
    char FileName[256];
} glyph_t;

extern glyph_t Glyph[MAX_GLYPHS];
extern int GlyphCount;

// ---------------------------------------------------------------------------
// FoxBot .far area files (replaces the 1.1 .nli beacon system).
//
// Format verified two independent ways:
//   * file side  - 48 + numAreas*308 == filesize exactly for 2fort(96),
//                  rock2(96), well(100), dustbowl(34)
//   * binary side- AreaInside() @ 0009b1a4 indexes with 308*areaIndex, reads
//                  corner floats at areas+0/+12/+24/+36, and gates on the
//                  flags word at areas + 308*i + 304
// and areas[] in .bss is 315392 bytes == 308 * 1024 exactly.
//
// On-disk header is 48 bytes, immediately followed by numAreas area_t records
// which are read verbatim into areas[]:
//     char filetype[8];   // "FoXBot\0", then AREA_VERSION byte
//     int  area_file_version;  // 1
//     int  number_of_areas;
//     char mapname[32];
// ---------------------------------------------------------------------------
#define A_FL_1 (1 << 0)
#define A_FL_2 (1 << 1)
#define A_FL_3 (1 << 2)
#define A_FL_4 (1 << 3)

// This is FoxBot's own AREA struct, taken verbatim from foxbot/waypoint.h --
// NeoTF 1.5.1 imported the FoxBot area code wholesale. The four names are
// per-team: a player is told the name matching their own team, which is what
// NeoTFGetAreaByTeam() selects. Verified against 2fort.far area 0, where
// namea = "in our respawn room" and nameb = "in the enemies respawn room".
typedef struct area_s
{
    Vector a;               //   0..11
    Vector b;               //  12..23
    Vector c;               //  24..35
    Vector d;               //  36..47
    char   namea[64];       //  48..111   team 1's name for this area
    char   nameb[64];       // 112..175   team 2's name
    char   namec[64];       // 176..239   team 3's name
    char   named[64];       // 240..303   team 4's name
    int    flags;           // 304..307   A_FL_1..A_FL_4 => corner defined
} area_t;                   // 308 bytes

#define AREA_VERSION 1

// On-disk area file header, 48 bytes, read verbatim.
typedef struct area_hdr_s
{
    char filetype[8];           // "FoXBot\0" + AREA_VERSION byte
    int  area_file_version;     // must equal AREA_VERSION
    int  number_of_areas;
    char mapname[32];
} area_hdr_t;

extern area_t areas[NTF_MAX_AREAS];
extern int num_areas;
extern float a_display_time[NTF_MAX_AREAS];

extern void UTIL_BuildFileName(char *dest, char *dir, char *file, int mode);
extern bool AreaInside(const edict_t *pEntity, int i);
extern int AreaInsideClosest(const edict_t *pEntity);
extern char *NeoTFGetAreaByTeam(int team, int index);
extern void AreaDefInit(void);
extern bool AreaDefLoad(edict_t *pEntity);

// TODO(1.9 port): the .nli beacon system below is DEAD in 1.9 and is kept only
// so neotf.cpp keeps compiling until NeoTFLocation/NeoTFLoadBeacons are
// replaced by the .far area loader in one atomic change. 1.9 has no beacon_t,
// Beacon[] or BeaconCount symbol.
#define NTF_MAX_BEACONS 1024
typedef struct beacon_s
{
	Vector origin;
    char name[512];
} beacon_t;

extern beacon_t Beacon[NTF_MAX_BEACONS];
extern int BeaconCount;
extern void NeoTFLoadBeacons(void);

// ---------------------------------------------------------------------------
// Per-player VAR block, set via the "ntf_impulse <name> <value>" command.
// Indexed by ENTINDEX(player) - 1, so 32 slots, 36 bytes each (== 1152 in
// .bss). Layout read from NTF_InitPlayerVars @ 0011739c and the name/offset
// pairs in NTF_SetPlayerVars @ 00117470.
// ---------------------------------------------------------------------------
typedef struct playervar_s
{
    int   medscanoff;       //  +0  0 = ENABLED, 1 = DISABLED
    float medscandelay;     //  +4  1.0 .. 10.0 second scan delay (default 2.0)
    int   radarmode;        //  +8  bitmask: 0 = SCAN ALL, 1 = PLAYER,
                            //              2 = TFCMECH, 4 = NEOTFMECH
    int   reserved1;        // +12  zeroed at init, never read by 1.9.0
    int   reserved2;        // +16  ditto
    int   reserved3;        // +20  ditto
    int   hudprintfix;      // +24  0 = OFF, 1 = redirect HUDPRINTNOTIFY to TALK
    int   landminetype;     // +28  0 = NORMAL, 1 = STICKY+USE, 2 = STICKY-ONLY
    int   nohudhelp;        // +32  0 = RECEIVE HUD help, 1 = IGNORE
} playervar_t;              // 36 bytes

extern playervar_t PlayerVar[32];

// ---------------------------------------------------------------------------
// Shared across subsystems, so declared here once rather than in each of
// ntf_multigun.h / ntf_specials.h / ntf_admin.h. The MGTYPE_* index constants
// stay in ntf_multigun.h; only the count and the table itself are shared.
//
// NeoTFMGType @ .data 0014d1a0 is 576 bytes == 9 * 64, which is what fixes
// MGTYPE_COUNT. Defined in ntf_multigun.cpp.
// ---------------------------------------------------------------------------
#define MGTYPE_COUNT 9
extern char NeoTFMGType[MGTYPE_COUNT][64];

extern char *NeoTFGetTeamName(int iTeam);		// 0010e704

// Three consumers (ntf_admin, ntf_multigun, ntf_specials), so it lives here
// rather than being re-declared in each of their headers.
extern void UTIL_EmitPlayerPainSound(edict_t *pEntity);		// 001143e8

// Eleven callers spread over five subsystems -- hoisted here for the same
// reason. The third parameter really is a bool: the shipped symbol is
// UTIL_IsSubstring__FPCcT0b, and `b` is bool where `i` would be int.
extern bool UTIL_IsSubstring(const char *pszHaystack, const char *pszNeedle,
                             bool bEnable);			// 0012c348

// The fvox number-to-sentence family, defined in util.cpp. UTIL_FvoxGetTime
// lives in ntf_admin.cpp and stands on these.
extern char *UTIL_FvoxDigits(int iValue);			// 0012d1d4
extern char *UTIL_FvoxTens(int iValue);				// 0012d2d4
extern char *UTIL_FvoxTeens(int iValue);			// 0012d440
extern char *UTIL_FvoxHundreds(int iValue);			// 0012d5b0
extern char *UTIL_FvoxGetNumber(int iValue, bool bNoPrefix);	// 0012d63c

typedef struct modcmd_s
{
	bool Modified;
    int Argc;
    char Argv1[1024];
    char Argv2[1024];
    char Args[1024];
} modcmd_t;

extern modcmd_t ModCmd;

// Bitfield of enabled features. 1.9 needs more than 32 bits, so the binary
// carries two adjacent words: Features @ 006c57e8 and Features2 @ 006c57ec.
extern int Features;
extern int Features2;
extern int TeamAlly[4];

// Cached engine message ids, filled in by NeoTFStoreMsg() as the game DLL
// registers each one. The binary keeps all 21 in one contiguous run of 4-byte
// slots from 0014d10c to 0014d15c, so the order below is the original
// declaration order, recovered from those addresses.
extern int ntfMsgIdConcuss;			// 0014d10c
extern int ntfMsgIdDeathMsg;		// 0014d110
extern int ntfMsgIdStatusIcon;		// 0014d114
extern int ntfMsgIdItemPickup;		// 0014d118
extern int ntfMsgIdDamage;			// 0014d11c
extern int ntfMsgIdMOTD;			// 0014d120
extern int ntfMsgIdStatusText;		// 0014d124
extern int ntfMsgIdStatusVal;		// 0014d128
extern int ntfMsgIdSecAmmoVal;		// 0014d12c
extern int ntfMsgIdAmmoX;			// 0014d130
extern int ntfMsgIdTextMsg;			// 0014d134
extern int ntfMsgIdAmmoPickup;		// 0014d138
extern int ntfMsgIdShowMenu;		// 0014d13c
extern int ntfMsgIdCurWeapon;		// 0014d140
extern int ntfMsgIdWeaponList;		// 0014d144
extern int ntfMsgIdHideWeapon;		// 0014d148
extern int ntfMsgIdTeamNames;		// 0014d14c
extern int ntfMsgIdHudText;			// 0014d150
extern int ntfMsgIdServerName;		// 0014d154
extern int ntfMsgIdHudTextPro;		// 0014d158
extern int ntfMsgIdSecAmmoIcon;		// 0014d15c

extern int precached_models[256];
extern int precached_sounds[256];

extern char NTFVersion[32];

extern float NextCvarCheck;

extern void NeoTFGameDLLInit(void);
extern int NeoTFDispatchKeyValue(edict_t *pEntity, KeyValueData *pkvd);
extern int NeoTFClientCommand(edict_t *pEntity);
extern int NeoTFDispatchSpawn(edict_t *pEntity);
extern int NeoTFDispatchUse(edict_t *pEntity, edict_t *pOther);
extern int NeoTFDispatchTouch(edict_t *pEntity, edict_t *pOther);
extern int NeoTFDispatchBlocked(edict_t *pEntity, edict_t *pOther);
extern int NeoTFDispatchThink(edict_t *pEntity);
extern int NeoTFClientPutInServer(edict_t *pEntity);
extern int NeoTFPlayerPreThink(edict_t *pEntity);
extern int NeoTFPlayerPostThink(edict_t *pEntity);
extern int NeoTFStartFrame(void);
extern int  NeoTFClientDisConnect(edict_t *pEntity);        // 00101f14
extern void NeoTFClientConnect( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ]  );
extern void NeoTFSpyChat(edict_t *pEntity);
extern void NeoTFRadar(edict_t *pEntity);
extern void NeoTFGlyph(edict_t *pEntity);
extern void NeoTFLoadGlyphs(void);
extern void NeoTFLaserRocket(edict_t *pEntity);
extern void NeoTFFlashGren(edict_t *pEntity);
extern void NeoTFFlashThink(edict_t *pEntity);
extern void NeoTFSGCamera(edict_t *pEntity);
extern int NeoTFGetSGTeam(edict_t *pEntity);
extern int NeoTFGetNextSG(edict_t *pEntity);
extern void NeoTFActivateRemoteCamera(edict_t *pPlayer, edict_t *pEntity);
extern void NeoTFDeactivateRemoteCamera(edict_t *pPlayer);
extern void NeoTFPlayerHelp(edict_t *pEntity);
extern void NeoTFAquaSpy(edict_t *pEntity);
extern void NeoTFAntiMissile(edict_t *pEntity);
extern bool NeoTFAntiMissileLauncherThink(edict_t *pEntity);
extern bool NeoTFAMMThink(edict_t *pEntity);
extern void NeoTFMultigunBuild(edict_t *pEntity);
extern bool NeoTFMultigunThink(edict_t *pEntity);
extern bool NeoTFLocation(edict_t *pEntity);
extern void NeoTFMedDispBuild(edict_t *pPlayer, edict_t *pDispenser);
extern bool NeoTFMedDispThink(edict_t *pEntity);
extern void NeoTFFlamegunBuild(edict_t *pPlayer, edict_t *pMultigun);
extern bool NeoTFFlamegunThink(edict_t *pEntity);
extern void NeoTFTeslaCoilBuild(edict_t *pPlayer, edict_t *pMultigun);
extern bool NeoTFTeslaCoilThink(edict_t *pEntity);
extern void NeoTFCallAirStrike(edict_t *pPlayer);
extern bool NeoTFAirStrikeThink(edict_t *pEntity);
extern bool NeoTFAirStrikeMissileThink(edict_t *pEntity);
extern void NeoTFGrenLaunchBuild(edict_t *pPlayer, edict_t *pMultigun);
extern bool NeoTFGrenLaunchThink(edict_t *pEntity);
extern void NeoTFRockLaunchBuild(edict_t *pPlayer, edict_t *pMultigun);
extern bool NeoTFRockLaunchThink(edict_t *pEntity);
extern bool NeoTFLRLaunchBuild(edict_t *pPlayer, edict_t *pMultigun);
extern bool NeoTFLRLaunchThink(edict_t *pEntity);
