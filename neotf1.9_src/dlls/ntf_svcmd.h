//=============================================================================
// ntf_svcmd.h -- NeoTF 1.9.0 HLDS server-console commands (ntfsv_*).
//
// Registered from NeoTFRegisterCommands @ 000870e4 via pfnAddServerCommand.
// None of these consult the AUTH system: reaching the HLDS console (or rcon)
// is already full authority.
//=============================================================================

#ifndef NTF_SVCMD_H
#define NTF_SVCMD_H

extern void NTF_SVConCommand(void);     // 0007a1fc  ntfsv_command <sub> ...
extern void NTF_SVConCreate(void);      // 0007b6a0  ntfsv_create <ent> ...
extern void NTF_SVConCsay(void);        // 0007b364  ntfsv_csay "<text>" [r g b]
extern void NTF_SVConExecAll(void);     // 00079e4c  ntfsv_execall (command)
extern void NTF_SVConExecPlayer(void);  // 0007a110  ntfsv_exec <player> (command)
extern void NTF_SVConExecTeam(void);    // 00079f48  ntfsv_execteam (team) (command)
extern void NTF_SVConRemoveEnt(void);   // 0007b5f0  ntfsv_removeent <classname>
extern void NTF_SVConTeamList(void);    // 00079aa4  ntfsv_teamlist (0|1|2)

// Registers all eight with the engine. Call from NeoTFRegisterCommands().
extern void NTF_SVRegisterConsoleCommands(void);

#endif // NTF_SVCMD_H
