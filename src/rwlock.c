#include "rwlock.h"
#include "vkvg_internal.h"

int rwlock_init(rwlock_t *rw) {
    LOG(VKVG_LOG_THREAD, "rwlock init #%lu\n", thrd_current());
    if (mtx_init(&rw->mtx, mtx_plain) != thrd_success) return -1;
    if (cnd_init(&rw->read_cond) != thrd_success) {
        mtx_destroy(&rw->mtx);
        return -1;
    }
    if (cnd_init(&rw->write_cond) != thrd_success) {
        cnd_destroy(&rw->read_cond);
        mtx_destroy(&rw->mtx);
        return -1;
    }
    if (cnd_init(&rw->upgrade_cond) != thrd_success) {
        cnd_destroy(&rw->write_cond);
        cnd_destroy(&rw->read_cond);
        mtx_destroy(&rw->mtx);
        return -1;
    }
    rw->active_readers = 0;
    rw->waiting_writers = 0;
    rw->writer_active = 0;
    rw->upgrade_pending = false;
    return 0;
}

void rwlock_destroy(rwlock_t *rw) {
    LOG(VKVG_LOG_THREAD, "rwlock destroy #%lu\n", thrd_current());
    mtx_destroy(&rw->mtx);
    cnd_destroy(&rw->read_cond);
    cnd_destroy(&rw->write_cond);
    cnd_destroy(&rw->upgrade_cond);
}

void rwlock_rdlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    // Block new readers if a writer is active, waiting, or an upgrade is in progress
    while (rw->writer_active || rw->waiting_writers > 0 || rw->upgrade_pending) {
        cnd_wait(&rw->read_cond, &rw->mtx);
    }
    LOG(VKVG_LOG_THREAD, "rwlock read lock #%lu\n", thrd_current());
    rw->active_readers++;
    mtx_unlock(&rw->mtx);
}

void rwlock_rdunlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    rw->active_readers--;
    LOG(VKVG_LOG_THREAD, "rwlock read unlock #%lu\n", thrd_current());
    if (rw->upgrade_pending && rw->active_readers == 1) {
        // Only the upgrading reader remains; wake it up to take write ownership
        cnd_signal(&rw->upgrade_cond);
    } else if (rw->active_readers == 0 && rw->waiting_writers > 0) {
        // No readers left; wake a standard waiting writer
        cnd_signal(&rw->write_cond);
    }
    mtx_unlock(&rw->mtx);
}

void rwlock_wrlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    rw->waiting_writers++;
    while (rw->active_readers > 0 || rw->writer_active || rw->upgrade_pending) {
        cnd_wait(&rw->write_cond, &rw->mtx);
    }
    rw->waiting_writers--;
    rw->writer_active = thrd_current();
    LOG(VKVG_LOG_THREAD, "rwlock write lock #%lu\n", thrd_current());
    mtx_unlock(&rw->mtx);
}

void rwlock_wrunlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    rw->writer_active = 0;
    LOG(VKVG_LOG_THREAD, "rwlock write unlock #%lu\n", thrd_current());
    if (rw->waiting_writers > 0) {
        cnd_signal(&rw->write_cond);
    } else {
        cnd_broadcast(&rw->read_cond);
    }
    mtx_unlock(&rw->mtx);
}

bool rwlock_try_upgrade(rwlock_t *rw) {
    mtx_lock(&rw->mtx);

   // Deadlock prevention: if another reader is already upgrading, we cannot
   // hold our read lock while waiting. Drop our read lock and acquire a normal write lock.
    if (rw->upgrade_pending) {
        rw->active_readers--;
        if (rw->active_readers == 1) {
            cnd_signal(&rw->upgrade_cond);
        }
        rw->waiting_writers++;
        while (rw->active_readers > 0 || rw->writer_active || rw->upgrade_pending) {
            cnd_wait(&rw->write_cond, &rw->mtx);
        }
        rw->waiting_writers--;
        rw->writer_active = thrd_current();
        LOG(VKVG_LOG_THREAD, "rwlock read upgrade failed #%lu\n", thrd_current());
        mtx_unlock(&rw->mtx);
        return false; // State may have changed while lock was dropped
    }

    // Claim the single upgrade slot and wait for other readers to finish
    rw->upgrade_pending = true;
    while (rw->active_readers > 1) {
        cnd_wait(&rw->upgrade_cond, &rw->mtx);
    }

    // Transition directly from the sole reader to active writer
    rw->active_readers = 0;
    rw->upgrade_pending = false;
    rw->writer_active = thrd_current();
    LOG(VKVG_LOG_THREAD, "rwlock read upgrade -> write lock #%lu\n", thrd_current());
    mtx_unlock(&rw->mtx);
    return true; // Upgraded atomically without losing read state
}

void rwlock_downgrade(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    rw->writer_active = 0;
    rw->active_readers = 1;
    LOG(VKVG_LOG_THREAD, "rwlock write downgrade -> read lock #%lu\n", thrd_current());
    // Wake waiting readers if no standard writers are queued ahead of them
    if (rw->waiting_writers == 0) {
        cnd_broadcast(&rw->read_cond);
    }
    mtx_unlock(&rw->mtx);
}
void rwlock_unlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    if (rw->writer_active == thrd_current()) {
        rw->writer_active = 0;
        LOG(VKVG_LOG_THREAD, "rwlock write unlock #%lu\n", thrd_current());
        if (rw->waiting_writers > 0) {
            cnd_signal(&rw->write_cond);
        } else {
            cnd_broadcast(&rw->read_cond);
        }
    } else {
        rw->active_readers--;
        LOG(VKVG_LOG_THREAD, "rwlock read unlock #%lu\n", thrd_current());
        if (rw->upgrade_pending && rw->active_readers == 1) {
            cnd_signal(&rw->upgrade_cond);
        } else if (rw->active_readers == 0 && rw->waiting_writers > 0) {
            cnd_signal(&rw->write_cond);
        }
    }
    mtx_unlock(&rw->mtx);
}
bool rwlock_cur_thrd_has_wlock(rwlock_t *rw) {
    mtx_lock(&rw->mtx);
    bool has_wlock = (rw->writer_active == thrd_current());
    mtx_unlock(&rw->mtx);
    return has_wlock;
}
