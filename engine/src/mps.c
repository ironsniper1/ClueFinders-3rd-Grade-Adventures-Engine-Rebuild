/* Script interpreter. Reimplemented from 3rdadv32.exe (rthread.cpp / rvar.cpp in the original's source paths):
 * mps_ReadCompiledStream, sym_ReadRecordStream, mps_Interpret, sym_GetValuePtr, sym_GetText, sym_Assign,
 * sym_AssignValue, sym_GetInt, sym_ResolveIndexedName, expr_Evaluate, expr_EvalOperand, expr_ApplyOperator. */
#include "mps.h"
#include "obj.h"
#include "grp.h"
#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>

#define TXT 512

/* ------------------------------------------------------------------ symbol table */
static Sym *syms; static int nsyms, capsyms;

Sym *sym_get(int i) { return i >= 0 && i < nsyms ? &syms[i] : NULL; }
int sym_count(void) { return nsyms; }

static void sym_init(Sym *s) {
    memset(s, 0, sizeof *s);
    s->count = -1; s->ref = 1; s->type = ST_STRING;
}

static int sym_append(Sym s) {
    if (nsyms == capsyms) { capsyms = capsyms ? capsyms * 2 : 1024; syms = realloc(syms, sizeof(Sym) * capsyms); if (!syms) die("oom"); }
    syms[nsyms] = s;
    return nsyms++;
}

static void release_value(Sym *s) {                      /* sym_ReleaseValue: a plain variable owns its object */
    if (s->type == ST_OBJECT && s->ref == 0 && s->obj) obj_delete(s->obj);
    if (s->type == ST_OBJECT) s->obj = NULL;
}

static void sym_clear_all(void) {
    for (int i = 0; i < nsyms; i++) {
        release_value(&syms[i]);
        free(syms[i].name); free(syms[i].str); free(syms[i].ops);
    }
    nsyms = 0;
}

static void set_string(Sym *s, const char *text) {      /* sym_SetString */
    free(s->str); s->str = NULL; s->alias = 0;
    if (!text) { release_value(s); return; }
    if (s->count == -1) s->count = (int)strlen(text);
    s->str = xmalloc((size_t)s->count + 1);
    memcpy(s->str, text, (size_t)s->count);
    s->str[s->count] = 0;
}

static void make_int_if_whole(Sym *s) {
    if (s->type == ST_FLOAT && s->count < 11 && s->fval <= 2e9 && s->fval >= -2e9 && (double)(int32_t)s->fval == s->fval) {
        s->ival = (int32_t)s->fval; s->type = ST_INT;
    }
}

static Sym *follow(Sym *s) {
    while (s->ref == -1 && s->alias != 0 && sym_get(s->alias) && sym_get(s->alias) != s) s = &syms[s->alias];
    return s;
}

static void assign_value(Sym *s, const char *text, int len);
static void set_number(Sym *s, int v) { s->ival = v; s->fval = v; s->type = ST_INT; make_int_if_whole(s); assign_value(s, NULL, -1); }
static void set_float(Sym *s, double v) { s->fval = v; s->type = ST_FLOAT; make_int_if_whole(s); assign_value(s, NULL, -1); }

static void assign_value(Sym *s, const char *text, int len) {   /* sym_AssignValue; len -1 = strlen, -2 = clear */
    if (!((s->ref != 1 || s->name == NULL) && s->kind < 1)) return;
    if (s->ref == -1 && s->alias != 0) {
        assign_value(&syms[s->alias], text, len);
        if (len == -2) s->alias = 0;
        return;
    }
    release_value(s);
    if (!text) {
        char b[64];
        if (len == -2) s->type = ST_NONE;
        if (s->type == ST_NONE) { s->count = -1; set_string(s, NULL); return; }
        if (s->type == ST_INT) s->count = snprintf(b, sizeof b, "%ld", (long)s->ival);
        else if (s->type == ST_FLOAT) s->count = snprintf(b, sizeof b, "%.15g", s->fval);
        else if (s->type == ST_OBJECT) { s->count = 1; strcpy(b, "?"); }
        else { s->count = -1; set_string(s, NULL); return; }
        set_string(s, b);
        return;
    }
    s->count = len;
    set_string(s, text);
    char c = s->str[0];
    if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+') {
        char *end; double v = strtod(s->str, &end);
        if (end != s->str) s->fval = v;
        s->type = ST_FLOAT;
        make_int_if_whole(s);
    } else s->type = ST_STRING;
}

static void set_object(Sym *s, Obj *o) {                 /* sym_SetObject */
    if (s->ref == -1 && s->alias != 0) { set_object(&syms[s->alias], o); return; }
    if (s->type == ST_OBJECT && s->obj == o) return;
    release_value(s);
    s->obj = o;
    if (!o) { assign_value(s, NULL, -2); return; }
    s->type = ST_OBJECT; s->count = 1;
    set_string(s, "?");
}

static int get_text(Sym *s, char *buf);
static int evaluate(Sym *s, char *buf);

