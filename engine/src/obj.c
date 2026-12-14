/* Script objects: class table, references, event queue, display list, input routing and bare commands.
 * Classes live in cls_*.c; a class without an implementation still creates an object, and everything the scripts
 * ask of it is counted for the usage report (obj_report). */
#include "obj.h"
#include "mps.h"
#include "grp.h"
#include "snd.h"
#include "platform.h"
#include "common.h"
#include "dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the 74 classes 3rdadv32.exe registers with registerScriptName */
static const char *CLASSES[] = {
    "ActionQueue", "AnimAction", "AnimateAnswerAction", "CharacterAction", "CompositeAction", "DelayAction", "DlgBox",
    "EndingScene", "EndNIBAction", "FidgetManager", "HideAllPGAction", "HideAnimAction", "HideAnswerAction",
    "HideAnswerTextAction", "HideHotSpotAction", "HidePuzzleGraphicAction", "HidePuzzleTextAction", "K1ClickAnimation",
    "KY1Scene", "KY2Scene", "KY3Scene", "LevelButton", "LevelScene", "LoadResourceAction", "LoadResourceGroupAction",
    "MMA1BerryFlight", "MMA1Bridge", "MMA1MagicEquation", "MMA1Scene", "MMA1StoneGuy", "MMA2Scene", "MMA3Scene",
    "MovieAction", "OMAnimation", "OMTrinketDialog", "PData", "PlayAnimAction", "PracticeMap", "PuzzleAction", "RAlarm",
    "RAmbientAnim", "RAnimation", "RAnswer", "RBackgroundSound", "RCharacter", "RCHotSpot", "RContainer", "RDialog",
    "RDragableAnim", "RKbdInp", "RPButton", "RPreData", "RPuzzle", "RPuzzleGraphic", "RPuzzleText", "RScene", "RSelList",
    "RSmackerMovie", "RSound", "RTBitmap", "RTButton", "RText", "RTStaticText", "RWorldPort", "SetHidePoseAction",
    "SettledPoseAction", "ShowAnimAction", "ShowHotSpotAction", "SndPlyr", "SoundAction", "SpeechAction",
    "StartNIBAction", "TreasureAction", "UnloadResourceGroupAction", NULL
};

/* implemented classes (cls_*.c) */
extern const ObjClass CLS_RScene, CLS_RPButton, CLS_RText, CLS_RSelList, CLS_RKbdInp, CLS_RAlarm, CLS_PData,
    CLS_RWorldPort, CLS_SndPlyr, CLS_RBackgroundSound, CLS_RSound, CLS_RPreData, CLS_DlgBox,
    CLS_MovieAction, CLS_StartNIBAction, CLS_EndNIBAction, CLS_ActionQueue, CLS_CompositeAction, CLS_DelayAction,
    CLS_SoundAction, CLS_LoadResourceGroupAction, CLS_UnloadResourceGroupAction, CLS_LoadResourceAction, CLS_StubAction, CLS_LevelScene,
    CLS_RAnimation, CLS_RAmbientAnim, CLS_RCHotSpot, CLS_AnimAction, CLS_PlayAnimAction, CLS_ShowAnimAction, CLS_HideAnimAction,
    CLS_ShowHotSpotAction, CLS_HideHotSpotAction, CLS_RCharacter, CLS_CharacterAction, CLS_SpeechAction, CLS_SettledPoseAction,
    CLS_SetHidePoseAction, CLS_FidgetManager,
    CLS_RPuzzle, CLS_RAnswer, CLS_RContainer, CLS_RPuzzleText, CLS_RPuzzleGraphic, CLS_HideAnswerAction,
    CLS_HideAnswerTextAction, CLS_HidePuzzleTextAction, CLS_HideAllPGAction, CLS_HidePuzzleGraphicAction, CLS_Tool, CLS_Toolkit, CLS_TreasureAction, CLS_LapTrap, CLS_PracticeMap, CLS_OMTrinketDialog,
    CLS_MGSprite, CLS_MGAct, CLS_MMA1Scene, CLS_MMA2Scene, CLS_MMA3Scene,
    CLS_KY1Scene, CLS_KY2Scene, CLS_KY3Scene, CLS_EndingScene, CLS_AnimateAnswerAction;
