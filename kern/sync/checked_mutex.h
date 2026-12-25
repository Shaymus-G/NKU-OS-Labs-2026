#ifndef __KERN_SYNC_CHECKED_MUTEX_H__
#define __KERN_SYNC_CHECKED_MUTEX_H__

#include <sem.h>

/* Single-owner sleeping mutex. Its binary semaphore is private: do not
 * signal it directly. The name and object must outlive all users. */
typedef struct checked_mutex {
    const char *name;
    semaphore_t gate;
    struct proc_struct *owner;
} checked_mutex_t;

void checked_mutex_init(checked_mutex_t *lock, const char *name);
void checked_lock(checked_mutex_t *lock);
void checked_unlock(checked_mutex_t *lock);

/* Instrument the protected code itself, even if a caller skipped its lock.
 * This probe diagnoses overlap; it does not serialize callers. */
typedef struct {
    const char *name;
    struct proc_struct *inside;
} sync_region_t;

void region_enter(sync_region_t *region);
void region_leave(sync_region_t *region);

#endif