/* sym_GetValuePtr: the value as text; len receives its length */
static const char *value_ptr(Sym *s, char *buf, int *len) {
    s = follow(s);
    switch (s->kind) {
    case SK_VAR:
        if (s->type == ST_NONE) { *len = s->name ? (int)strlen(s->name) : 0; return s->name ? s->name : ""; }
        *len = s->str ? s->count : 0;
        return s->str ? s->str : "";
    case SK_LITERAL:
        if (s->name && s->name[0] != '?') {
            const char *p = s->name; *len = s->count;
            if (!p[0] || (p[0] != '\'' && p[0] != '"')) return p;
            *len -= 2; if (*len < 0) *len = 0;
            memcpy(buf, p + 1, (size_t)*len); buf[*len] = 0;
            return buf;
        }
        /* fall through - '?' is a random digit */
    case SK_INDEXED: case SK_PIPE: case SK_EXPR: {
        int r = get_text(s, buf);
        *len = r < 0 ? -r : (int)strlen(buf);
        return buf;
    }
    default: *len = 0; return "";
    }
}

static int get_int(Sym *s) {                             /* sym_GetInt */
    s = follow(s);
    if (s->kind < 2) {
        if (s->type < ST_INT) return 0;
        if (s->type == ST_INT) return s->ival;
        double lo = floor(s->fval), hi = ceil(s->fval);
        return (hi - s->fval < s->fval - lo) ? (int)hi : (int)lo;
    }
    char b[TXT]; int n;
    return atoi(value_ptr(s, b, &n));
}

static int find_or_create(const char *name, int len, int kind) {   /* symtab_FindOrCreateKind */
    /* the kind must match too: "a.b" whose b is unset resolves to the text "a.b", which must find (or make) the
     * variable of that name, not the indexed symbol itself (that recursed until the stack ran out) */
    for (int i = 3; i < nsyms; i++)
        if (syms[i].kind == kind && syms[i].name && (int)strlen(syms[i].name) == len && !memcmp(syms[i].name, name, (size_t)len)) return i;
    Sym s; sym_init(&s);
    s.kind = kind; s.ref = 0; s.type = ST_NONE;
    s.name = xmalloc((size_t)len + 1); memcpy(s.name, name, (size_t)len); s.name[len] = 0;
    s.count = len;
    return sym_append(s);
}

int sym_find(const char *name) {
    for (int i = 0; i < nsyms; i++) if (syms[i].name && !strcmp(syms[i].name, name)) return i;
    return -1;
}
int sym_find_or_create(const char *name, int len) { return find_or_create(name, len, SK_VAR); }

static int resolve_indexed(Sym *s) {                     /* sym_ResolveIndexedName: a.b.c -> symbol "a.<b>.<c>" */
    char out[TXT]; int o = 0;
    const char *p = s->name;
    while (*p && *p != '.' && o < TXT - 1) out[o++] = *p++;
    for (int i = 0; i < s->count && i < s->nops; i++) {
        char b[TXT]; int n;
        const char *v = value_ptr(&syms[s->ops[i]], b, &n);
        if (n > 0 && o + n + 1 < TXT) { out[o++] = '.'; memcpy(out + o, v, (size_t)n); o += n; }
    }
    return find_or_create(out, o, SK_VAR);
}

/* sym_GetText: returns a symbol index (> 0) when the text came from another symbol, -length for '?' */
static int get_text(Sym *s, char *buf) {
    s = follow(s);
    switch (s->kind) {
    case SK_VAR: {
        const char *t = s->type == ST_NONE ? s->name : s->str;
        strcpy(buf, t ? t : "");
        return 0;
    }
    case SK_LITERAL:
        if (s->name[0] == '?') return -sprintf(buf, "%d", rand() % 10);
        if (s->name[0] == '"' || s->name[0] == '\'') { strcpy(buf, s->name + 1); if (s->count >= 2) buf[s->count - 2] = 0; }
        else strcpy(buf, s->name);
        return 0;
    case SK_INDEXED: {
        int i = resolve_indexed(s);
        get_text(&syms[i], buf);
        return i;
    }
    case SK_PIPE: {                                       /* a|start  or  a|start|len  or  a||len (last len chars) */
        char b[TXT]; int c;
        const char *src = value_ptr(&syms[s->ops[0]], b, &c);
        char tmp[TXT]; memcpy(tmp, src, (size_t)c); tmp[c] = 0;
        if (s->count == 1) {
            int st = get_int(&syms[s->ops[1]]);
            if (c < st) buf[0] = 0; else strcpy(buf, tmp + (st < 2 ? 0 : st - 1));
            return 0;
        }
        int n = get_int(&syms[s->ops[2]]);
        if (n < 0) n = 0;
        if (c < n) n = c;
        if (s->ops[1] == -1) { strcpy(buf, tmp + (c - n)); return n; }   /* (returns n, as the original does) */
        int st = get_int(&syms[s->ops[1]]);
        if (c < st) { buf[0] = 0; return 0; }
        int off = st < 2 ? 0 : st - 1;
        if (c < off + n) n = c - off;
        memcpy(buf, tmp + off, (size_t)n); buf[n] = 0;
        return 0;
    }
    case SK_EXPR:
        if (evaluate(s, buf) != 0) strcpy(buf, s->name ? s->name : "");
        return 0;
    }
    buf[0] = 0;
    return 0;
}

static void resolve_text(Sym *s, char *buf) {            /* sym_ResolveAndGetText */
    s = follow(s);
    int r = get_text(s, buf);
    if (r > 0 && r < nsyms) get_text(&syms[r], buf);
}

static Obj *resolve_obj(Sym *s) {                        /* sym_ResolveValueRecursive */
    s = follow(s);
    if (s->kind == SK_VAR) return s->type == ST_OBJECT ? s->obj : NULL;
    if (s->kind == SK_INDEXED) return resolve_obj(&syms[resolve_indexed(s)]);
    return NULL;
}

