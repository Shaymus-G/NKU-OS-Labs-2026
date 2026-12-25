/* Lab7 Challenge 1, 2412456. One outgoing wait edge per kernel thread. */
#include <checked_mutex.h>
#include <kmonitor.h>
#include <proc.h>
#include <stdio.h>
#include <sync.h>

/* The graph is frozen on this single hart. panic() shuts down via SBI
 * before the monitor in this tree, so enter the interactive monitor here. */
static void __noreturn
diagnose(const char *reason, const char *name, struct proc_struct *owner)
{
    cprintf("[sync] %s object=%s current=%d owner=%d\n",
            reason, name, current->pid, owner ? owner->pid : -1);
    struct proc_struct *p = current;
    for (unsigned n = 0; p->waiting_on && n < MAX_PROCESS; n++) {
        checked_mutex_t *edge = p->waiting_on;
        cprintf("[sync] pid=%d waits=%s owner=%d\n",
                p->pid, edge->name, edge->owner->pid);
        p = edge->owner;
        if (p == current) break;
    }
    for (;;) kmonitor(NULL);
}

void
checked_mutex_init(checked_mutex_t *lock, const char *name)
{
    lock->name = name;
    lock->owner = NULL;
    sem_init(&lock->gate, 1);
}

void
checked_lock(checked_mutex_t *lock)
{
    bool flags;
    local_intr_save(flags);
    assert(current && !current->waiting_on);
    if (lock->owner == NULL) {
        assert(try_down(&lock->gate));
        lock->owner = current;
    } else {
        current->waiting_on = lock;
        if (lock->owner == current)
            diagnose("recursive lock", lock->name, current);
        /* Only the new edge can close a cycle. Earlier edges correspond
         * to threads that have already blocked on a checked mutex. */
        struct proc_struct *p = lock->owner;
        while (p->waiting_on) {
            p = p->waiting_on->owner;
            if (p == current)
                diagnose("wait cycle", lock->name, lock->owner);
        }
        down(&lock->gate);
        assert(lock->owner == current && !current->waiting_on);
    }
    local_intr_restore(flags);
}

void
checked_unlock(checked_mutex_t *lock)
{
    bool flags;
    local_intr_save(flags);
    if (lock->owner != current)
        diagnose("foreign unlock", lock->name, lock->owner);
    /* __up hands a permit to the first waiter without increasing value.
     * Transfer ownership before exposing the runnable successor. */
    wait_t *head = wait_queue_first(&lock->gate.wait_queue);
    lock->owner = head ? head->proc : NULL;
    if (head) {
        assert(head->proc->waiting_on == lock);
        head->proc->waiting_on = NULL;
    }
    up(&lock->gate);
    local_intr_restore(flags);
}

void
region_enter(sync_region_t *region)
{
    bool flags;
    local_intr_save(flags);
    if (region->inside)
        diagnose(region->inside == current ? "recursive entry" : "overlap",
                 region->name, region->inside);
    region->inside = current;
    local_intr_restore(flags);
}

void
region_leave(sync_region_t *region)
{
    bool flags;
    local_intr_save(flags);
    if (region->inside != current)
        diagnose("foreign leave", region->name, region->inside);
    region->inside = NULL;
    local_intr_restore(flags);
}