static const ObjClass *IMPL[] = { &CLS_RScene, &CLS_RPButton, &CLS_RText, &CLS_RSelList, &CLS_RKbdInp, &CLS_RAlarm,
    &CLS_PData, &CLS_RWorldPort, &CLS_SndPlyr, &CLS_RBackgroundSound, &CLS_RSound, &CLS_RPreData, &CLS_DlgBox,
    &CLS_MovieAction, &CLS_StartNIBAction, &CLS_EndNIBAction, &CLS_ActionQueue, &CLS_CompositeAction, &CLS_DelayAction,
    &CLS_SoundAction, &CLS_LoadResourceGroupAction, &CLS_UnloadResourceGroupAction, &CLS_LoadResourceAction, &CLS_LevelScene,
    &CLS_RAnimation, &CLS_RAmbientAnim, &CLS_RCHotSpot, &CLS_AnimAction, &CLS_PlayAnimAction, &CLS_ShowAnimAction, &CLS_HideAnimAction,
    &CLS_ShowHotSpotAction, &CLS_HideHotSpotAction, &CLS_RCharacter, &CLS_CharacterAction, &CLS_SpeechAction, &CLS_SettledPoseAction,
    &CLS_SetHidePoseAction, &CLS_FidgetManager,
    &CLS_RPuzzle, &CLS_RAnswer, &CLS_RContainer, &CLS_RPuzzleText, &CLS_RPuzzleGraphic, &CLS_HideAnswerAction,
    &CLS_HideAnswerTextAction, &CLS_HidePuzzleTextAction, &CLS_HideAllPGAction, &CLS_HidePuzzleGraphicAction, &CLS_Tool, &CLS_Toolkit, &CLS_TreasureAction, &CLS_LapTrap, &CLS_PracticeMap, &CLS_OMTrinketDialog,
    &CLS_MGSprite, &CLS_MGAct, &CLS_MMA1Scene, &CLS_MMA2Scene, &CLS_MMA3Scene,
    &CLS_KY1Scene, &CLS_KY2Scene, &CLS_KY3Scene, &CLS_EndingScene, &CLS_AnimateAnswerAction, NULL };

/* ---------------------------------------------------------------- usage report */
typedef struct { char key[96]; int n; } Count;
static Count counts[4096]; static int ncounts;
void obj_count(const char *kind, const char *a, const char *b) {
    char k[96]; snprintf(k, sizeof k, "%s %s%s%s", kind, a, b ? "." : "", b ? b : "");
    for (int i = 0; i < ncounts; i++) if (!strcmp(counts[i].key, k)) { counts[i].n++; return; }
    if (ncounts < 4096) { snprintf(counts[ncounts].key, sizeof counts[ncounts].key, "%s", k); counts[ncounts++].n = 1; }
}
static int cmp_count(const void *a, const void *b) { return strcmp(((const Count *)a)->key, ((const Count *)b)->key); }
void obj_report(void) {
    qsort(counts, (size_t)ncounts, sizeof(Count), cmp_count);
    log_msg("---- script usage not implemented yet ----");
    for (int i = 0; i < ncounts; i++) log_msg("%5d  %s", counts[i].n, counts[i].key);
}

/* ---------------------------------------------------------------- helpers */
uint32_t obj_now;
static Script *script;
static Obj *first, *last;
static uint8_t palette[768];
static int scene_cursor, quit_requested;
static int mouse_x = SCREEN_W / 2, mouse_y = SCREEN_H / 2;
static Obj *captured;
static int clearing;                    /* obj_clear_all is running: references no longer matter */
static uint8_t *backdrop;               /* SCREEN_W x SCREEN_H, or NULL */
/* a dialog is up (DAT_00567bf4): only it gets input and ticks, events wait, the script waits (part_of_Arial sets
 * every script's +0x74c) */
static Obj *modal; static int modal_sync;
uint32_t obj_paused_ms;
static uint32_t last_update;

void obj_set_modal(Obj *o) {
    if (o == modal) return;
    if (o && !modal && script) { modal_sync = script->sync_play; script->sync_play = 1; }
    if (!o && modal && script) script->sync_play = modal_sync;
    modal = o;
}
Obj *obj_modal(void) { return modal; }
void obj_quit(void) { quit_requested = 1; if (script) script->running = 0; }

