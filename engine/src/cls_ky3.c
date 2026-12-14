/* KY3Scene: the locked door. The two keys from KY1 and KY2 are dragged out of the toolkit (its fourth pouch) onto
 * the door; with both in, MVKY3x.smk shows them joined into one, and that key is dragged to the lock: the door
 * opens (ASEQ 0x4459), MV501a.smk plays, and the game goes on to WS501. Rebuilt from 3rdadv32.exe.c:
 * KY3Scene::ctor_or_dtor, part_of_KY3Scene_ctor_or_dtor(_2) (as left), uses_vtable_Action_3 (the intro),
 * KY3Scene::vf15 (a key dropped), uses_MV501a_smk (the joined key let go), KY3HideKeyAction, uses_goForward_2,
 * uses_vtable_Action_4 / 5 (the two characters), KY3Scene::vf20 (the help screen's dialogue), the destructor.
 *
 * Kept in the player record: i32 the scene has been seen at 0x94E, i32 the first key in at 0x952, the second at 0x956. */
#include "mg.h"
#include "common.h"
#include "grp.h"
#include "snd.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void scene_tool_drop_hook(int (*fn)(void *ctx, int type, int x, int y), void *ctx);
void scene_toolkit_close(void);

enum { R_SEEN = 0x94E, R_KEY1 = 0x952, R_KEY2 = 0x956 };
static const int LOCK[4] = { 0x158, 0xac, 0x1a1, 0xf3 };

typedef struct {
    Obj *self, *scene, *a, *b, *lt, *key1, *key2, *key, *bgs, *spot_kit, *spot_help;
    int k1, k2, ta, tb, leaving, held, kx, ky, gx, gy;
    int hum;
} K3;

static void del(Obj **o) { if (*o) { obj_delete(*o); *o = NULL; } }
static void say_to(Obj *seq, Obj *who, int wave) { if (wave > 0) mg_seq_add(seq, mg_speech(who, wave)); }
static void run(K3 *d, Obj *a) {
    if (!a) return;
    char r[16]; snprintf(r, sizeof r, "#%d", a->id);
    const char *argv[1] = { r };
    obj_play(d->scene, "addToQueueBack", 1, argv, 0);
    obj_delete(a);
    obj_play(d->scene, "startQueue", 0, NULL, 0);
}
static int nkeys(K3 *d) { return (d->k1 != 0) + (d->k2 != 0); }
static void hum_on(K3 *d) { if (!d->hum) d->hum = snd_play(0x4448, 0, 256); }
static void hum_off(K3 *d) { if (d->hum) { snd_stop(d->hum); d->hum = 0; } }

/* ---- a key dropped (KY3Scene::vf15) */
static void do_close_kit(void *c) { (void)c; scene_toolkit_close(); }
static void joined(void *c) { K3 *d = c; mg_show(d->key1, 0); mg_show(d->key2, 0); mg_pic(d->key, 0); }
static int tool_drop(void *ctx, int type, int x, int y) {
    K3 *d = ctx; (void)x; (void)y;
    if (d->leaving || !scene_click_allowed() || (type != 15 && type != 16)) return 0;
    if ((type == 15 && d->k1) || (type == 16 && d->k2)) return 0;
    if (type == 15) { d->k1 = 1; mg_pic(d->key1, 0); }
    else { d->k2 = 1; mg_pic(d->key2, 0); }
    hum_on(d);
    Obj *seq = mg_seq(mg_sound(0x444a), NULL);
    if (nkeys(d) < 2) {
        say_to(seq, d->b, 0x446f);
        say_to(seq, d->a, 0x446a);
        mg_seq_add(seq, mg_sound(0x446b));
        say_to(seq, d->a, 0x4470);
    } else {
        mg_seq_add(seq, mg_now(do_close_kit, d));
        mg_seq_add(seq, mg_movie("MVKY3x.smk"));
        mg_seq_add(seq, mg_now(joined, d));
        say_to(seq, d->a, 0x446e);
    }
    run(d, seq);
    return 1;
}

