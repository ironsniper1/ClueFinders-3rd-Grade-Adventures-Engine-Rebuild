/* Player database and world memory (see world.h). */
#include "world.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

World g_world;
static char dat_path[1024] = "3rdadv.dat";

void world_set_dir(const char *dir) { snprintf(dat_path, sizeof dat_path, "%s/3rdadv.dat", dir); }

static uint32_t rd32(FILE *f) { uint8_t b[4] = { 0 }; if (fread(b, 1, 4, f) != 4) return 0; return le32(b); }
static void wr32(FILE *f, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, f); }

int16_t rec_i16(int off) { return (int16_t)le16(g_world.rec + off); }
void rec_set_i16(int off, int v) { g_world.rec[off] = (uint8_t)v; g_world.rec[off + 1] = (uint8_t)(v >> 8); }
int32_t rec_i32(int off) { return (int32_t)le32(g_world.rec + off); }
void rec_set_i32(int off, int v) { for (int i = 0; i < 4; i++) g_world.rec[off + i] = (uint8_t)((uint32_t)v >> (8 * i)); }

static FILE *create_file(void) {
    FILE *f = fopen(dat_path, "wb");
    if (!f) { log_msg("world: can't create %s", dat_path); return NULL; }
    wr32(f, 0x22); wr32(f, 0);
    fclose(f);
    g_world.num_players = 0;
    return fopen(dat_path, "r+b");
}

void world_open(void) {
    FILE *f = fopen(dat_path, "rb");
    if (f) {
        uint32_t ver = rd32(f);
        if (ver == 0x22) g_world.num_players = (int)rd32(f);
        else { log_msg("world: %s is another version (%u); starting a new one", dat_path, ver); fclose(f); f = NULL; }
    }
    if (!f) f = create_file();
    if (f) fclose(f);
    g_world.next_entry = 0;
    log_msg("world: %s, %d players", dat_path, g_world.num_players);
}

/* slot of a name, or -1; also counts the slots */
static int find_slot(FILE *f, const char *name, int *nslots) {
    fseek(f, 0, SEEK_END);
    long end = ftell(f);
    int n = end > 8 ? (int)((end - 8) / REC_SIZE) : 0, found = -1;
    if (nslots) *nslots = n;
    for (int i = 0; i < n && found < 0; i++) {
        char nm[21] = { 0 };
        fseek(f, 8 + (long)i * REC_SIZE, SEEK_SET);
        if (fread(nm, 1, 20, f) != 20) break;
        if (name && !strcmp(nm, name)) found = i;
    }
    return found;
}

void world_reset_iter(void) { g_world.next_entry = 0; }

int world_next_name(char *out, int outsz) {
    out[0] = 0;
    FILE *f = fopen(dat_path, "rb");
    if (!f) return 0;
    int n; find_slot(f, NULL, &n);
    while (g_world.next_entry < n) {
        char nm[21] = { 0 };
        fseek(f, 8 + (long)g_world.next_entry++ * REC_SIZE, SEEK_SET);
        if (fread(nm, 1, 20, f) != 20) break;
        if (strcmp(nm, DELETED_NAME) && nm[0]) { snprintf(out, (size_t)outsz, "%s", nm); fclose(f); return 1; }
    }
    fclose(f);
    return 0;
}

static void new_record(const char *name) {
    memset(g_world.rec, 0, REC_SIZE);
    snprintf((char *)g_world.rec, 20, "%s", name);
    snprintf((char *)g_world.rec + 0x14, 20, "Hub.mps");
    rec_set_i16(0xB58, 0xFFFF);
    for (int i = 0; i < 5; i++) { rec_set_i16(0x28 + i * 2, 1); rec_set_i16(0x32 + i * 2, 1); }
    rec_set_i16(0xB5C, 0);
}

void world_set_player(const char *name) {
    FILE *f = fopen(dat_path, "r+b");
    if (!f) f = create_file();
    if (!f) { new_record(name); return; }
    int n, slot = find_slot(f, name, &n);
    if (slot >= 0) {
        fseek(f, 8 + (long)slot * REC_SIZE, SEEK_SET);
        if (fread(g_world.rec, 1, REC_SIZE, f) != REC_SIZE) new_record(name);
    } else {
        new_record(name);
        int reuse = find_slot(f, DELETED_NAME, NULL);       /* the original reuses a deleted slot */
        fseek(f, 8 + (long)(reuse >= 0 ? reuse : n) * REC_SIZE, SEEK_SET);
        fwrite(g_world.rec, 1, REC_SIZE, f);
        g_world.num_players++;
        fseek(f, 4, SEEK_SET); wr32(f, (uint32_t)g_world.num_players);
    }
    fclose(f);
    log_msg("world: player \"%s\" (%s), resumes at %s", name, slot >= 0 ? "saved" : "new", (char *)g_world.rec + 0x14);
}

void world_delete_player(const char *name) {
    FILE *f = fopen(dat_path, "r+b");
    if (!f) return;
    int slot = find_slot(f, name, NULL);
    if (slot >= 0) {
        uint8_t blank[REC_SIZE]; memset(blank, 0, sizeof blank); memcpy(blank, DELETED_NAME, sizeof DELETED_NAME);
        fseek(f, 8 + (long)slot * REC_SIZE, SEEK_SET); fwrite(blank, 1, REC_SIZE, f);
        g_world.num_players--;
        fseek(f, 4, SEEK_SET); wr32(f, (uint32_t)g_world.num_players);
    }
    fclose(f);
}

