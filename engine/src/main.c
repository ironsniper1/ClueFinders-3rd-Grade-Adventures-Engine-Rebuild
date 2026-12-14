/* CF3 engine entry point.
 *   cf3 [--data <disc root>] [--save <folder>] [--script <name>] [headless options]   runs the game
 *   cf3 --view [--grp Signin.grp] [--aseq 700] [--seq 0]                              shows one animation
 *   cf3 --mpstest | --disasm <script>                                                 script checks
 *   cf3 --smktest <movie.smk> <ref.txt>                                               movie decoder check
 * The disc root is the folder that holds Assets\ (default: searched from the current folder upwards).
 * Like startup_Main it starts with WS401.mps (the opening movies, then the sign-in screen); --script picks another. */
#include "common.h"
#include "grp.h"
#include "aseq.h"
#include "platform.h"
#include "mps.h"
#include "obj.h"
#include "ttf.h"
#include "snd.h"
#include "world.h"
#include "smk.h"
#include "dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t fb[SCREEN_W * SCREEN_H];
char g_save_dir[1024] = ".";
char g_movie_dir[1024] = ".";

static int has_assets(const char *root) {
    char p[1200], a[1200];
    snprintf(a, sizeof a, "%s", root);
    return find_file_ci(a, "Assets", p, sizeof p);
}

/* --mpstest: load every script in the index; each must parse to its exact end */
static int mps_test(void) {
    static char names[256][64];
    int n = mps_index_names(names, 256), ok = 0;
    static Script s;
    for (int i = 0; i < n; i++) {
        if (mps_load(&s, names[i]) == 0) ok++;
        else log_msg("FAILED %s", names[i]);
    }
    log_msg("mpstest: %d of %d scripts loaded", ok, n);
    mps_free(&s);
    return ok == n ? 0 : 1;
}

/* --smktest <movie.smk> <ref.txt>: decodes every frame and compares pixels and palette with the CRCs that
 * _decomp/tools/SmackRef.ps1 recorded from the game's own Smackw32.dll ("frame crcPixels crcPalette" per line) */
static int smk_test(const char *movie, const char *ref) {
    Smk *s = smk_open(movie);
    if (!s) { log_msg("smktest: can't open %s", movie); return 1; }
    FILE *f = fopen(ref, "r");
    if (!f) { log_msg("smktest: can't open %s", ref); smk_close(s); return 1; }
    int n = 0, bad = 0; unsigned fr, cp, cl; char line[128];
    while (fgets(line, sizeof line, f) && sscanf(line, "%u %x %x", &fr, &cp, &cl) == 3) {
        if (smk_decode(s, (int)fr)) { log_msg("smktest: frame %u failed to decode", fr); bad++; break; }
        uint32_t p = smk_crc32(s->pixels, (size_t)s->w * (size_t)s->h), q = smk_crc32(s->pal, 768);
        if (p != cp || q != cl) { if (bad < 5) log_msg("smktest: frame %u differs (pixels %08x/%08x palette %08x/%08x)", fr, p, cp, q, cl); bad++; }
        n++;
    }
    fclose(f);
    log_msg("smktest: %s %dx%d, %d frames, %.2f ms/frame, audio %d Hz %d-bit x%d (%u bytes): %d of %d frames match",
            movie, s->w, s->h, s->frames, s->ms_per_frame, s->audio_hz, s->audio_bits, s->audio_channels, s->audio_bytes, n - bad, n);
    smk_close(s);
    return bad || !n ? 1 : 0;
}

