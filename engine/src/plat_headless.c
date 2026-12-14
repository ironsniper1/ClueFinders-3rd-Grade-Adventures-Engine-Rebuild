/* Test platform: virtual clock, scripted input, frames saved as PNG.
 * Options: --out <dir>     where frames go (default .)
 *          --input <file>  lines "<ms> move x y" / "<ms> down x y" / "<ms> up x y" / "<ms> key <code>" /
 *                          "<ms> type <text>" (characters, as typed) / "<ms> click x y" (down, then up 100 ms later) /
 *                          "<ms> shot <name>" / "<ms> quit"
 *          --until <ms>    quit at this virtual time (default 5000)
 *          --every <ms>    also save a frame this often */
#include "platform.h"
#include "png.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t t; char cmd[16]; int a, b; char name[64]; } InLine;
static InLine *in; static int nin, pin;
static uint32_t now, until = 5000, every, last_every;
static char outdir[512] = ".";
static int W, H;
static char pending_shot[64];
static int shots;

int plat_init(int argc, char **argv, int w, int h, const char *title) {
    W = w; H = h; (void)title;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--out")) snprintf(outdir, sizeof outdir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--until")) until = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--every")) every = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--input")) {
            FILE *f = fopen(argv[++i], "r");
            if (!f) die("can't open input %s", argv[i]);
            char line[256];
            while (fgets(line, sizeof line, f)) {
                InLine l; memset(&l, 0, sizeof l);
                if (line[0] == '#' || sscanf(line, "%u %15s", &l.t, l.cmd) < 2) continue;
                if (!strcmp(l.cmd, "shot") || !strcmp(l.cmd, "type")) sscanf(line, "%*u %*s %63s", l.name);
                else sscanf(line, "%*u %*s %d %d", &l.a, &l.b);
                if (!strcmp(l.cmd, "type")) {               /* one EV_CHAR per character */
                    for (int k = 0; l.name[k]; k++) { InLine c = l; strcpy(c.cmd, "char"); c.a = (unsigned char)l.name[k]; c.t += (uint32_t)k * 50; in = realloc(in, sizeof(InLine) * (nin + 1)); in[nin++] = c; }
                    continue;
                }
                if (!strcmp(l.cmd, "click")) {              /* down now, up 100 ms later */
                    InLine u = l; strcpy(l.cmd, "down"); strcpy(u.cmd, "up"); u.t += 100;
                    in = realloc(in, sizeof(InLine) * (nin + 2)); in[nin++] = l; in[nin++] = u;
                    continue;
                }
                in = realloc(in, sizeof(InLine) * (nin + 1)); in[nin++] = l;
            }
            fclose(f);
        }
    }
    return 0;
}

void plat_shutdown(void) {}
uint32_t plat_ticks(void) { return now; }
void plat_sleep(int ms) { now += ms > 0 ? (uint32_t)ms : 1; }
int plat_running_headless(void) { return 1; }
void plat_set_cursor_visible(int v) { (void)v; }

int plat_poll(PlatEvent *ev) {
    memset(ev, 0, sizeof *ev);
    static int quit_sent;
    if (now >= until) { if (quit_sent) return 0; quit_sent = 1; ev->type = EV_QUIT; return 1; }
    while (pin < nin && in[pin].t <= now) {
        InLine *l = &in[pin++];
        ev->x = l->a; ev->y = l->b; ev->button = 1;
        if (!strcmp(l->cmd, "move")) ev->type = EV_MOUSE_MOVE;
        else if (!strcmp(l->cmd, "down")) ev->type = EV_MOUSE_DOWN;
        else if (!strcmp(l->cmd, "up")) ev->type = EV_MOUSE_UP;
        else if (!strcmp(l->cmd, "key")) { ev->type = EV_KEY_DOWN; ev->key = l->a; }
        else if (!strcmp(l->cmd, "char")) { ev->type = EV_CHAR; ev->key = l->a; }
        else if (!strcmp(l->cmd, "quit")) ev->type = EV_QUIT;
        else if (!strcmp(l->cmd, "shot")) { snprintf(pending_shot, sizeof pending_shot, "%s", l->name); continue; }
        else continue;
        return 1;
    }
    return 0;
}

void plat_present(const uint8_t *fb, const uint8_t pal[768]) {
    char path[700];
    if (pending_shot[0]) {
        snprintf(path, sizeof path, "%s/%s.png", outdir, pending_shot);
        png_write8(path, W, H, fb, W, pal);
        log_msg("shot %s at %u ms", path, now);
        pending_shot[0] = 0; shots++;
    }
    if (every && now - last_every >= every) {
        last_every = now;
        snprintf(path, sizeof path, "%s/frame_%06u.png", outdir, now);
        png_write8(path, W, H, fb, W, pal);
    }
}

int plat_audio_start(int rate, AudioCallback cb, void *user) { (void)rate; (void)cb; (void)user; return 0; }
void plat_audio_lock(int lock) { (void)lock; }
