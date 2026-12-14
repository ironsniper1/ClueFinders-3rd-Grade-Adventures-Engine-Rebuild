#include "grp.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILES 64

typedef struct {
    char name[64];
    uint8_t *buf;
    size_t size;
    Res *res;
    int nres, cap;
    int open;
    int order;              /* higher = opened later */
} GrpFile;

static GrpFile files[MAX_FILES];
static int nfiles, order_counter;
static char assets[1024] = "Assets";

void grp_set_dir(const char *dir) { snprintf(assets, sizeof assets, "%s", dir); }

static void add_res(GrpFile *g, Res r) {
    if (g->nres == g->cap) { g->cap = g->cap ? g->cap * 2 : 256; g->res = realloc(g->res, sizeof(Res) * g->cap); if (!g->res) die("oom"); }
    g->res[g->nres++] = r;
}

static void index_group(GrpFile *g, int fi, size_t base, size_t len, uint32_t group) {
    if (base + 16 > g->size || memcmp(g->buf + base, "RGrp", 4) != 0) { log_msg("grp: %s: no RGrp at %zu", g->name, base); return; }
    const uint8_t *b = g->buf + base;
    uint32_t n = be32(b + 8), dir = be32(b + 12);
    for (uint32_t i = 0; i < n; i++) {
        size_t e = base + dir + 16 * (size_t)i;
        if (e + 16 > g->size) break;
        Res r;
        r.type = be32(g->buf + e);
        r.id = be32(g->buf + e + 4);
        r.size = be32(g->buf + e + 8);
        size_t off = base + be32(g->buf + e + 12);
        if (off + r.size > g->size) { log_msg("grp: %s: entry %u out of range", g->name, i); continue; }
        r.data = g->buf + off;
        r.file = fi;
        r.group = group;
        if (r.type == FOURCC('R', 'G', 'r', 'p')) index_group(g, fi, off, r.size, r.id);
        else add_res(g, r);
    }
    (void)len;
}

/* CURSORS.RSC is a 16-bit Windows DLL (NE): its resources are typed by name ("ASEQ", "RRGB") with integer ids.
 * NE header + 0x24: resource table = u16 align shift | { u16 type, u16 count, u32 0, count x { u16 offset, u16 length
 * (in 1 << shift units), u16 flags, u16 id, u32 0 } } ... type 0. A type or id with bit 15 clear names a string. */
static void index_ne(GrpFile *g, int fi) {
    if (g->size < 0x40) return;
    size_t ne = le32(g->buf + 0x3c);
    if (ne + 0x40 > g->size || memcmp(g->buf + ne, "NE", 2)) { log_msg("grp: %s: not an NE file", g->name); return; }
    size_t rt = ne + le16(g->buf + ne + 0x24), p = rt + 2;
    int shift = le16(g->buf + rt);
    /* the name table (type 15): { u16 len, u16 type, u16 id, char name[] } names integer types, e.g. 0xFF01 "ASEQ" */
    struct { unsigned type; uint32_t fourcc; } names[16]; int nnames = 0;
    for (size_t q = p; q + 8 <= g->size;) {
        unsigned type = le16(g->buf + q), count = le16(g->buf + q + 2);
        if (!type) break;
        if (type == 0x800f && count) {
            size_t off = (size_t)le16(g->buf + q + 8) << shift, end = off + ((size_t)le16(g->buf + q + 10) << shift);
            while (off + 6 < end && end <= g->size && nnames < 16) {
                unsigned len = le16(g->buf + off);
                if (len < 7) break;
                const char *n = (const char *)g->buf + off + 6;
                char t[5] = "    ";
                for (int i = 0; i < 4 && n[i]; i++) t[i] = n[i];
                names[nnames].type = le16(g->buf + off + 2);
                names[nnames].fourcc = FOURCC(t[0], t[1], t[2], t[3]);
                int dup = 0;
                for (int i = 0; i < nnames; i++) if (names[i].type == names[nnames].type) dup = 1;
                if (!dup) nnames++;
                off += len;
            }
        }
        q += 8 + 12 * (size_t)count;
    }
    while (p + 8 <= g->size) {
        unsigned type = le16(g->buf + p), count = le16(g->buf + p + 2);
        if (!type) break;
        uint32_t fourcc = 0;
        for (int i = 0; i < nnames; i++) if (names[i].type == type) fourcc = names[i].fourcc;
        if (!(type & 0x8000) && rt + type < g->size) {
            const uint8_t *s = g->buf + rt + type; int n = s[0];
            char t[5] = "    ";
            for (int i = 0; i < n && i < 4; i++) t[i] = (char)s[1 + i];
            fourcc = FOURCC(t[0], t[1], t[2], t[3]);
        }
        p += 8;
        for (unsigned i = 0; i < count && p + 12 <= g->size; i++, p += 12) {
            size_t off = (size_t)le16(g->buf + p) << shift, len = (size_t)le16(g->buf + p + 2) << shift;
            unsigned id = le16(g->buf + p + 6);
            if (!fourcc || !(id & 0x8000) || off + len > g->size) continue;
            Res r = { fourcc, id & 0x7fff, g->buf + off, (uint32_t)len, fi, 0 };
            add_res(g, r);
        }
    }
}

