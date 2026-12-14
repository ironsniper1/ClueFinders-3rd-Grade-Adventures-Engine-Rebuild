/* Player database (3rdadv.dat) and world memory: what RWorldPort and PData show to the scripts.
 * Rebuilt from playerdb.cpp / worldmem.cpp in 3rdadv32.exe; the file format is the original's, so saves are shared.
 *
 * 3rdadv.dat (little-endian): u32 version (0x22) | u32 numPlayers | records of REC_SIZE bytes.
 * A deleted record keeps its slot with the name "0123456789".
 * Record layout (offset from the record start; the exe's PlayerDB keeps it at +0x34):
 *   0x000 char name[20]             0x014 char curScript[20] ("Hub.mps" for a new player)
 *   0x028 i16 puzzleLevel[5]        0x032 i16 practiceLevel[5] (used while inPracticeMode)
 *   0x03C i16 numTools[22]          0x068 i16 background animations off   0x06A i16 beenLeveled
 *   0x06C {i16 right, wrong}[22]    (puzzleRight / puzzleWrong; the progress report's rows)
 *   0x0D0 + i*0x32, 0x1D6 + i*0x100, 0x6F4 + i*0x7A: i32 a mini-game level completed (bridges, walls, bridges; i 0..4)
 *   0x09A i32 bridgeUp[i] (stride 0x32)              0x1D2 i32 armsDown[i-1] (stride 0x100)
 *   0x1DA i32 wall[i] (stride 0x100, wallInProgress) 0x676 i32 MMA3BridgeSealed[i] (stride 0x7A)
 *   0x6EC i32 MMA3Bridge[i] (stride 0x7A, MMA3BridgeInProgress)
 *   0x960 i16 intVariable[250]      0xB54 i32 playerWon    0xB58 u16 0xFFFF    0xB5C i16 characterChoice */
#ifndef CF3_WORLD_H
#define CF3_WORLD_H
#include <stdint.h>

#define REC_SIZE 0xB5E
#define DELETED_NAME "0123456789"
#define REC_ANIMS_OFF 0x68  /* PlayerDB +0x9c: 1 = ambient animations stay still (the LapTrap's settings page) */

typedef struct {
    uint8_t rec[REC_SIZE];  /* the current player's record */
    int num_players;
    int in_practice;        /* PlayerDB+0x30 */
    int prior_scene, current_scene;   /* gWorldMem */
    int next_entry;         /* PData nextEntry iterator */
} World;

extern World g_world;

/* where 3rdadv.dat lives (default: the current folder) */
void world_set_dir(const char *dir);
void world_open(void);                      /* reads the player count (creates the file if missing) */
int world_next_name(char *out, int outsz);  /* PData nextEntry: names in file order, skipping deleted ones */
void world_reset_iter(void);
void world_set_player(const char *name);    /* PData SetPlayer: loads the record, or adds a new player */
void world_delete_player(const char *name);
void world_write(void);                     /* PData WriteCurPData */
void world_script_loaded(const char *script); /* remembers the scene to resume (not for signin/map/ws401, practice) */

int16_t rec_i16(int off);
void rec_set_i16(int off, int v);
int32_t rec_i32(int off);
void rec_set_i32(int off, int v);

/* RWorldPort / PData properties; return 0 if unknown */
int world_get(const char *prop, int argc, const char **argv, char *out, int outsz);
int world_set(const char *prop, int argc, const char **argv, const char *value);

#endif
