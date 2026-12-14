/* In-game dialogs (OMTrinketDialog in 3rdadv32.exe): a DIALOG template from the exe's resources, drawn as
 * grey Windows-style boxes inside the game screen, with the message as a BITMAP resource and RTButtons.
 * While one is up the game stands still (obj_set_modal). The answer is the button's control id
 * (1 = Yes / OK / Skip, 2 = No / Cancel / Continue). */
#ifndef CF3_DIALOG_H
#define CF3_DIALOG_H
#include "obj.h"

enum { DLG_MOVIE_SKIP = 0x86, DLG_LT_SIGNIN = 0x8d, DLG_QUIT = 0x92, DLG_LT_QUIT = 0x93 };

typedef void (*DlgDone)(void *ctx, int answer);

/* the exe that holds the templates and bitmaps (95instal\3rdadv32.exe on the disc) */
void dlg_set_exe(const char *path);
/* opens dialog `id` (uses_Arial_2); done is called with the answer when a button is pressed. Returns 0 if a dialog
 * is up already (nothing happens, like the original) or the dialog can't be shown (then done gets -1 at once). */
int dlg_open(int id, DlgDone done, void *ctx);
int dlg_active(void);
/* ShutDown / Ctrl-Q: "Do you want to quit?" (0x92); yes ends the game */
void dlg_ask_quit(void);

#endif