/* the game: scripts, objects, input, drawing, sound */
static int run_game(int argc, char **argv, const char *first) {
    static Script s;
    if (plat_init(argc, argv, SCREEN_W, SCREEN_H, "ClueFinders 3rd Grade") != 0) die("can't open the display");
    snd_init();
    world_open();
    grp_open("CURSORS.RSC");
    obj_attach(&s);
    char next[64]; snprintf(next, sizeof next, "%s", first);
    int loads = 0, report = 0;
    uint32_t last = plat_ticks();
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--report")) report = 1;
        if (!strcmp(argv[i], "--player") && i + 1 < argc) world_set_player(argv[i + 1]);   /* sign in (testing a scene directly) */
    }
    for (;;) {
        if (next[0]) {
            int ok = mps_load(&s, next) == 0;   /* releases the old script's variables (and their objects) first */
            obj_clear_all();                    /* then whatever is left of the old scene */
            if (!ok) break;
            world_script_loaded(next);
            log_msg("scene %d: %s", ++loads, next);
            next[0] = 0;
        }
        PlatEvent ev; int stop = 0, input = 0;
        while (plat_poll(&ev)) {
            if (ev.type == EV_QUIT) stop = 1;
            else { input = 1; obj_input(ev.type, ev.x, ev.y, ev.key); }
        }
        if (stop || s.quit || obj_quit_requested()) break;
        uint32_t now = plat_ticks();
        snd_advance(now - last); last = now;
        obj_update(now);
        if (!obj_modal()) mps_tick(&s, now, input);     /* a dialog holds the script's timers too */
        if (!s.pending[0]) mps_run_slice(&s, now, 100);
        if (s.pending[0]) {
            log_msg("script %s -> %s (%s)", s.name, s.pending, s.push_scene ? "call" : "relay");
            snprintf(next, sizeof next, "%s", s.pending);
            continue;
        }
        memset(fb, 0, sizeof fb);
        obj_render(fb);
        plat_present(fb, obj_palette());
        plat_sleep(15);
    }
    log_msg("stopped in %s at pc %d", s.name, s.pc);
    if (report) obj_report();
    obj_clear_all();
    snd_stop_all();
    plat_shutdown();
    return 0;
}

/* --view: plays one ASEQ (the milestone 1 viewer) */
static int view(int argc, char **argv, const char *grpname, int aseq_id, int seq) {
    if (grp_open("WsCommon.grp") < 0 || grp_open(grpname) < 0) die("can't open the resource groups");
    AnimRes a;
    if (anim_res_load(&a, (uint32_t)aseq_id) != 0) die("ASEQ %d not found", aseq_id);
    if (seq >= a.a.nseqs) seq = 0;
    obj_set_palette_res((uint32_t)aseq_id, (uint32_t)aseq_id);
    if (plat_init(argc, argv, SCREEN_W, SCREEN_H, "ClueFinders 3rd Grade") != 0) die("can't open the display");
    Clip clip = { 0, 0, SCREEN_W, SCREEN_H };
    AseqSeq *s = &a.a.seqs[seq];
    int step = 0; uint32_t next = 0;
    for (;;) {
        PlatEvent ev; int stop = 0;
        while (plat_poll(&ev)) if (ev.type == EV_QUIT || (ev.type == EV_KEY_DOWN && ev.key == KEY_ESC)) stop = 1;
        if (stop) break;
        uint32_t now = plat_ticks();
        if (now >= next && s->nsteps) {
            int guard = s->nsteps + 1;
            do { step++; if (step >= s->nsteps || s->steps[step].cel == -2) step = 0; if (s->steps[step].cel == -1) { step = 0; break; } } while (s->steps[step].cel < 0 && --guard);
            next = now + 1000u / (a.a.fps ? a.a.fps : 8);
        }
        memset(fb, 0, sizeof fb);
        anim_res_draw_step(&a, fb, &clip, seq, step, s->rx, s->ry);
        plat_present(fb, obj_palette());
        plat_sleep(15);
    }
    plat_shutdown();
    return 0;
}

