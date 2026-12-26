#include "side_work.h"
#include "thread.h"

static struct {
    Thread  *thread;
    Mutex    lock;
    CondVar  more, less;      /* a job has come; one is done */
    SideJob *first, *last;
} g;

static int side_main(void *arg) {
    (void)arg;
    mutex_lock(&g.lock);
    for (;;) {
        while (!g.first) cond_wait(&g.more, &g.lock);
        SideJob *j = g.first;
        g.first = j->next;
        if (!g.first) g.last = NULL;
        mutex_unlock(&g.lock);
        j->fn(j->arg);
        mutex_lock(&g.lock);
        j->done = true;
        cond_broadcast(&g.less);
    }
}

void side_start(SideJob *j, void (*fn)(void *arg), void *arg) {
    if (!g.thread) {
        mutex_init(&g.lock);
        cond_init(&g.more);
        cond_init(&g.less);
        g.thread = thread_create(side_main, NULL);
    }
    *j = (SideJob){ fn, arg, NULL, true, false };
    mutex_lock(&g.lock);
    if (g.last) g.last->next = j; else g.first = j;
    g.last = j;
    cond_signal(&g.more);
    mutex_unlock(&g.lock);
}

bool side_finished(SideJob *j) {
    if (!j->busy) return false;
    mutex_lock(&g.lock);
    const bool done = j->done;
    mutex_unlock(&g.lock);
    if (done) j->busy = false;
    return done;
}

void side_wait(SideJob *j) {
    if (!j->busy) return;
    mutex_lock(&g.lock);
    while (!j->done) cond_wait(&g.less, &g.lock);
    mutex_unlock(&g.lock);
    j->busy = false;
}