static void assign(Sym *dst, Sym *src) {                 /* sym_Assign */
    if (src == dst) return;
    char b[TXT];
    int r = get_text(src, b);
    if (r > 0 && r < nsyms) src = &syms[r];
    if (src->type == ST_OBJECT) {
        if (dst->ref == 0 && src->ref == 0) set_object(dst, obj_clone(src->obj));
        else if (dst->ref == -1) dst->alias = (int)(src - syms);
        else set_object(dst, src->obj);
        return;
    }
    int n; const char *t;
    if (r < 1) { t = b; n = (int)strlen(b); } else t = value_ptr(src, b, &n);
    char copy[TXT]; if (n > TXT - 1) n = TXT - 1; memcpy(copy, t, (size_t)n); copy[n] = 0;
    assign_value(dst, copy, n);
}

/* ------------------------------------------------------------------ expressions */
static const char *e_tpl; static int e_idx, e_err; static Sym *e_sym;

static void temp(Sym *t) { sym_init(t); }
static void temp_free(Sym *t) { free(t->str); t->str = NULL; }

static void apply(Sym *res, char op, Sym *A, Sym *B) {   /* expr_ApplyOperator: A = right operand, B = left */
    if (e_err) return;
    if (A->type == ST_OBJECT && B->type == ST_OBJECT) { set_number(res, 0); return; }
    int numeric = A->type >= ST_INT && B->type >= ST_INT;
    if (!numeric && strchr("-*/\\%^", op)) { e_err = 7; return; }
    double L = 0, R = 0;
    if (numeric) { L = B->type == ST_INT ? B->ival : B->fval; R = A->type == ST_INT ? A->ival : A->fval; }
    char ba[TXT], bb[TXT]; int la, lb;
    switch (op) {
    case '/': if (R * R >= 1e-30) set_float(res, L / R); else e_err = 5; break;
    case '!': set_number(res, 0); break;
    case '#':
        if (!numeric) { const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb); set_number(res, la == lb ? strcmp(b, a) != 0 : 1); }
        else set_number(res, L != R);
        break;
    case '$': {          /* the text of A, parsed (mpsc_ParseExpression): a name gives that symbol's value, made if new.
                          * The original also evaluates a whole expression here; no compiled script of this game uses $,
                          * so only the one-name case (and a literal) is kept. Empty or too long (> 127) is an error. */
        const char *a = value_ptr(A, ba, &la);
        if (la == 0 || la > 0x7f) { e_err = 2; break; }
        char c[TXT]; memcpy(c, a, (size_t)la); c[la] = 0;
        if ((c[0] >= '0' && c[0] <= '9') || c[0] == '.') { assign_value(res, c, la); break; }   /* a number: itself */
        if (c[0] == '"' || c[0] == '\'') { int n = la >= 2 ? la - 2 : 0; memmove(c, c + 1, (size_t)n); c[n] = 0; assign_value(res, c, n); break; }
        int i = find_or_create(c, la, SK_VAR);
        char b[TXT]; int n; const char *v = value_ptr(&syms[i], b, &n);
        char d[TXT]; memcpy(d, v, (size_t)n); d[n] = 0; assign_value(res, d, n);
        break;
    }
    case '%': { int r = (int)R; if (!r) e_err = 4; else set_number(res, (int)L % r); break; }
    case '*': set_float(res, L * R); break;
    case '+':
        if (!numeric) {
            const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb);
            if (la + lb < 0x80) { char c[0x80]; memcpy(c, b, (size_t)lb); memcpy(c + lb, a, (size_t)la); c[la + lb] = 0; assign_value(res, c, la + lb); }
            else e_err = 2;
        } else set_float(res, L + R);
        break;
    case '-': set_float(res, L - R); break;
    case '@': {
        const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb);
        char ca[TXT], cb[TXT]; strcpy(ca, a); strcpy(cb, b);
        char *f = strstr(ca, cb);
        set_number(res, f ? (int)(f - ca) + 1 : 0);
        break;
    }
    case '<':
        if (!numeric) { const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb); set_number(res, strcmp(b, a) < 0); }
        else set_number(res, L < R);
        break;
    case '=':
        if (!numeric) { const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb); set_number(res, la == lb && strcmp(b, a) == 0); }
        else set_number(res, L == R);
        break;
    case '>':
        if (!numeric) { const char *a = value_ptr(A, ba, &la), *b = value_ptr(B, bb, &lb); set_number(res, strcmp(b, a) > 0); }
        else set_number(res, R < L);
        break;
    case '\\': { int r = (int)R; if (!r) e_err = 4; else set_number(res, (int)L / r); break; }
    case '^':
        if (L < 0 && floor(R) != R) { e_err = 5; break; }
        set_float(res, pow(L, R));
        break;
    case '~': {
        Sym *a = follow(A);
        if (a->type == ST_NONE) { value_ptr(a, ba, &la); set_number(res, la); }
        else set_number(res, a->count);
        break;
    }
    }
}

static void eval_operand(Sym *out) {                     /* expr_EvalOperand */
    if (*e_tpl == 'z') { set_number(out, 0); e_tpl++; return; }
    char c = *e_tpl++;
    if (c == 't') {
        e_idx--;
        if (e_idx >= 0 && e_idx < e_sym->nops) assign(out, &syms[e_sym->ops[e_idx]]);
        return;
    }
    char op = *e_tpl++;
    Sym a; temp(&a);
    eval_operand(&a);
    if (strchr("~$", op)) apply(out, op, &a, &a);
    else { Sym b; temp(&b); eval_operand(&b); apply(out, op, &a, &b); temp_free(&b); }
    temp_free(&a);
}