int arg_int(int argc, const char **argv, int i, int def) { return i < argc ? atoi(argv[i]) : def; }
const char *arg_str(int argc, const char **argv, int i, const char *def) { return i < argc ? argv[i] : def; }

void obj_attach(Script *s) { script = s; }
const uint8_t *obj_palette(void) { return palette; }
int obj_quit_requested(void) { return quit_requested; }
void obj_set_scene_cursor(int id) { scene_cursor = id; }
void obj_set_palette(const uint8_t pal[768]) { memcpy(palette, pal, 768); }
int obj_mouse_x(void) { return mouse_x; }
int obj_mouse_y(void) { return mouse_y; }
/* "#<id>": an object by id (scenes built in C pass their objects to the standard action classes this way) */
Obj *obj_by_name(const char *var) {
    if (var && var[0] == '#') return obj_find_id(atoi(var + 1));
    int i = sym_find(var); return i >= 0 ? sym_obj(i) : NULL;
}

void obj_set_backdrop(const uint8_t *px, int w, int h, int x, int y) {
    if (!px) { free(backdrop); backdrop = NULL; return; }
    if (!backdrop) backdrop = xcalloc(SCREEN_W * SCREEN_H, 1);
    for (int r = 0; r < h; r++) {
        int yy = y + r; if (yy < 0 || yy >= SCREEN_H) continue;
        for (int c = 0; c < w; c++) { int xx = x + c; if (xx >= 0 && xx < SCREEN_W) backdrop[yy * SCREEN_W + xx] = px[r * w + c]; }
    }
}

void obj_set_palette_res(uint32_t rrgb_id, uint32_t aseq_id) {
    const Res *r = grp_find(T_RRGB, rrgb_id);
    if (!r && aseq_id) { const Res *a = grp_find(T_ASEQ, aseq_id); if (a) r = grp_first_in_group(T_RRGB, a->group); }
    if (r) rrgb_to_pal(r->data, r->size, palette);
    else log_msg("obj: no palette RRGB %u", rrgb_id);
}

/* ---------------------------------------------------------------- animations */
int anim_res_load(AnimRes *r, uint32_t id) {
    memset(r, 0, sizeof *r);
    const Res *res = grp_find(T_ASEQ, id);
    if (!res) { log_msg("obj: ASEQ %u not found", id); return -1; }
    if (aseq_parse(res->data, res->size, &r->a) != 0) { log_msg("obj: ASEQ %u: bad data", id); return -1; }
    r->ok = 1;
    return 0;
}
void anim_res_free(AnimRes *r) { if (r->ok) aseq_free(&r->a); r->ok = 0; }

static const AseqStep *step_of(AnimRes *r, int seq, int step) {
    if (!r->ok || seq < 0 || seq >= r->a.nseqs) return NULL;
    AseqSeq *s = &r->a.seqs[seq];
    if (step < 0 || step >= s->nsteps || s->steps[step].cel < 0 || s->steps[step].cel >= r->a.ncels) return NULL;
    return &s->steps[step];
}
void anim_res_draw_step(AnimRes *r, uint8_t *fb, const Clip *clip, int seq, int step, int x, int y) {
    const AseqStep *st = step_of(r, seq, step);
    if (st) cel_draw(fb, SCREEN_W, clip, &r->a.cels[st->cel], x + st->x, y + st->y, 0);
}
int anim_res_step_rect(AnimRes *r, int seq, int step, int x, int y, int rect[4]) {
    const AseqStep *st = step_of(r, seq, step);
    if (!st) return 0;
    const AseqCel *c = &r->a.cels[st->cel];
    rect[0] = x + st->x; rect[1] = y + st->y; rect[2] = rect[0] + c->w; rect[3] = rect[1] + c->h;
    return 1;
}

/* ---------------------------------------------------------------- objects */
static int next_id = 1;

static void unlink_obj(Obj *o) {
    if (o->prev) o->prev->next = o->next; else first = o->next;
    if (o->next) o->next->prev = o->prev; else last = o->prev;
    o->prev = o->next = NULL;
}
/* after the last object whose z is <= o's */
static void link_sorted(Obj *o) {
    Obj *after = last;
    while (after && after->z > o->z) after = after->prev;
    o->prev = after;
    o->next = after ? after->next : first;
    if (o->next) o->next->prev = o; else last = o;
    if (after) after->next = o; else first = o;
}