/* ---- the joined key dragged to the lock (uses_MV501a_smk) */
static void hide_key(void *c) { K3 *d = c; mg_show(d->key, 0); hum_off(d); }   /* KY3HideKeyAction */
static void do_forward(void *c) {   /* uses_goForward_2 */
    K3 *d = c;
    if (d->bgs) obj_play(d->bgs, "stop", 0, NULL, 0);
    g_world.prior_scene = 0x443e;
    obj_fire(d->self, "goForward");
}
static void key_press(void *ctx, Obj *o, int x, int y) {
    K3 *d = ctx; (void)o;
    if (d->leaving || !scene_click_allowed()) return;
    AnimPlayer *p = mg_ap(d->key);
    if (!p) return;
    d->held = 1; d->gx = x - p->x; d->gy = y - p->y;
    mg_cursor(d->key, 0x788);
    obj_set_z(d->key, 1000);
}
static void key_drag(void *ctx, Obj *o, int x, int y) { K3 *d = ctx; (void)o; if (d->held) mg_place(d->key, x - d->gx, y - d->gy); }
static void key_release(void *ctx, Obj *o, int x, int y) {
    K3 *d = ctx; (void)o;
    if (!d->held) return;
    d->held = 0;
    mg_cursor(d->key, 0x787);
    obj_set_z(d->key, 3);
    int r[4], in = x >= LOCK[0] && x < LOCK[2] && y >= LOCK[1] && y < LOCK[3];
    if (!in && mg_rect(d->key, r)) in = r[0] < LOCK[2] && r[2] > LOCK[0] && r[1] < LOCK[3] && r[3] > LOCK[1];
    if (!in || d->leaving) {
        mg_place(d->key, d->kx, d->ky);
        run(d, mg_seq(mg_sound(0x444a), NULL));
        return;
    }
    d->leaving = 1;
    Obj *mv = mg_movie("MV501a.smk");
    if (mv) obj_set(mv, "warnOnInterrupt", 0, NULL, "0");
    run(d, mg_noint(mg_seq(mg_now(hide_key, d), mg_anim_act(0x4459, 1, 0x444c), mv, mg_now(do_forward, d), NULL)));
}

/* ---- the characters and the help screen */
static void do_laptrap(void *c) { K3 *d = c; const char *argv[1] = { "15" }; obj_play(d->scene, "openLaptrap", 1, argv, 0); }
static void on_char(void *ctx, Obj *o, const char *ev) {
    K3 *d = ctx;
    if (strcmp(ev, "clicked") || d->leaving || !scene_click_allowed()) return;
    Obj *seq = mg_seq(NULL);
    int n = nkeys(d);
    if (o == d->lt) { mg_seq_add(seq, mg_char_anim(d->lt, 0x4456)); mg_seq_add(seq, mg_now(do_laptrap, d)); }
    else if (o == d->a) { say_to(seq, o, 0x4472 + 4 * n + 2 * d->ta); d->ta = !d->ta; }
    else if (o == d->b) { say_to(seq, o, 0x4473 + 4 * n + 2 * d->tb); d->tb = !d->tb; }
    run(d, seq);
}
static void help_hit(void *ctx, Obj *o, const char *ev) {   /* KY3Scene::vf20 */
    K3 *d = ctx; (void)o;
    if (strcmp(ev, "hit") || d->leaving || !scene_click_allowed()) return;
    Obj *l, *r;
    Obj *seq = mg_help_open(d->b, 0x4457, &l, &r);
    int n = nkeys(d);
    say_to(seq, n == 1 ? l : r, 0x447e + n);
    mg_help_close(seq);
    run(d, mg_noint(seq));
}
static void kit_hit(void *ctx, Obj *o, const char *ev) { K3 *d = ctx; (void)o; if (!strcmp(ev, "hit") && !d->leaving) { const char *kv[2] = { "10", "3" }; obj_play(d->scene, "toggleToolkit", 2, kv, 0); }; }
static void on_scene(void *ctx, Obj *o, const char *ev) {
    K3 *d = ctx; (void)o;
    if (!strcmp(ev, "goToSignin")) obj_fire(d->self, "gotoSignIn");
    else if (!strcmp(ev, "goToMapScene")) obj_fire(d->self, "gotoMapScene");
}

/* ---- making the scene */
static Obj *spot(int x1, int y1, int x2, int y2, int z, void (*fn)(void *, Obj *, const char *), K3 *d) {
    char a[64]; snprintf(a, sizeof a, "%d %d %d %d %d", x1, y1, x2, y2, z);
    Obj *s = obj_new_args("RCHotSpot", a);
    if (s) { s->on_event = fn; s->event_ctx = d; }
    return s;
}
static Obj *character(K3 *d, int set, int head, int body, int arms, int cursor) {
    Obj *c = mg_char(set, 2);
    if (!c) return NULL;
    if (head) mg_char_layer(c, "setHead", head);
    if (body) mg_char_layer(c, "setBody", body);
    if (arms) mg_char_layer(c, "setArms", arms);
    c->cursor = cursor; c->on_event = on_char; c->event_ctx = d;
    return c;
}

