/* Scenes the exe builds itself (the scripts only create them and wait for their event).
 *
 * LevelScene (LEVEL.MPS: "goToFirstScene"): the difficulty picker a new player sees. Rebuilt from
 * LevelScene::ctor_or_dtor, AOBackground::ctor_or_dtor and the level panel uses_LevelButton / uses_Ls_grp /
 * callback_of_LevelButton(_ctor_or_dtor) / uses_vtable_OMLink_54/129/130 in 3rdadv32.exe.c:
 *   background ASEQ 20814 (Map.grp) and its palette; Ls.grp's panel ASEQ 14115 at (0, 0);
 *   5 rows (one per area) of 4 LevelButtons (ASEQ 14116..14119, DAT_005143ec) at (305 + 70 * level, 110 + 63 * row);
 *   the row's current level is the disabled button; an OK RPButton (ASEQ 14120 at its registration point);
 *   in practice mode ASEQ 20813 too; the voice 14125 at the start; a press clicks (14106) and restarts a 30 s
 *   alarm that plays the reminder 14126 when it runs out. When the panel goes, each row's choice + 1 is stored in
 *   puzzleLevel[row] (practiceLevel in practice mode). OK fires "goToFirstScene".
 * The LapTrap's level page is the same panel (uses_LevelButton with param_4 = 1): `LevelScene laptrap <z>` has no
 *   background picture, its OK button is ASEQ 14121 and its voice 14128 (the scene's: 14120 and 14125). */
#include "obj.h"
#include "grp.h"
#include "snd.h"
#include "world.h"
#include "common.h"
#include <stdio.h>
#include <string.h>

#define AREAS 5
#define LEVELS 4

typedef struct {
    AnimRes bg, panel, practice;
    Obj *ok, *btn[AREAS][LEVELS];
    int sel[AREAS];
    int voice;
    uint32_t alarm_due;
    int laptrap, z;
} LevelScn;

static int level_off(int row) { return (g_world.in_practice ? 0x32 : 0x28) + row * 2; }

static void draw_first_step(AnimRes *a, uint8_t *fb, const Clip *clip, int x, int y, int ao) {
    if (!a->ok || !a->a.nseqs) return;
    AseqSeq *s = &a->a.seqs[0];
    for (int i = 0; i < s->nsteps; i++)
        if (s->steps[i].cel >= 0) { anim_res_draw_step(a, fb, clip, 0, i, ao ? s->rx : x, ao ? s->ry : y); return; }
}

static void restart_alarm(LevelScn *d) { d->alarm_due = obj_now + 30000; }

static void select_level(LevelScn *d, int row, int col) {
    obj_set(d->btn[row][d->sel[row]], "enabled", 0, NULL, "1");
    obj_set(d->btn[row][col], "enabled", 0, NULL, "0");
    d->sel[row] = col;
}

static void on_child(void *ctx, Obj *child, const char *ev) {
    Obj *o = ctx; LevelScn *d = o->data;
    if (!strcmp(ev, "pressed")) { snd_play(14106, 0, 256); restart_alarm(d); return; }
    if (strcmp(ev, "hit")) return;
    if (child == d->ok) {
        snd_stop(d->voice); d->voice = 0;
        d->alarm_due = 0;
        obj_fire(o, "goToFirstScene");
        return;
    }
    for (int r = 0; r < AREAS; r++)
        for (int c = 0; c < LEVELS; c++)
            if (d->btn[r][c] == child) select_level(d, r, c);
}

static Obj *child(Obj *o, const char *cls, const char *args) {
    Obj *c = obj_new_args(cls, args);
    c->on_event = on_child; c->event_ctx = o;
    if (((LevelScn *)o->data)->z) obj_set_z(c, ((LevelScn *)o->data)->z);
    return c;
}

static int ls_init(Obj *o, int argc, const char **argv) {
    LevelScn *d = o->data;
    d->laptrap = str_ieq(arg_str(argc, argv, 0, ""), "laptrap");
    d->z = arg_int(argc, argv, 1, 0);
    if (d->z) obj_set_z(o, d->z);
    grp_open("Ls.grp");
    if (!d->laptrap) anim_res_load(&d->bg, 20814);
    anim_res_load(&d->panel, 14115);
    if (g_world.in_practice) anim_res_load(&d->practice, 20813);
    if (!d->laptrap) { obj_set_backdrop(NULL, 0, 0, 0, 0); obj_set_palette_res(20814, 20814); }
    o->visible = 1;
    d->ok = child(o, "RPButton", d->laptrap ? "11111 11111 14121" : "11111 11111 14120");
    for (int r = 0; r < AREAS; r++) {
        int lv = rec_i16(level_off(r)) - 1;
        d->sel[r] = lv < 0 ? 0 : lv >= LEVELS ? LEVELS - 1 : lv;
        for (int c = 0; c < LEVELS; c++) {
            char a[64]; snprintf(a, sizeof a, "%d %d %d", 305 + 70 * c, 110 + 63 * r, 14116 + c);
            d->btn[r][c] = child(o, "RPButton", a);
        }
        obj_set(d->btn[r][d->sel[r]], "enabled", 0, NULL, "0");
    }
    d->voice = snd_play(d->laptrap ? 14128 : 14125, 0, 256);   /* 0x3730 / 0x372d */
    restart_alarm(d);
    return 0;
}

static void ls_tick(Obj *o, uint32_t now) {
    LevelScn *d = o->data;
    if (d->alarm_due && (int32_t)(now - d->alarm_due) >= 0) {
        if (!snd_playing(d->voice)) d->voice = snd_play(14126, 0, 256);
        restart_alarm(d);
    }
}

static void ls_draw(Obj *o, uint8_t *fb, const Clip *clip) {
    LevelScn *d = o->data;
    draw_first_step(&d->bg, fb, clip, 0, 0, 1);
    draw_first_step(&d->panel, fb, clip, 0, 0, 0);
    draw_first_step(&d->practice, fb, clip, 0, 0, 1);
}

static void ls_fini(Obj *o) {
    LevelScn *d = o->data;
    for (int r = 0; r < AREAS; r++) rec_set_i16(level_off(r), d->sel[r] + 1);
    snd_stop(d->voice);
    obj_delete(d->ok);
    for (int r = 0; r < AREAS; r++) for (int c = 0; c < LEVELS; c++) obj_delete(d->btn[r][c]);
    anim_res_free(&d->bg); anim_res_free(&d->panel); anim_res_free(&d->practice);
}

const ObjClass CLS_LevelScene = { "LevelScene", sizeof(LevelScn), ls_init, ls_fini, NULL, NULL, NULL, ls_draw, NULL, NULL, NULL, ls_tick };