int obj_is_class(const char *name) {
    for (int i = 0; CLASSES[i]; i++) if (!strcmp(CLASSES[i], name)) return 1;
    return 0;
}

static const ObjClass *impl_of(const char *name) {
    for (int i = 0; IMPL[i]; i++) if (!strcmp(IMPL[i]->name, name)) return IMPL[i];
    return NULL;
}

Obj *obj_new(const char *cls, int argc, const char **argv) {
    Obj *o = xcalloc(1, sizeof(Obj));
    snprintf(o->clsname, sizeof o->clsname, "%s", cls);
    o->id = next_id++;
    o->refs = 1;
    o->cls = impl_of(cls);
    if (!o->cls && strlen(cls) > 6 && !strcmp(cls + strlen(cls) - 6, "Action")) {
        o->cls = &CLS_StubAction;               /* not written yet: it finishes at once so queues keep going */
        obj_count("new", cls, "(finishes at once)");
    }
    if (o->cls && o->cls->data_size) o->data = xcalloc(1, o->cls->data_size);
    link_sorted(o);
    if (!o->cls) obj_count("new", cls, NULL);
    else if (o->cls->init && o->cls->init(o, argc, argv) != 0) log_msg("obj: %s: couldn't be created", cls);
    return o;
}

Obj *obj_new_args(const char *cls, const char *args) {
    char buf[256]; const char *argv[MAX_ARGS]; int argc = 0;
    snprintf(buf, sizeof buf, "%s", args ? args : "");
    for (char *p = strtok(buf, " "); p && argc < MAX_ARGS; p = strtok(NULL, " ")) argv[argc++] = p;
    return obj_new(cls, argc, argv);
}

Obj *obj_clone(Obj *o) { if (o) o->refs++; return o; }

void obj_raise(Obj *o) {
    if (!o) return;
    int top = o->z;
    for (Obj *p = first; p; p = p->next) if (p != o && p->z >= top) top = p->z + 1;
    obj_set_z(o, top);
}

void obj_set_z(Obj *o, int z) {
    if (!o) return;
    unlink_obj(o);
    o->z = z;
    link_sorted(o);
}

Obj *obj_find_id(int id) {
    if (id <= 0) return NULL;
    for (Obj *o = first; o; o = o->next) if (o->id == id) return o;
    return NULL;
}

static void destroy(Obj *o) {
    if (captured == o) captured = NULL;
    if (modal == o) { if (clearing) modal = NULL; else obj_set_modal(NULL); }
    if (o->cls && o->cls->fini) o->cls->fini(o);
    unlink_obj(o);
    free(o->data);
    free(o);
}

/* queued events that still point at an object */
typedef struct { Obj *o; int pc; } Ev;
static Ev queue[256]; static int nqueue;

void obj_delete(Obj *o) {
    if (!o || clearing || --o->refs > 0) return;
    for (int i = 0; i < nqueue; i++) if (queue[i].o == o) queue[i].o = NULL, queue[i].pc = 0;
    destroy(o);
}

/* Two passes: every object's fini runs while all of them still exist (a queue's fini still reads its actions,
 * which may come earlier in the list), then the memory goes. obj_delete does nothing meanwhile (clearing). */
void obj_clear_all(void) {
    clearing = 1;
    captured = NULL; modal = NULL;
    for (Obj *o = first; o; o = o->next) if (o->cls && o->cls->fini) o->cls->fini(o);
    while (first) { Obj *o = first; unlink_obj(o); free(o->data); free(o); }
    clearing = 0;
    nqueue = 0;
    captured = NULL;
    obj_set_backdrop(NULL, 0, 0, 0, 0);
}

int obj_set_handler(Obj *o, const char *event, int pc) {
    for (int i = 0; i < o->nhandlers; i++)
        if (str_ieq(o->handlers[i].event, event)) {
            if (pc < 0) { o->handlers[i] = o->handlers[--o->nhandlers]; return 1; }
            o->handlers[i].proc_pc = pc; return 1;
        }
    if (pc < 0 || o->nhandlers == 24) return 0;
    snprintf(o->handlers[o->nhandlers].event, sizeof o->handlers[0].event, "%s", event);
    o->handlers[o->nhandlers++].proc_pc = pc;
    return 1;
}