int grp_open(const char *name) {
    for (int i = 0; i < nfiles; i++)
        if (files[i].open && str_ieq(files[i].name, name)) { files[i].order = ++order_counter; return i; }
    char path[1200];
    if (!find_file_ci(assets, name, path, sizeof path)) { log_msg("grp: %s not found in %s", name, assets); return -1; }
    int fi = -1;
    for (int i = 0; i < nfiles; i++) if (!files[i].open) { fi = i; break; }
    if (fi < 0) { if (nfiles == MAX_FILES) die("too many group files"); fi = nfiles++; }
    GrpFile *g = &files[fi];
    memset(g, 0, sizeof *g);
    snprintf(g->name, sizeof g->name, "%s", name);
    g->buf = read_file(path, &g->size);
    if (!g->buf) { log_msg("grp: can't read %s", path); return -1; }
    g->open = 1;
    g->order = ++order_counter;
    if (g->size >= 2 && !memcmp(g->buf, "MZ", 2)) index_ne(g, fi);
    else index_group(g, fi, 0, g->size, 0);
    log_msg("grp: opened %s (%d resources)", name, g->nres);
    return fi;
}

void grp_close(int fi) {
    if (fi < 0 || fi >= nfiles || !files[fi].open) return;
    free(files[fi].buf); free(files[fi].res);
    memset(&files[fi], 0, sizeof files[fi]);
}

static uint32_t preferred[8]; static int npreferred;
void grp_prefer(uint32_t group, int on) {
    for (int i = 0; i < npreferred; i++) if (preferred[i] == group) { if (!on) preferred[i] = preferred[--npreferred]; return; }
    if (on && npreferred < 8) preferred[npreferred++] = group;
}
static int is_preferred(uint32_t group) { for (int i = 0; i < npreferred; i++) if (preferred[i] == group) return 1; return 0; }

const Res *grp_find_in(int fi, uint32_t type, uint32_t id) {
    if (fi < 0 || fi >= nfiles || !files[fi].open) return NULL;
    GrpFile *g = &files[fi];
    const Res *first = NULL;
    for (int i = 0; i < g->nres; i++)
        if (g->res[i].type == type && g->res[i].id == id) {
            if (!npreferred || is_preferred(g->res[i].group)) return &g->res[i];
            if (!first) first = &g->res[i];
        }
    return first;
}

/* files sorted newest first */
static int by_order(int *idx) {
    int n = 0;
    for (int i = 0; i < nfiles; i++) if (files[i].open) idx[n++] = i;
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && files[idx[j]].order > files[idx[j - 1]].order; j--) { int t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
    return n;
}

const Res *grp_find(uint32_t type, uint32_t id) {
    int idx[MAX_FILES], n = by_order(idx);
    for (int k = 0; k < n; k++) { const Res *r = grp_find_in(idx[k], type, id); if (r) return r; }
    return NULL;
}

const Res *grp_first_in_group(uint32_t type, uint32_t group) {
    int idx[MAX_FILES], n = by_order(idx);
    const Res *best = NULL;
    for (int k = 0; k < n; k++) {
        GrpFile *g = &files[idx[k]];
        for (int i = 0; i < g->nres; i++)
            if (g->res[i].type == type && g->res[i].group == group && (!best || g->res[i].id < best->id)) best = &g->res[i];
        if (best) return best;
    }
    return NULL;
}

const char *grp_file_name(int fi) { return fi >= 0 && fi < nfiles ? files[fi].name : "?"; }
int grp_count(void) { int n = 0; for (int i = 0; i < nfiles; i++) n += files[i].open; return n; }
