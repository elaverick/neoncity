#pragma once
#include "common.h"

/* One thread for the app's now-and-then work off the main one: a tower's visit planned (lifts.c), an office floor laid out (office_floor.c). Jobs
 * are done in turn.
 *
 * It is started with the first of them and never ends. A thread for each job had the main one wait up to 0.17 s for it to end, with the work
 * long done: Windows tells every library in the process, the graphics driver's among them, that a thread is going (EI5b, 2026-12-26). */
typedef struct SideJob {
    void (*fn)(void *arg);
    void *arg;
    struct SideJob *next;
    bool  busy, done;         /* handed over and not yet taken back (the main thread's); finished (under the lock) */
} SideJob;

/* Hands j over, which must not be busy. */
void side_start(SideJob *j, void (*fn)(void *arg), void *arg);
/* Whether a busy job has finished: true once, and then it is no longer busy. Never waits. */
bool side_finished(SideJob *j);
/* Waits for it, if it is busy: at start-up only. */
void side_wait(SideJob *j);