int obj_set_class_handler(const char *cls, const char *event, int pc) { obj_count("classEvent", cls, event); (void)pc; return 1; }

int obj_set(Obj *o, const char *prop, int argc, const char **argv, const char *value) {
    if (o->cls && o->cls->set && o->cls->set(o, prop, argc, argv, value)) return 1;
    obj_count("set", o->clsname, prop);
    return 1;
}

int obj_get(Obj *o, const char *prop, int argc, const char **argv, char *out, int outsz) {
    if (o->cls && o->cls->get && o->cls->get(o, prop, argc, argv, out, outsz)) return 1;
    obj_count("get", o->clsname, prop);
    out[0] = '0'; out[1] = 0;
    return 1;
}

int obj_play(Obj *o, const char *method, int argc, const char **argv, int sync) {
    if (o->cls && o->cls->play) {
        int r = o->cls->play(o, method, argc, argv, sync);
        if (r) return r > 0;            /* 1: started (a sync play waits for obj_sync_done), -1: done at once */
    }
    if (o->cls && o->cls->act) {        /* SOBActionAdapter: start, halt, "finished" */
        if (str_ieq(method, "start")) {
            action_start(o, NULL, NULL);
            if (sync && o->act.running) { o->act.sync = 1; return 1; }
            return 0;
        }
        if (str_ieq(method, "halt")) { action_halt(o); return 0; }
    }
    obj_count("play", o->clsname, method);
    return 0;
}

/* ---------------------------------------------------------------- events */
/* A listener may let the object go (a Done button whose scene closes it and its buttons): hold it while the event is
 * dealt with, so obj_delete there only counts down, and it goes when this releases it. */
void obj_fire(Obj *o, const char *event) {
    o->refs++;
    if (o->on_event) o->on_event(o->event_ctx, o, event);
    for (int i = 0; i < o->nhandlers; i++)
        if (str_ieq(o->handlers[i].event, event)) {
            if (nqueue < 256) { queue[nqueue].o = o; queue[nqueue].pc = o->handlers[i].proc_pc; nqueue++; }
            break;
        }
    obj_delete(o);
}

void obj_sync_done(Obj *o) { (void)o; if (script) script->sync_play = 0; }

void obj_update(uint32_t now) {
    if (modal && last_update && now > last_update) obj_paused_ms += now - last_update;
    last_update = now;
    obj_now = now;
    if (modal) {                        /* everything else stands still; queued events wait */
        Obj *m = modal;
        m->refs++;
        if (m->cls && m->cls->tick) m->cls->tick(m, now);
        obj_delete(m);
        return;
    }
    /* a tick may let other objects go (a finished action leaves its queue): hold the current one while it runs */
    Obj *o = first;
    if (o) o->refs++;
    while (o) {
        if (o->cls && o->cls->tick) o->cls->tick(o, now);
        Obj *n = o->next;
        if (n) n->refs++;
        obj_delete(o);
        o = n;
    }
    for (int i = 0; i < nqueue && script && !script->pending[0]; i++) {
        Ev e = queue[i];
        if (!e.pc) continue;
        if (e.o) e.o->refs++;           /* keep it alive while its handler runs */
        mps_fire(script, e.pc, e.o);
        if (e.o) obj_delete(e.o);
    }
    nqueue = 0;
}

/* ---------------------------------------------------------------- input */
static Obj *hit_test(int x, int y) {
    if (modal) return modal->cls && modal->cls->hit && modal->cls->hit(modal, x, y) ? modal : NULL;
    for (Obj *o = last; o; o = o->prev)
        if (o->visible && o->cls && o->cls->hit && o->cls->hit(o, x, y)) return o;
    return NULL;
}

