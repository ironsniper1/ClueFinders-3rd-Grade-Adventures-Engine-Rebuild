/* The action protocol and action queues (see obj.h). Rebuilt from Action / ActionQueue / CompositeAction in
 * 3rdadv32.exe.c: ActionQueue::vf6 (start the first), callback_of_ActionQueue_vf6 (one finished: start the next or
 * report empty), uses_ActionQueue_vf6_ActionQueue_vf5_2 (halt everything), ActionQueue::vf5 (halt up to the action
 * after a skipped StartNIBAction), ActionQueue::vf3 (every action must allow an interrupt). */
#include "obj.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>

ActionList *g_scene_queue;

int obj_is_action(Obj *o) { return o && o->cls && o->cls->act; }

void action_start(Obj *a, void *ctx, void (*done)(void *ctx, Obj *a)) {
    if (!obj_is_action(a)) {                /* not an action at all: nothing to wait for */
        if (done) done(ctx, a);
        return;
    }
    a->act.ctx = ctx; a->act.done = done;
    a->act.running = 1; a->act.finished = 0;
    a->refs++;                              /* alive until start returns, even if it finishes inside */
    if (a->cls->act->start) a->cls->act->start(a);
    else action_finish(a);
    obj_delete(a);
}

void action_finish(Obj *a) {
    if (!a->act.running) return;
    a->act.running = 0; a->act.finished = 1;
    void (*done)(void *, Obj *) = a->act.done; void *ctx = a->act.ctx;
    a->act.done = NULL; a->act.ctx = NULL;
    if (done) { done(ctx, a); return; }
    obj_fire(a, "finished");
    if (a->act.sync) { a->act.sync = 0; obj_sync_done(a); }
}

void action_halt(Obj *a) {
    if (!obj_is_action(a)) return;
    a->act.done = NULL; a->act.ctx = NULL;
    int was = a->act.running || !a->act.finished;
    a->act.running = 0; a->act.finished = 1;
    if (was && a->cls->act->halt) a->cls->act->halt(a);
    if (a->act.sync) { a->act.sync = 0; obj_sync_done(a); }
}

int action_can_interrupt(Obj *a) {
    if (!obj_is_action(a) || !a->cls->act->can_interrupt) return 1;
    return a->cls->act->can_interrupt(a);
}

/* ---------------------------------------------------------------- queues */
void aq_add(ActionList *q, Obj *a) {
    if (!a) return;
    if (q->n == q->cap) { q->cap = q->cap ? q->cap * 2 : 16; q->items = realloc(q->items, sizeof(Obj *) * (size_t)q->cap); }
    q->items[q->n++] = obj_clone(a);
    a->act.finished = 0;                    /* it may have run before: queued again it runs again */
}

static Obj *pop(ActionList *q) {
    if (!q->n) return NULL;
    Obj *a = q->items[0];
    memmove(q->items, q->items + 1, sizeof(Obj *) * (size_t)(q->n - 1));
    q->n--;
    return a;
}

static void child_done(void *ctx, Obj *a);

static void start_next(ActionList *q) {
    if (q->starting) return;                /* an action finished inside its own start: the loop below goes on */
    while (!q->cur) {
        Obj *a = pop(q);
        if (!a) { if (q->on_empty) q->on_empty(q->ctx); return; }
        q->cur = a;
        q->starting = 1;
        action_start(a, q, child_done);     /* may finish (and clear q->cur) before it returns */
        q->starting = 0;
    }
}

static void child_done(void *ctx, Obj *a) {
    ActionList *q = ctx;
    if (q->cur != a) return;
    q->cur = NULL;
    obj_delete(a);
    start_next(q);
}

void aq_start(ActionList *q) { if (!q->cur) start_next(q); }

int aq_busy(const ActionList *q) { return q->cur || q->n; }

int aq_can_interrupt(const ActionList *q) {
    if (q->cur && !action_can_interrupt(q->cur)) return 0;
    for (int i = 0; i < q->n; i++) if (!action_can_interrupt(q->items[i])) return 0;
    return 1;
}

void aq_halt_all(ActionList *q) {
    if (q->cur) { Obj *a = q->cur; q->cur = NULL; action_halt(a); obj_delete(a); }
    while (q->n) { Obj *a = pop(q); action_halt(a); obj_delete(a); }
    q->barrier = 0;
}

int aq_halt_to_barrier(ActionList *q) {
    q->barrier = 0;
    if (q->cur) { Obj *a = q->cur; q->cur = NULL; action_halt(a); obj_delete(a); }
    while (q->n) {
        if (q->barrier) {                   /* a StartNIBAction was skipped: carry on normally from here */
            q->barrier = 0;
            start_next(q);
            return 0;
        }
        Obj *a = pop(q);
        action_halt(a);                     /* StartNIBAction's halt sets q->barrier */
        obj_delete(a);
    }
    q->barrier = 0;
    return 1;
}

void aq_free(ActionList *q) {
    if (q->cur) { q->cur->act.done = NULL; q->cur->act.ctx = NULL; obj_delete(q->cur); q->cur = NULL; }
    for (int i = 0; i < q->n; i++) obj_delete(q->items[i]);
    free(q->items);
    q->items = NULL; q->n = q->cap = 0;
    if (g_scene_queue == q) g_scene_queue = NULL;
}