static int k3_init(Obj *o, int argc, const char **argv) {
    K3 *d = o->data; (void)argc; (void)argv;
    d->self = o;
    grp_open("WSCommon.grp"); grp_open("KY3.grp");
    d->bgs = obj_new_args("RBackgroundSound", "1908");
    if (d->bgs) obj_play(d->bgs, "start", 0, NULL, 0);
    g_world.current_scene = 0x443e;
    rec_set_i16(0x960 + 2 * 0x69, 1);
    if (rec_i32(R_SEEN)) { d->k1 = rec_i32(R_KEY1) != 0; d->k2 = rec_i32(R_KEY2) != 0; }

    d->scene = obj_new_args("RScene", "17470");
    if (!d->scene) { log_msg("%s: no RScene", o->cls->name); return -1; }
    d->scene->on_event = on_scene; d->scene->event_ctx = d;
    obj_play(d->scene, "start", 0, NULL, 0);

    d->a = character(d, 0x4443, 0x444b, 0x4450, 0x4454, 0x785);
    d->b = character(d, 0x4444, 0x444a, 0x4451, 0x4455, 0x785);
    mg_char_add_anim(d->b, 0x4457);
    d->lt = character(d, 0x4446, 0, 0, 0, 0x786);
    mg_char_add_anim(d->lt, 0x4456);

    d->key1 = mg_sprite(0x4441, AO_COORDS, AO_COORDS, 3);
    d->key2 = mg_sprite(0x4440, AO_COORDS, AO_COORDS, 3);
    d->key = mg_sprite(0x4442, AO_COORDS, AO_COORDS, 3);
    { AnimPlayer *p = mg_ap(d->key); d->kx = p ? p->x : 0; d->ky = p ? p->y : 0; }
    mg_on_press(d->key, key_press, d);
    mg_on_drag(d->key, key_drag, key_release, d);
    mg_cursor(d->key, 0x787);
    if (d->k1 && d->k2) mg_pic(d->key, 0);
    else if (d->k1) mg_pic(d->key1, 0);
    else if (d->k2) mg_pic(d->key2, 0);
    if (d->k1 || d->k2) hum_on(d);

    d->spot_kit = spot(0xd7, 0x1a1, 0x122, 0x1e0, 4, kit_hit, d);
    char rf[16];
    snprintf(rf, sizeof rf, "#%d", d->a ? d->a->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitCharacter", 1, v, 0); }
    { const char *v[1] = { "17496" }; obj_play(d->scene, "setToolkitLightAnim", 1, v, 0); }
    snprintf(rf, sizeof rf, "#%d", d->spot_kit ? d->spot_kit->id : 0);
    { const char *v[1] = { rf }; obj_play(d->scene, "setToolkitHotspot", 1, v, 0); }
    { const char *v[1] = { "10" }; obj_play(d->scene, "setToolkitZ", 1, v, 0); }
    scene_tool_drop_hook(tool_drop, d);
    d->spot_help = spot(0x1a7, 0x16a, 0x1de, 0x1bb, 4, help_hit, d);

    Obj *seq = mg_seq(NULL);   /* uses_vtable_Action_3 */
    if (!d->k1 && !d->k2) { say_to(seq, d->a, 0x4466); say_to(seq, d->b, 0x4467); say_to(seq, d->a, 0x4468); }
    else if (!d->k1 || !d->k2) { say_to(seq, d->b, 0x4469); say_to(seq, d->a, 0x446a); mg_seq_add(seq, mg_sound(0x446b)); say_to(seq, d->b, 0x446c); }
    else { say_to(seq, d->b, 0x446d); say_to(seq, d->a, 0x446e); }
    run(d, seq);
    o->visible = 1;
    return 0;
}
static void k3_fini(Obj *o) {   /* call_Unable_open_player_data_file */
    K3 *d = o->data;
    mg_help_kill();
    scene_tool_drop_hook(NULL, NULL);
    hum_off(d);
    rec_set_i32(R_SEEN, 1); rec_set_i32(R_KEY1, d->k1); rec_set_i32(R_KEY2, d->k2);
    world_write();
    Obj **all[] = { &d->a, &d->b, &d->lt, &d->key1, &d->key2, &d->key, &d->spot_kit, &d->spot_help, &d->bgs, &d->scene };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) del(all[i]);
}
/* KY3.mps sets goBack to exitBack, which it never defines: no way back, as in the original */
static int k3_set(Obj *o, const char *p, int argc, const char **argv, const char *v) { (void)o; (void)argc; (void)argv; (void)v; return !strcmp(p, "goBack"); }
static int k3_get(Obj *o, const char *p, int argc, const char **argv, char *out, int outsz) {
    K3 *d = o->data;
    return d->scene ? obj_get(d->scene, p, argc, argv, out, outsz) : 0;
}
const ObjClass CLS_KY3Scene = { "KY3Scene", sizeof(K3), k3_init, k3_fini, k3_set, k3_get, NULL, NULL, NULL, NULL, NULL, NULL };
