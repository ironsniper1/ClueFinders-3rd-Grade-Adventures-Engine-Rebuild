/* Compiled .mps scripts (the "trinkets" script language): loader, symbol table and interpreter.
 * Reimplemented from 3rdadv32.exe: mps_ReadCompiledStream, sym_ReadRecordStream, mps_Interpret, sym_* and expr_*.
 *
 * File (integers big-endian when byte 0 = 1, little-endian when 2):
 *   u8 order | u32 nInstr | nInstr x { u8 op, i16 arg } | u32 nWords | u16 words[] | u32 nSyms | (nSyms-3) x Symbol
 *   Symbol: u32 kind | u32 type | value (type 3: u32; type 4: u16 len + text) | u32 highest | u32 first |
 *           u32 count | u32 ref | u32 len + name | u32 len + str | u32 n + u16 ops[n]   (len 0xFFFFFFFF = null)
 * Symbols 0..2 are built in: SYSTEM ("WIN"), RECEIVER (the object an event came from), RESULT. */
#ifndef CF3_MPS_H
#define CF3_MPS_H
#include <stdint.h>

typedef struct Obj Obj;

enum { SK_VAR = 0, SK_LITERAL = 1, SK_INDEXED = 2, SK_PIPE = 3, SK_EXPR = 4 };
enum { ST_NONE = 0, ST_OBJECT = 1, ST_STRING = 2, ST_INT = 3, ST_FLOAT = 4 };

typedef struct {
    int count;          /* [0] text length, or operand count for kinds 2-4 */
    char *name;         /* [1] source text of the token */
    char *str;          /* [2] value as text; for expressions, the operator template */
    int ref;            /* [3] 1 = constant, 0 = variable, -1 = may alias another symbol (ref), -2 = owns a temporary object */
    int alias;          /* [4] symbol this one refers to (ref -1), or first array element */
    int highest;        /* [5] array: highest element number */
    int kind;           /* [6] */
    int type;           /* [7] */
    int32_t ival;       /* [8] */
    double fval;        /* [8..9] */
    Obj *obj;           /* [8] when type == ST_OBJECT */
    int16_t *ops;       /* [10] */
    int nops;
} Sym;

typedef struct { uint8_t op; int16_t arg; } Instr;

/* opcodes */
enum {
    OP_CALL = 0x06, OP_PROC = 0x07, OP_FOR_INIT = 0x08, OP_FOR_COND = 0x09, OP_BRANCH_FALSE = 0x0A, OP_JUMP = 0x0B,
    OP_IF = 0x0C, OP_ENDIF = 0x0D, OP_SAY = 0x0E, OP_ENDPROC = 0x0F, OP_ASSIGN = 0x12, OP_DROP = 0x13,
    OP_COMMAND = 0x15, OP_WAIT = 0x16, OP_IDLE = 0x17, OP_SCHEDULE = 0x18, OP_EXIT = 0x19, OP_SUSPEND = 0x1A,
    OP_RESUME = 0x1B, OP_PAUSE = 0x1C, OP_DEBUG = 0x1D, OP_SET = 0x23, OP_GET = 0x24, OP_YIELD = 0x25,
    OP_PLAY = 0x28, OP_RELAY = 0x2D, OP_QUIT = 0x2E
};

/* Script status (the original's thread+0x770) */
#define MPS_RUNNING 1
#define MPS_YIELD 0
#define MPS_SUSPENDED 0x309
#define MPS_IDLE 0x14d

typedef struct Script {
    char name[64];
    Instr *code; int ncode;
    uint16_t *words; int nwords;
    int pc;
    int status;
    int running;            /* +0x760 */
    int events_on;          /* +0x758: 0 after `suspend` */
    int in_event;           /* +0x75c */
    int nest;               /* +0x768: calls made inside the current event handler */
    int waiting;            /* +0x778: `wait` / `pause` */
    uint32_t pause_until;
    int sync_play;          /* +0x74c: a `play ... }` is running */
    int cond;               /* +0x780 */
    int trace;              /* +0x754: `debug on` */
    int16_t blocks[2048]; int nblocks;    /* return pcs (+0x20 / +0x77c) */
    struct { int16_t cur, dir, to, step, end; } loops[64]; int nloops;   /* +0x228, +0x730 */
    struct { int pc, cond, blocks, waiting; } saved;                      /* +0x784.. */
    int idle_pc, idle_secs; uint32_t idle_start;            /* `idle` */
    int sched_pc, sched_secs; uint32_t sched_start;         /* `schedule` */
    char pending[64];       /* relay / call into another script */
    int push_scene;         /* the pending switch is a call (push the current script on the scene stack) */
    int quit;
} Script;

/* symbol table (global, as in the original: one script's symbols at a time) */
Sym *sym_get(int i);
int sym_count(void);
int sym_find(const char *name);                       /* -1 if none */
int sym_find_or_create(const char *name, int len);    /* kind 0 */
const char *sym_text(int i, char *buf, int *len);    /* value as text (resolved) */
void sym_set_text(int i, const char *text);
void sym_set_int(int i, int v);
void sym_set_obj(int i, Obj *o);
Obj *sym_obj(int i);
void sym_set_result_text(const char *text);
void sym_set_result_int(int v);

/* Loads a compiled script from Scripts.grp by name ("SignIn.mps"); clears the symbol table. Returns 0 on success. */
int mps_load(Script *s, const char *name);
/* Names in the script index (ScIx). */
int mps_index_names(char names[][64], int max);
/* Loads from a buffer (used by the format test). */
int mps_load_buffer(Script *s, const char *name, const uint8_t *data, uint32_t size);
void mps_free(Script *s);
/* Runs until the script yields, waits, ends or switches; at most budget_ms of wall time. */
void mps_run_slice(Script *s, uint32_t now, int budget_ms);
/* Calls an event handler: proc_pc is the instruction after the procedure header. receiver may be NULL. */
void mps_fire(Script *s, int proc_pc, Obj *receiver);
/* Timers for `idle`, `schedule` and `pause`; call once per frame. had_input resets the idle timer. */
void mps_tick(Script *s, uint32_t now, int had_input);

void mps_disasm(Script *s, int from, int to);

#endif