static int evaluate(Sym *s, char *buf) {                 /* expr_Evaluate: 0 = ok */
    const char *save_t = e_tpl; int save_i = e_idx, save_e = e_err; Sym *save_s = e_sym;
    e_err = 0; e_tpl = s->str ? s->str : "z"; e_idx = s->count; e_sym = s;
    Sym r; temp(&r);
    eval_operand(&r);
    int err = e_err;
    if (!err) get_text(&r, buf);
    temp_free(&r);
    e_tpl = save_t; e_idx = save_i; e_err = save_e; e_sym = save_s;
    return err;
}

/* ------------------------------------------------------------------ public symbol helpers */
const char *sym_text(int i, char *buf, int *len) {
    int n; const char *t = value_ptr(&syms[i], buf, &n);
    if (t != buf) { memcpy(buf, t, (size_t)n); buf[n] = 0; }
    if (len) *len = n;
    return buf;
}
void sym_set_text(int i, const char *text) { assign_value(&syms[i], text, -1); }
void sym_set_int(int i, int v) { set_number(&syms[i], v); }
void sym_set_obj(int i, Obj *o) { set_object(&syms[i], o); }
Obj *sym_obj(int i) { return resolve_obj(&syms[i]); }
void sym_set_result_text(const char *t) { assign_value(&syms[2], t, -1); }
void sym_set_result_int(int v) { set_number(&syms[2], v); }

/* ------------------------------------------------------------------ loading */
typedef struct { const uint8_t *p, *end; int be; int bad; } Rd;
static uint32_t rd32(Rd *r) { if (r->p + 4 > r->end) { r->bad = 1; return 0; } uint32_t v = r->be ? be32(r->p) : le32(r->p); r->p += 4; return v; }
static uint16_t rd16(Rd *r) { if (r->p + 2 > r->end) { r->bad = 1; return 0; } uint16_t v = r->be ? be16(r->p) : le16(r->p); r->p += 2; return v; }
static char *rdstr(Rd *r) {
    uint32_t n = rd32(r);
    if (n == 0xffffffffu || r->bad) return NULL;
    if (r->p + n > r->end) { r->bad = 1; return NULL; }
    char *s = xmalloc(n + 1); memcpy(s, r->p, n); s[n] = 0; r->p += n;
    return s;
}

static void builtins(void) {
    sym_clear_all();
    Sym s;
    sym_init(&s); s.name = xstrdup("SYSTEM"); s.kind = SK_VAR; s.ref = 1; s.count = 3; s.str = xstrdup("WIN"); s.type = ST_STRING; sym_append(s);
    sym_init(&s); s.name = xstrdup("RECEIVER"); s.kind = SK_VAR; s.ref = -1; s.type = ST_NONE; s.count = -1; sym_append(s);
    sym_init(&s); s.name = xstrdup("RESULT"); s.kind = SK_VAR; s.ref = 0; s.type = ST_NONE; s.count = -1; sym_append(s);
}

int mps_load_buffer(Script *s, const char *name, const uint8_t *data, uint32_t size) {
    mps_free(s);
    memset(s, 0, sizeof *s);
    snprintf(s->name, sizeof s->name, "%s", name);
    if (size < 1 || (data[0] != 1 && data[0] != 2)) { log_msg("mps: %s is not a compiled script", name); return -1; }
    Rd r = { data + 1, data + size, data[0] == 1, 0 };
    int n = (int)rd32(&r);
    if (n < 0 || n > 200000) return -1;
    s->code = xcalloc((size_t)n + 1, sizeof(Instr));
    for (int i = 0; i < n && !r.bad; i++) {
        if (r.p + 1 > r.end) { r.bad = 1; break; }
        s->code[i].op = *r.p++;
        s->code[i].arg = (int16_t)rd16(&r);
    }
    s->ncode = n;
    int nw = (int)rd32(&r);
    if (nw < 0 || nw > 400000) return -1;
    s->words = xcalloc((size_t)nw + 1, sizeof(uint16_t));
    for (int i = 0; i < nw && !r.bad; i++) s->words[i] = rd16(&r);
    s->words[nw] = 0xffff;
    s->nwords = nw;
    builtins();
    int ns = (int)rd32(&r);
    for (int i = 3; i < ns && !r.bad; i++) {
        Sym y; sym_init(&y);
        y.kind = (int)rd32(&r);
        y.type = (int)rd32(&r);
        switch (y.type) {
        case 1: y.type = ST_NONE; break;                  /* (the original maps 1 to 0 here) */
        case 3: y.ival = (int32_t)rd32(&r); y.fval = y.ival; break;
        case 4: { int l = rd16(&r); char b[300]; if (l > 299 || r.p + l > r.end) { r.bad = 1; break; } memcpy(b, r.p, (size_t)l); b[l] = 0; r.p += l; y.fval = atof(b); break; }
        }
        y.highest = (int)rd32(&r);
        y.alias = (int)rd32(&r);
        y.count = (int)rd32(&r);
        y.ref = (int)rd32(&r);
        y.name = rdstr(&r);
        y.str = rdstr(&r);
        uint32_t no = rd32(&r);
        if (no != 0xffffffffu && !r.bad) {
            if (no > 4096 || r.p + 2 * no > r.end) { r.bad = 1; break; }
            y.ops = xmalloc(sizeof(int16_t) * (no ? no : 1)); y.nops = (int)no;
            for (uint32_t k = 0; k < no; k++) y.ops[k] = (int16_t)rd16(&r);
        }
        sym_append(y);
    }
    if (r.bad) { log_msg("mps: %s: truncated or corrupt", name); return -1; }
    if (r.p != r.end) log_msg("mps: %s: %ld bytes left after the symbols", name, (long)(r.end - r.p));
    s->status = MPS_RUNNING;
    s->running = 1;
    s->events_on = 1;
    s->pc = 0;
    return 0;
}

