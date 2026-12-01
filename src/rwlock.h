#ifndef RWLOCK_H
#define RWLOCK_H

#if __has_include(<threads.h>)
#include <threads.h>
#else
#include "deps/tinycthread.h"
#endif
#include <stdbool.h>


typedef struct {
    mtx_t mtx;
    cnd_t read_cond;
    cnd_t write_cond;
    cnd_t upgrade_cond;
    int active_readers;
    int waiting_writers;
    unsigned long writer_active;
    bool upgrade_pending;
} rwlock_t;

int  rwlock_init(rwlock_t *rw);
void rwlock_destroy(rwlock_t *rw);

void rwlock_rdlock(rwlock_t *rw);
void rwlock_rdunlock(rwlock_t *rw);

void rwlock_wrlock(rwlock_t *rw);
void rwlock_wrunlock(rwlock_t *rw);
void rwlock_unlock(rwlock_t *rw);
bool rwlock_cur_thrd_has_wlock(rwlock_t *rw);
// Atomically upgrades a held read lock to a write lock.
// Returns true if upgraded atomically without releasing the read lock.
// Returns false if another thread was already upgrading (in which case,
// the lock was temporarily dropped and re-acquired as a normal write lock).
bool rwlock_try_upgrade(rwlock_t *rw);

// Downgrades a held write lock back to a read lock without releasing control.
void rwlock_downgrade(rwlock_t *rw);

#endif // RWLOCK_H

