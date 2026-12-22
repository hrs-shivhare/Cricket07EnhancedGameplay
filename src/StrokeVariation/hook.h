#ifndef C07_SV_HOOK_H
#define C07_SV_HOOK_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#define SV_ROW_VA 0x0055698au
#define SV_SLOGGER_VA 0x00556bd8u
#define SV_MISTIME_VA 0x00557e69u
#define SV_CONTACT_HARD_VA 0x00557e5cu
#define SV_CONTACT_OTHER_VA 0x00557eddu
#define SV_ADVANCE_VA 0x0055af71u
#define SV_ADVANCE_EARLY_GATE_VA 0x0055ad11u
#define SV_ADVANCE_COLLISION_VA 0x0055bb15u
#define SV_FINAL_TIMING_VA 0x0055b02fu
#define SV_CPU_RESET_VA 0x005557b0u
#define SV_CPU_ENTRY_VA 0x0055abf7u
#define SV_CPU_COMMIT_VA 0x0055ae01u
#define SV_FEEDBACK_VA 0x004b361au
#define SV_FEEDBACK_DONE_VA 0x004b36a3u
extern void *sv_slogger_resume;
extern void *sv_mistime_resume;
extern void *sv_feedback_resume,*sv_feedback_done;
void SV_RowBridge(void);
void SV_SloggerBridge(void);
void SV_MistimeBridge(void);
void SV_ContactBridge(void);
void SV_AdvanceBridge(void);
void SV_AdvanceCollisionBridge(void);
void SV_FeedbackBridge(void);
/* Checks all sites before changing any. A conflicting plugin is never chained
   blindly. Initialization must happen before gameplay threads use these sites. */
int SV_InstallHooks(BYTE *image,BOOL speed_scaled);
BOOL SV_EnableHumanShotCandidates(BYTE *image);
BOOL SV_DisableSweepToHookSubstitution(BYTE *image);
#endif