/* the ScIx index in Scripts.grp maps script names to MPS resource numbers */
static int script_id(const char *name) {
    const Res *ix = grp_find(T_SCIX, 0);
    if (!ix) return -1;
    char *t = xmalloc(ix->size + 1); memcpy(t, ix->data, ix->size); t[ix->size] = 0;
    int id = -1;
    for (char *line = strtok(t, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char nm[128]; int n;
        if (line[0] == '/' || sscanf(line, "%127s %d", nm, &n) != 2) continue;
        if (str_ieq(nm, name)) { id = n; break; }
    }
    free(t);
    return id;
}

int mps_index_names(char names[][64], int max) {
    grp_open("Scripts.grp");
    const Res *ix = grp_find(T_SCIX, 0);
    if (!ix) return 0;
    char *t = xmalloc(ix->size + 1); memcpy(t, ix->data, ix->size); t[ix->size] = 0;
    int n = 0;
    for (char *line = strtok(t, "\r\n"); line && n < max; line = strtok(NULL, "\r\n")) {
        char nm[64]; int id;
        if (line[0] == '/' || sscanf(line, "%63s %d", nm, &id) != 2) continue;
        snprintf(names[n++], 64, "%s", nm);
    }
    free(t);
    return n;
}

int mps_load(Script *s, const char *name) {
    grp_open("Scripts.grp");
    int id = script_id(name);
    if (id < 0) { log_msg("mps: %s is not in the script index", name); return -1; }
    const Res *r = grp_find(T_MPS, (uint32_t)id);
    if (!r) { log_msg("mps: MPS %d (%s) missing", id, name); return -1; }
    int rc = mps_load_buffer(s, name, r->data, r->size);
    if (!rc) log_msg("mps: loaded %s (MPS %d): %d instructions, %d words, %d symbols", name, id, s->ncode, s->nwords, nsyms);
    return rc;
}

void mps_free(Script *s) {
    free(s->code); free(s->words);
    s->code = NULL; s->words = NULL; s->ncode = s->nwords = 0;
}

/* ------------------------------------------------------------------ interpreter */
static Sym *W(Script *s, int w) { uint16_t i = s->words[w]; return i == 0xffff || i >= nsyms ? NULL : &syms[i]; }
static int WI(Script *s, int w) { return w < s->nwords ? (int16_t)s->words[w] : -1; }

static void trace(Script *s, const char *fmt, ...) {
    if (!s->trace) return;
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[%s %d] ", s->name, s->pc - 1); vfprintf(stderr, fmt, ap); fputc('\n', stderr);
    va_end(ap);
}

static void say(Script *s, int w) {
    char line[256]; int o = 0;
    for (; WI(s, w) != -1; w++) {
        char b[TXT]; int n; const char *t = value_ptr(W(s, w), b, &n);
        if (o + n < 255) { memcpy(line + o, t, (size_t)n); o += n; line[o++] = ' '; }
    }
    if (o) o--;
    line[o] = 0;
    FILE *f = fopen("debug.txt", "a");
    if (f) { fprintf(f, "%s\n", line); fclose(f); }
    log_msg("say: %s", line);
}

/* collects args as text into argv (backing store in bufs) from word w until -1 (or stop_before_last) */
static int collect(Script *s, int w, int stop_before_last, char bufs[][TXT], const char **argv, int *last) {
    int argc = 0;
    for (; WI(s, w) != -1; w++) {
        if (stop_before_last && WI(s, w + 1) == -1) break;
        if (argc == MAX_ARGS) continue;
        int n; const char *t = value_ptr(W(s, w), bufs[argc], &n);
        if (t != bufs[argc]) { memcpy(bufs[argc], t, (size_t)n); bufs[argc][n] = 0; }
        argv[argc] = bufs[argc]; argc++;
    }
    if (last) *last = w;
    return argc;
}

static void jump(Script *s, int pc) {
    s->pc = pc;
    if (s->nloops > 0 && s->loops[s->nloops - 1].end == pc) s->nloops--;
}

static void interpret(Script *s) {                       /* one instruction (mps_Interpret with no event) */
    if (!s->running || s->sync_play) { s->status = MPS_IDLE; return; }
    if (s->waiting) return;
    if (s->pc < 0 || s->pc > s->ncode) { s->running = 0; return; }
    Instr in = s->code[s->pc++];
    int w = in.arg;
    static char bufs[MAX_ARGS][TXT];
    const char *argv[MAX_ARGS];
    char b[TXT], b2[TXT];
    switch (in.op) {
    case OP_CALL: {
        int prev = -1, i = WI(s, w);
        while (i != -1 && i != prev) {              /* follow names that hold other names */
            prev = i;
            resolve_text(&syms[i], b);
            int j = sym_find(b);
            i = j;
        }
        if (b[0] == '+') {
            if (s->nblocks >= 2047) die("script stack overflow");
            s->blocks[s->nblocks++] = (int16_t)s->pc;
            s->pc = atoi(b);
            s->nest += s->in_event;
            trace(s, "call procedure at %d", s->pc);
        } else {
            snprintf(s->pending, sizeof s->pending, "%.63s", b);
            s->push_scene = 1;
            s->running = 0;
            trace(s, "call script %s", b);
        }
        break;
    }
    case OP_PROC:
        if (s->nblocks == 0) {                      /* reached by flow: skip the body */
            while (s->pc < s->ncode && s->code[s->pc++].op != OP_ENDPROC) {}
            break;
        } else {                                    /* bind the caller's arguments to the parameters */
            int ret = s->blocks[s->nblocks - 1];
            int cw = s->code[ret - 1].arg + 1;      /* the call's words after the procedure name */
            int pw = w;
            while (WI(s, cw) != -1 && WI(s, ++pw) != -1) {
                Sym *arg = W(s, cw++);
                int n; const char *t = value_ptr(arg, b, &n);
                char c[TXT]; memcpy(c, t, (size_t)n); c[n] = 0;
                assign_value(W(s, pw), c, n);
            }
        }
        break;
    case OP_FOR_INIT:
        if (WI(s, w) == -1) break;
        if (WI(s, w + 1) == -1) break;              /* "loop while x is true": a plain condition */
        if (s->nloops == 64) die("loops nested too deep");
        {
            int k = s->nloops++;
            s->loops[k].cur = (int16_t)get_int(W(s, w + 1));
            if (WI(s, w + 2) == -1) { s->loops[k].to = 0; s->loops[k].step = -1; }
            else {
                s->loops[k].to = (int16_t)get_int(W(s, w + 2));
                s->loops[k].step = WI(s, w + 3) == -1 ? 1 : (int16_t)get_int(W(s, w + 3));
            }
            s->loops[k].end = s->code[s->pc + 1].arg;      /* the branch after the condition */
            s->loops[k].dir = (int16_t)((s->loops[k].cur < s->loops[k].to) * 2 - 1);
            s->loops[k].cur -= s->loops[k].step;
            trace(s, "for %s from %d to %d by %d", W(s, w)->name, s->loops[k].cur + s->loops[k].step, s->loops[k].to, s->loops[k].step);
        }
        break;
    case OP_FOR_COND:
        if (WI(s, w) != -1 && WI(s, w + 1) != -1 && s->nloops > 0) {
            int k = s->nloops - 1;
            s->loops[k].cur += s->loops[k].step;
            set_number(W(s, w), s->loops[k].cur);
            if (s->loops[k].dir == 0) s->cond = 0;
            else if (s->loops[k].cur == s->loops[k].to) { s->cond = 1; s->loops[k].dir = 0; }
            else s->cond = s->loops[k].dir < 1 ? s->loops[k].to < s->loops[k].cur : s->loops[k].cur < s->loops[k].to;
            break;
        }
        /* fall through - a while-style condition */
    case OP_IF:
        if (WI(s, w) == -1) { s->cond = 1; break; }
        resolve_text(W(s, w), b);
        s->cond = b[0] != '0';
        trace(s, "condition %s is %s", W(s, w)->name, b);
        break;
    case OP_BRANCH_FALSE:
        if (s->cond) break;
        jump(s, w);
        break;
    case OP_JUMP:
        jump(s, w);
        break;
    case OP_ENDIF: break;
    case OP_SAY: say(s, w); break;
    case OP_ENDPROC:
        if (!s->in_event || s->nest != 0) {
            if (s->nblocks == 0) { s->running = 0; break; }
            s->pc = s->blocks[--s->nblocks];
            if (s->in_event) s->nest--;
        } else {
            s->pc = s->saved.pc; s->cond = s->saved.cond; s->nblocks = s->saved.blocks; s->waiting = s->saved.waiting;
            s->in_event = 0;
            s->status = MPS_SUSPENDED;            /* back to whatever was running */
        }
        break;
    case OP_ASSIGN: {
        int di = WI(s, w);
        Sym *dst = &syms[di];
        int r = get_text(dst, b);
        if (r > 0) { di = r; dst = &syms[r]; }
        Sym *src = W(s, w + 1);
        int n; const char *t = value_ptr(src, b, &n);
        char cls[TXT]; memcpy(cls, t, (size_t)n); cls[n] = 0;
        if (obj_is_class(cls)) {
            int argc = collect(s, w + 2, 0, bufs, argv, NULL);
            Obj *o = obj_new(cls, argc, argv);
            if (o) set_object(dst, o); else set_number(dst, 0);
            trace(s, "%s = new %s", dst->name, cls);
        } else if (src->type == ST_OBJECT) assign(dst, src);
        else if (dst != src) assign_value(dst, cls, n);
        break;
    }
    case OP_DROP:
        for (; WI(s, w) != -1; w++) {
            const char *k = W(s, w)->name;
            static const char *kw[] = { "schedule", "idle", "stack", "wait", "file", "thread", "[", "{", "trinkets", "var", "script", NULL };
            int i = 0; while (kw[i] && strcmp(kw[i], k ? k : "")) i++;
            switch (i) {
            case 0: s->sched_pc = 0; s->in_event = 0; break;
            case 1: s->idle_pc = 0; s->in_event = 0; break;
            case 2: s->saved.blocks = 0; s->nblocks = 0; break;
            case 3: s->saved.waiting = 0; s->waiting = 0; break;
            case 4: { w++; int n; const char *f = value_ptr(W(s, w), b, &n); remove(f); break; }
            case 6: case 7: w++; log_msg("mps: drop %s %s not implemented", k, W(s, w)->name); break;
            case 8: log_msg("mps: drop trinkets not implemented"); break;
            case 9: { w++; int n; const char *v = value_ptr(W(s, w), b, &n); int j = sym_find(v); if (j >= 0) assign_value(&syms[j], NULL, -2); break; }
            case 10: w++; break;
            default: {                                    /* drop a variable (deletes its object) */
                Sym *v = W(s, w);
                int r = get_text(v, b);
                if (r > 0) v = &syms[r];
                assign_value(v, NULL, -2);
            }
            }
        }
        break;
    case OP_COMMAND: {
        int n; const char *t = value_ptr(W(s, w), b2, &n);
        char name[TXT]; memcpy(name, t, (size_t)n); name[n] = 0;
        int argc = 0;
        for (int k = w + 1; WI(s, k) != -1; k++) { if (argc < MAX_ARGS) { resolve_text(W(s, k), bufs[argc]); argv[argc] = bufs[argc]; argc++; } }
        if (!obj_command(name, argc, argv)) trace(s, "%s is undefined", name);
        break;
    }
    case OP_WAIT: s->waiting = 1; break;
    case OP_IDLE: case OP_SCHEDULE: {
        Sym *a = W(s, w);
        int r = get_text(a, b); if (r > 0) a = &syms[r];
        int secs = get_int(a);
        if (secs) {
            int pc = get_int(W(s, w + 1)) + 1;
            if (in.op == OP_IDLE) { s->idle_pc = pc; s->idle_secs = secs; s->idle_start = 0; }
            else { s->sched_pc = pc; s->sched_secs = secs; s->sched_start = 0; }
        }
        break;
    }
    case OP_EXIT: s->running = 0; break;
    case OP_SUSPEND: s->events_on = 0; break;
    case OP_RESUME: s->events_on = 1; break;
    case OP_PAUSE: {
        int n; double secs = atof(value_ptr(W(s, w), b, &n));
        s->waiting = 1;
        s->pause_until = (uint32_t)(secs * 1000.0) | 0x80000000u;
        break;
    }
    case OP_DEBUG: {
        int n; const char *t = value_ptr(W(s, w), b, &n);
        if (!strcmp(t, "on")) s->trace = 1; else if (!strcmp(t, "off")) s->trace = 0;
        break;
    }
    case OP_SET: {
        Sym *o = W(s, w);
        int r = get_text(o, b); if (r > 0) o = &syms[r];
        Obj *obj = resolve_obj(o);
        int is_class = !obj && obj_is_class(o->name ? o->name : "");
        if (!obj && !is_class) { trace(s, "%s is not a trinket", o->name); break; }
        char prop[TXT]; get_text(W(s, w + 1), prop);
        if (WI(s, w + 2) == -1) {                    /* set obj "event": remove the handler */
            if (obj) obj_set_handler(obj, prop, -1); else obj_set_class_handler(o->name, prop, -1);
            break;
        }
        int last;
        int argc = collect(s, w + 2, 1, bufs, argv, &last);
        Sym *v = W(s, last);
        r = get_text(v, b2); if (r > 0) v = &syms[r];
        if (v->str && v->str[0] == '+') {           /* a procedure: an event handler */
            int pc = atoi(v->str) + 1;
            if (obj) obj_set_handler(obj, prop, pc); else obj_set_class_handler(o->name, prop, pc);
        } else if (obj) {
            int n; const char *t = value_ptr(v, b2, &n);
            char val[TXT]; memcpy(val, t, (size_t)n); val[n] = 0;
            obj_set(obj, prop, argc, argv, val);
        }
        break;
    }
    case OP_GET: {
        Sym *o = W(s, w);
        int oi = WI(s, w);
        int r = get_text(o, b); if (r > 0) o = &syms[r];
        char prop[TXT]; int n; const char *t = value_ptr(W(s, w + 1), b2, &n); memcpy(prop, t, (size_t)n); prop[n] = 0;
        int last;
        int argc = collect(s, w + 2, 1, bufs, argv, &last);
        Sym *res = W(s, last);
        r = get_text(res, b); if (r > 0) res = &syms[r];
        Obj *obj = resolve_obj(o);
        char out[TXT]; int have = 0;
        if (!strcmp(prop, "name")) {
            if (oi == 1) { snprintf(out, sizeof out, "%s", obj ? obj->clsname : ""); have = obj != NULL; }
            else { snprintf(out, sizeof out, "%s", o->name ? o->name : ""); have = 1; }
        } else if (obj) have = obj_get(obj, prop, argc, argv, out, sizeof out);
        if (have) assign_value(res, out, -1);
        break;
    }
    case OP_YIELD: {
        int n; value_ptr(W(s, w), b, &n);
        s->status = n != 2;                         /* "on" -> 0: give the slice back after each step */
        break;
    }
    case OP_PLAY: {
        Sym *o = W(s, w);
        Obj *obj = resolve_obj(o);
        if (!obj) { trace(s, "%s is not a trinket", o->name); break; }
        char method[TXT] = "";
        int argc = 0, sync = 0;
        if (WI(s, w + 1) != -1) {
            get_text(W(s, w + 1), method);
            for (int k = w + 2; WI(s, k) != -1; k++) {
                int n; const char *t = value_ptr(W(s, k), bufs[argc < MAX_ARGS ? argc : MAX_ARGS - 1], &n);
                if (t[0] == '}') { sync = 1; break; }
                if (argc < MAX_ARGS) { if (t != bufs[argc]) { memcpy(bufs[argc], t, (size_t)n); bufs[argc][n] = 0; } argv[argc] = bufs[argc]; argc++; }
            }
        }
        if (!obj_play(obj, method[0] ? method : "default", argc, argv, sync)) { s->sync_play = 0; break; }
        if (sync) s->sync_play = 1;
        break;
    }
    case OP_QUIT: s->quit = 1; /* fall through */
    case OP_RELAY: {
        if (in.op == OP_RELAY) { get_text(W(s, w), b); snprintf(s->pending, sizeof s->pending, "%.63s", b); s->push_scene = 0; }
        s->running = 0;
        break;
    }
    case 0:                                         /* end of the code: stay here, events still run */
        s->pc--;
        s->status = MPS_IDLE;
        break;
    default:
        log_msg("mps: %s: opcode %02x at %d not handled", s->name, in.op, s->pc - 1);
        break;
    }
}

void mps_run_slice(Script *s, uint32_t now, int budget_ms) {
    (void)now;
    int steps = 0;
    if (s->status == MPS_IDLE || s->status == MPS_SUSPENDED || s->status == MPS_YIELD) s->status = MPS_RUNNING;
    while (s->running && !s->waiting && !s->sync_play && !s->pending[0]) {
        interpret(s);
        if (s->status == MPS_YIELD || s->status == MPS_IDLE || s->status == MPS_SUSPENDED) break;
        if (++steps > 200000) { log_msg("mps: %s: slice budget used up at pc %d", s->name, s->pc); break; }
    }
    (void)budget_ms;
}

void mps_fire(Script *s, int proc_pc, Obj *receiver) {
    if (!s->events_on || proc_pc <= 0) return;
    set_object(&syms[1], NULL);
    if (receiver) { syms[1].alias = 0; syms[1].type = ST_OBJECT; syms[1].obj = receiver; syms[1].count = 1; set_string(&syms[1], "?"); }
    if (s->in_event) {                              /* an event inside an event: finish the first one's frame */
        s->pc = s->saved.pc; s->cond = s->saved.cond; s->nblocks = s->saved.blocks; s->waiting = s->saved.waiting; s->in_event = 0;
    }
    s->in_event = 1; s->nest = 0;
    s->saved.blocks = s->nblocks; s->saved.cond = s->cond; s->saved.pc = s->pc; s->saved.waiting = s->waiting;
    s->waiting = 0;
    s->pc = proc_pc;
    int was_running = s->running;
    s->running = 1;
    int steps = 0;
    while (s->in_event && s->running && !s->waiting && !s->sync_play && !s->pending[0] && ++steps < 200000) interpret(s);
    if (!s->in_event && !s->pending[0]) s->running = was_running || s->running;
}

void mps_tick(Script *s, uint32_t now, int had_input) {
    if (s->waiting && (s->pause_until & 0x80000000u)) s->pause_until = now + (s->pause_until & 0x7fffffffu);
    else if (s->waiting && s->pause_until && now >= s->pause_until) { s->waiting = 0; s->pause_until = 0; }
    if (s->sched_pc) {
        if (!s->sched_start) s->sched_start = now ? now : 1;
        else if (now - s->sched_start >= (uint32_t)s->sched_secs * 1000u) { int pc = s->sched_pc; s->sched_pc = 0; mps_fire(s, pc, NULL); }
    }
    if (s->idle_pc) {
        if (had_input || !s->idle_start) s->idle_start = now ? now : 1;
        else if (now - s->idle_start >= (uint32_t)s->idle_secs * 1000u) { s->idle_start = now; mps_fire(s, s->idle_pc, NULL); }
    }
}


/* ------------------------------------------------------------------ disassembler (--disasm) */
void mps_disasm(Script *s, int from, int to) {
    static const struct { int op; const char *n; } names[] = {
        { 0x06, "call" }, { 0x07, "procedure" }, { 0x08, "for" }, { 0x09, "forcond" }, { 0x0A, "bfalse" }, { 0x0B, "jump" },
        { 0x0C, "if" }, { 0x0D, "endif" }, { 0x0E, "say" }, { 0x0F, "endproc" }, { 0x12, "assign" }, { 0x13, "drop" },
        { 0x15, "cmd" }, { 0x16, "wait" }, { 0x17, "idle" }, { 0x18, "schedule" }, { 0x19, "exit" }, { 0x1A, "suspend" },
        { 0x1B, "resume" }, { 0x1C, "pause" }, { 0x1D, "debug" }, { 0x23, "set" }, { 0x24, "get" }, { 0x25, "yield" },
        { 0x28, "play" }, { 0x2D, "relay" }, { 0x2E, "quit" }, { 0, "end" } };
    if (to > s->ncode) to = s->ncode;
    for (int i = from < 0 ? 0 : from; i <= to; i++) {
        const char *n = "?";
        for (size_t k = 0; k < sizeof names / sizeof *names; k++) if (names[k].op == s->code[i].op) n = names[k].n;
        printf("%4d  %-9s %5d ", i, n, s->code[i].arg);
        int op = s->code[i].op;
        if (op != OP_BRANCH_FALSE && op != OP_JUMP && op && s->code[i].arg >= 0)
            for (int w = s->code[i].arg; w < s->nwords && s->words[w] != 0xffff; w++) {
                Sym *y = &syms[s->words[w]];
                printf(" [%d k%d t%d r%d]%s", s->words[w], y->kind, y->type, y->ref, y->name ? y->name : "(null)");
                if (y->kind == SK_EXPR && y->str) printf("{%s}", y->str);
                else if (y->str && y->kind == SK_VAR) printf("=%s", y->str);
            }
        printf("\n");
    }
}