static const char *key_name(int type, int key, char *buf) {
    static const struct { int vk; const char *n; } K[] = {
        { 8, "Backspace" }, { 9, "Tab" }, { 13, "Enter" }, { 19, "Pause" }, { 27, "Esc" }, { 33, "PageUp" }, { 34, "PageDown" },
        { 35, "End" }, { 36, "Home" }, { 37, "Left" }, { 38, "Up" }, { 39, "Right" }, { 40, "Down" }, { 45, "Insert" }, { 46, "Delete" },
        { 112, "F1" }, { 113, "F2" }, { 114, "F3" }, { 115, "F4" }, { 116, "F5" }, { 117, "F6" }, { 118, "F7" }, { 119, "F8" },
        { 120, "F9" }, { 121, "F10" }, { 122, "F11" } };
    if (type == EV_KEY_DOWN) {
        for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (K[i].vk == key) { strcpy(buf, K[i].n); return buf; }
        return NULL;                                    /* printable keys arrive as EV_CHAR */
    }
    if (key == 8 || key == 9 || key == 13 || key == 27) return NULL;   /* sent as EV_KEY_DOWN */
    if (key > 0 && key < 32) { sprintf(buf, "Ctrl-%c", key + 0x40); return buf; }
    if (key < 32 || key > 255) return NULL;
    buf[0] = (char)key; buf[1] = 0;
    return buf;
}

void obj_input(int type, int x, int y, int key) {
    if (type == EV_MOUSE_MOVE || type == EV_MOUSE_DOWN || type == EV_MOUSE_UP) { mouse_x = x; mouse_y = y; }
    if (modal && captured && captured != modal) captured = NULL;   /* a dialog came up while something had the mouse */
    switch (type) {
    case EV_MOUSE_DOWN: {
        Obj *o = hit_test(x, y);
        if (o && o->cls->mouse) { captured = o; o->cls->mouse(o, EV_MOUSE_DOWN, x, y); }
        break;
    }
    case EV_MOUSE_MOVE: if (captured) captured->cls->mouse(captured, EV_MOUSE_MOVE, x, y); break;
    case EV_MOUSE_UP: if (captured) { Obj *o = captured; captured = NULL; o->cls->mouse(o, EV_MOUSE_UP, x, y); } break;
    case EV_KEY_DOWN: case EV_CHAR: {
        char buf[32]; const char *n = key_name(type, key, buf);
        if (!n) break;
        if (modal) { if (modal->cls && modal->cls->key) modal->cls->key(modal, n); break; }
        for (Obj *o = first, *nx; o; o = nx) { nx = o->next; if (o->cls && o->cls->key) o->cls->key(o, n); }
        break;
    }
    }
}

/* ---------------------------------------------------------------- drawing */
static AnimRes cursor_res; static int cursor_loaded = -1;

void obj_render(uint8_t *fb) {
    Clip clip = { 0, 0, SCREEN_W, SCREEN_H };
    if (backdrop) memcpy(fb, backdrop, SCREEN_W * SCREEN_H);
    for (Obj *o = first; o; o = o->next)
        if (o->visible && o->cls && o->cls->draw) o->cls->draw(o, fb, &clip);
    /* the cursor: the object under the mouse may have its own */
    Obj *h = captured ? captured : hit_test(mouse_x, mouse_y);
    int cur = h && h->cursor ? h->cursor : scene_cursor;
    if (cur != cursor_loaded) { anim_res_free(&cursor_res); cursor_loaded = cur; if (cur) anim_res_load(&cursor_res, (uint32_t)cur); }
    if (cursor_res.ok && cursor_res.a.nseqs) {
        AseqSeq *s = &cursor_res.a.seqs[0];
        for (int i = 0; i < s->nsteps; i++)
            if (s->steps[i].cel >= 0) { anim_res_draw_step(&cursor_res, fb, &clip, 0, i, mouse_x - s->rx, mouse_y - s->ry); break; }
    }
}

/* ---------------------------------------------------------------- bare commands */
int obj_command(const char *name, int argc, const char **argv) {
    if (!strcmp(name, "UseResourceGroupFile")) { if (argc > 0) grp_open(argv[0]); return 1; }
    if (!strcmp(name, "CloseResourceGroupFile")) return 1;           /* kept open: memory is plentiful */
    if (!strcmp(name, "LoadResourceGroup") || !strcmp(name, "UnloadResourceGroup") || !strcmp(name, "StartLoadingResourceGroup"))
        return 1;                                                    /* groups are read whole when their file opens */
    if (!strcmp(name, "ShutDown")) { dlg_ask_quit(); return 1; }
    if (!strcmp(name, "CacheFile")) return 1;                     /* a hint to read a movie ahead: files are read as they play */
    obj_count("command", name, NULL);
    return 0;
}
