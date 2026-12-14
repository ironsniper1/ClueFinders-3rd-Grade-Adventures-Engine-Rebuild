/* EndingScene: the last screen (Ending.grp). The picture (ASEQ 20808) with two buttons: 20809 ends the game, 20810
 * plays on (the scene's goForward). The background sound stops and one of three tunes (WAVE 14100..14102) plays;
 * a button clicked animates with its sound (14117), and when both the animation and the sound are done the game
 * quits or goes forward. Rebuilt from 3rdadv32.exe.c: EndingScene::ctor_or_dtor, callback_of_EndingScene_ctor_or_dtor
 * and call_script_start (the two clicks), uses_goForward_7 / 8 (the sound and the animation done), the destructor. */
#include "mg.h"
#include "common.h"
#include "grp.h"
#include "snd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void music_stop_current(void);

typedef struct {
    Obj *self, *scene, *btn[2];
    int chosen, anim_done, snd_due_set, tune, clicked;
    uint32_t snd_due;
} End;
static End *g_end;

static void finish(End *d) {   /* uses_goForward_7 / 8: both done */
    if (!d->anim_done || !d->snd_due_set || (int32_t)(obj_now - d->snd_due) < 0) return;
    d->snd_due_set = 0;
    if (d->chosen == 0) obj_quit();
    else obj_fire(d->self, "goForward");
}
static void anim_done(void *c) { (void)c; if (g_end) g_end->anim_done = 1; }
static void btn_click(void *ctx, Obj *o, int x, int y) {
    End *d = ctx; (void)x; (void)y;
    if (d->clicked) return;
    d->clicked = 1;
    d->chosen = o == d->btn[1];
    mg_play(o, anim_done, NULL);
    snd_play(0x3725, 0, 256);
    d->snd_due = obj_now + snd_length_ms(0x3725);
    d->snd_due_set = 1;
}
static void end_tick(Obj *o, uint32_t now) { End *d = o->data; (void)now; if (d->clicked) finish(d); }
static void on_scene(void *ctx, Obj *o, const char *ev) {
    End *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) obj_fire(d->self, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) obj_fire(d->self, "gotoMapScene");
}

static int end_init(Obj *o, int argc, const char **argv) {
    End *d = o->data; (void)argc; (void)argv;
    d->self = o; g_end = d;
    grp_open("Ending.grp");
    d->scene = obj_new_args("RScene", "20808");
    if (!d->scene) { log_msg("EndingScene: no RScene"); return -1; }
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);
    for (int i = 0; i < 2; i++) {
        d->btn[i] = mg_sprite(0x5149 + i, AO_COORDS, AO_COORDS, 1);
        mg_pic(d->btn[i], 0);
        mg_on_click(d->btn[i], btn_click, d, NULL);
        mg_cursor(d->btn[i], 0x785);
    }
    music_stop_current();
    d->tune = snd_play((uint32_t)(14100 + rand() % 3), 0, 256);
    o->visible = 1;
    return 0;
}
static void end_fini(Obj *o) {
    End *d = o->data;
    if (d->tune) snd_stop(d->tune);
    if (g_end == d) g_end = NULL;
    for (int i = 0; i < 2; i++) if (d->btn[i]) obj_delete(d->btn[i]);
    if (d->scene) obj_delete(d->scene);
}
static int end_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    End *d = o->data;
    return d->scene ? obj_get(d->scene, p, argc, argv, out, outsz) : 0;
}
const ObjClass CLS_EndingScene = { "EndingScene", sizeof(End), end_init, end_fini, NULL, end_get, NULL, NULL, NULL, NULL, NULL, end_tick };