void world_write(void) {
    const char *name = (const char *)g_world.rec;
    if (!name[0] || !strcmp(name, DELETED_NAME)) return;
    FILE *f = fopen(dat_path, "r+b");
    if (!f) { log_msg("world: unable to open the player data file"); return; }
    int slot = find_slot(f, name, NULL);
    if (slot >= 0) { fseek(f, 8 + (long)slot * REC_SIZE, SEEK_SET); fwrite(g_world.rec, 1, REC_SIZE, f); }
    fclose(f);
}

void world_script_loaded(const char *script) {
    const char *b = strrchr(script, '\\'); b = b ? b + 1 : script;
    if (str_ieq(b, "signin.mps") || str_ieq(b, "map.mps") || str_ieq(b, "ws401.mps")) return;
    if (g_world.in_practice) return;
    snprintf((char *)g_world.rec + 0x14, 20, "%s", b);
    world_write();
}

/* ---------------------------------------------------------------- script properties */
static int arg_int(int argc, const char **argv, int i) { return i < argc ? atoi(argv[i]) : 0; }

int world_get(const char *p, int argc, const char **argv, char *out, int outsz) {
    int i = arg_int(argc, argv, 0), v;
    if (!strcmp(p, "priorScene")) v = g_world.prior_scene;
    else if (!strcmp(p, "currentScene")) v = g_world.current_scene;
    else if (!strcmp(p, "puzzleLevel")) v = rec_i16((g_world.in_practice ? 0x32 : 0x28) + i * 2);
    else if (!strcmp(p, "intVariable")) v = (i >= 0 && i < 250) ? rec_i16(0x960 + i * 2) : 0;
    else if (!strcmp(p, "bridgeUp")) v = rec_i32(0x9A + i * 0x32) != 0;
    else if (!strcmp(p, "armsDown")) v = rec_i32(0x1D2 + (i - 1) * 0x100) != 0;
    else if (!strcmp(p, "wallInProgress")) { v = 0; for (int k = 4; k >= 0; k--) if (rec_i32(0x1DA + k * 0x100)) { v = k + 1; break; } }
    else if (!strcmp(p, "MMA3BridgeSealed")) v = rec_i32(0x676 + i * 0x7A) != 0;
    else if (!strcmp(p, "MMA3BridgeInProgress")) { v = 0; for (int k = 4; k >= 0; k--) if (rec_i32(0x6EC + k * 0x7A)) { v = k + 1; break; } }
    else if (!strcmp(p, "numTools")) v = rec_i16(0x3C + i * 2);
    else if (!strcmp(p, "inPracticeMode")) v = g_world.in_practice;
    else if (!strcmp(p, "playerWon")) v = rec_i32(0xB54);
    else if (!strcmp(p, "puzzleRight")) v = rec_i16(0x6C + i * 4);
    else if (!strcmp(p, "puzzleWrong")) v = rec_i16(0x6E + i * 4);
    else if (!strcmp(p, "osVersion")) v = 0x20;
    else if (!strcmp(p, "beenLeveled")) v = rec_i16(0x6A);
    else if (!strcmp(p, "characterChoice")) v = rec_i16(0xB5C);
    /* PData */
    else if (!strcmp(p, "numPlayers")) v = g_world.num_players;
    else if (!strcmp(p, "nextEntry")) { if (!world_next_name(out, outsz)) out[0] = 0; return 1; }
    else if (!strcmp(p, "curPlayerName")) { snprintf(out, (size_t)outsz, "%s", (char *)g_world.rec); return 1; }
    else if (!strcmp(p, "curScriptName")) { snprintf(out, (size_t)outsz, "%.20s", (char *)g_world.rec + 0x14); return 1; }
    else return 0;
    snprintf(out, (size_t)outsz, "%d", v);
    return 1;
}

int world_set(const char *p, int argc, const char **argv, const char *value) {
    int i = arg_int(argc, argv, 0), v = atoi(value);
    if (!strcmp(p, "priorScene")) g_world.prior_scene = v;
    else if (!strcmp(p, "currentScene")) g_world.current_scene = v;
    else if (!strcmp(p, "puzzleLevel")) rec_set_i16((g_world.in_practice ? 0x32 : 0x28) + i * 2, v);
    else if (!strcmp(p, "intVariable")) { if (i >= 0 && i < 250) rec_set_i16(0x960 + i * 2, v); }
    else if (!strcmp(p, "bridgeUp")) rec_set_i32(0x9A + i * 0x32, v);
    else if (!strcmp(p, "armsDown")) rec_set_i32(0x1D2 + (i - 1) * 0x100, v);
    else if (!strcmp(p, "MMA3BridgeSealed")) rec_set_i32(0x676 + i * 0x7A, v);
    else if (!strcmp(p, "numTools")) { if (i >= 0 && i < 22) rec_set_i16(0x3C + i * 2, v); }
    else if (!strcmp(p, "inPracticeMode")) g_world.in_practice = v;
    else if (!strcmp(p, "playerWon")) rec_set_i32(0xB54, v);
    else if (!strcmp(p, "puzzleRight")) rec_set_i16(0x6C + i * 4, v);
    else if (!strcmp(p, "puzzleWrong")) rec_set_i16(0x6E + i * 4, v);
    else if (!strcmp(p, "beenLeveled")) rec_set_i16(0x6A, v);
    else if (!strcmp(p, "characterChoice")) rec_set_i16(0xB5C, v);
    else if (!strcmp(p, "wallInProgress") || !strcmp(p, "MMA3BridgeInProgress") || !strcmp(p, "osVersion")) {}
    else return 0;
    return 1;
}