int main(int argc, char **argv) {
    const char *data = NULL, *grpname = "Signin.grp", *first = "WS401.mps";
    int aseq_id = 700, seq = 0, do_view = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--view")) do_view = 1;
        else if (i + 1 >= argc) continue;
        else if (!strcmp(argv[i], "--data")) data = argv[++i];
        else if (!strcmp(argv[i], "--save")) snprintf(g_save_dir, sizeof g_save_dir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--script")) first = argv[++i];
        else if (!strcmp(argv[i], "--grp")) grpname = argv[++i];
        else if (!strcmp(argv[i], "--aseq")) aseq_id = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seq")) seq = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--prefer")) grp_prefer((uint32_t)atoi(argv[++i]), 1);   /* debugging: a nested group to prefer */
    }
    static char root[1024];
    if (data) snprintf(root, sizeof root, "%s", data);
    else {
        const char *cands[] = { ".", "..", "../..", "../../..", "../../../.." };
        for (size_t i = 0; i < sizeof cands / sizeof *cands; i++) if (has_assets(cands[i])) { snprintf(root, sizeof root, "%s", cands[i]); break; }
        if (!root[0]) die("can't find the game data (a folder with Assets\\); pass --data <folder>");
    }
    char assets[1200], inst[1200], fonts[1300];
    if (!find_file_ci(root, "Assets", assets, sizeof assets)) die("no Assets folder in %s", root);
    grp_set_dir(assets);
    int have_inst = find_file_ci(root, "95instal", inst, sizeof inst);
    if (have_inst && find_file_ci(inst, "Fonts", fonts, sizeof fonts)) ttf_set_dir(fonts);
    else log_msg("no 95instal\\Fonts folder in %s: text won't be drawn", root);
    char exe[1400];                                     /* the dialogs' templates and pictures */
    if (have_inst && find_file_ci(inst, "3rdadv32.exe", exe, sizeof exe)) dlg_set_exe(exe);
    else log_msg("no 95instal\\3rdadv32.exe in %s: dialogs won't be shown", root);
    if (!find_file_ci(root, "Movies", g_movie_dir, sizeof g_movie_dir)) log_msg("no Movies folder in %s: movies won't play", root);
    world_set_dir(g_save_dir);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--smktest") && i + 2 < argc) return smk_test(argv[i + 1], argv[i + 2]);
        if (!strcmp(argv[i], "--mpstest")) return mps_test();
        if (!strcmp(argv[i], "--aseqinfo") && i + 2 < argc) {   /* --aseqinfo <group> <id>...: sequences and steps */
            if (grp_open(argv[i + 1]) < 0) return 1;
            for (int k = i + 2; k < argc && argv[k][0] != '-'; k++) {
                AnimRes a;
                if (anim_res_load(&a, (uint32_t)atoi(argv[k])) != 0) { printf("ASEQ %s: not found\n", argv[k]); continue; }
                printf("ASEQ %s: %d seqs, %d cels, %d fps\n", argv[k], a.a.nseqs, a.a.ncels, a.a.fps);
                for (int q = 0; q < a.a.nseqs; q++) {
                    AseqSeq *s = &a.a.seqs[q];
                    printf("  seq %d reg (%d,%d) flags %d:", q, s->rx, s->ry, s->flags);
                    for (int t = 0; t < s->nsteps; t++) {
                        int c = s->steps[t].cel;
                        if (c >= 0) printf(" %d[%dx%d@%d,%d]", c, a.a.cels[c].w, a.a.cels[c].h, s->steps[t].x, s->steps[t].y);
                        else printf(" (%d%s%u)", c, c == -101 ? " " : "", c == -101 ? s->steps[t].extra : 0u);
                    }
                    printf("\n");
                }
                anim_res_free(&a);
            }
            return 0;
        }
        if (!strcmp(argv[i], "--disasm") && i + 1 < argc) { static Script s; if (mps_load(&s, argv[i + 1])) return 1; mps_disasm(&s, 0, s.ncode); return 0; }
    }
    if (do_view) return view(argc, argv, grpname, aseq_id, seq);
    return run_game(argc, argv, first);
}
