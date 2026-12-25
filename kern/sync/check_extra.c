/* Lab7 Challenge tests, 2412456. Only enabled by an explicit build flag. */
#ifdef LAB7_CHALLENGE
#include <assert.h>
#include <check_sync.h>
#include <checked_mutex.h>
#include <proc.h>
#include <stdio.h>

#if LAB7_CHALLENGE < 1 || LAB7_CHALLENGE > 5
#error "LAB7_CHALLENGE must be 1 (positive) or 2..5 (monitor cases)"
#endif

static checked_mutex_t a, b;
static semaphore_t started;
static sync_region_t region = {.name = "counter"};
static int counter;

static int
contender(void *arg)
{
    if (LAB7_CHALLENGE == 2)
        checked_lock(&b);
    if (LAB7_CHALLENGE == 4)
        region_enter(&region);  // deliberately bypass lock A
    if (LAB7_CHALLENGE == 5)
        checked_unlock(&a);
    up(&started);
    checked_lock(&a);
    region_enter(&region);
    int before = counter;
    do_sleep(1);
    counter = before + 1;
    region_leave(&region);
    checked_unlock(&a);
    return 0;
}

void
check_extra(void)
{
    checked_mutex_init(&a, "A");
    checked_mutex_init(&b, "B");
    sem_init(&started, 0);
    checked_lock(&a);
    if (LAB7_CHALLENGE == 3)
        checked_lock(&a);
    region_enter(&region);
    int first = kernel_thread(contender, NULL, 0);
    assert(first > 0);
    down(&started);
    /* In this kernel S-mode threads do not preempt one another on tick.
     * Check the actual blocking edge, not an assumed delay. */
    struct proc_struct *waiter = find_proc(first);
    assert(waiter && waiter->state == PROC_SLEEPING && waiter->waiting_on == &a);
    cprintf("[sync] blocked pid=%d waits=A owner=%d\n", first, current->pid);
    if (LAB7_CHALLENGE == 2)
        checked_lock(&b);  // completes init -> worker -> init
    int second = kernel_thread(contender, NULL, 0);
    assert(second > 0);
    down(&started);
    assert(find_proc(second)->waiting_on == &a);
    region_leave(&region);
    checked_unlock(&a);
    assert(a.owner == waiter && !waiter->waiting_on);
    checked_lock(&a);  // rejoin behind both blocked workers
    assert(counter == 2 && !region.inside);
    checked_unlock(&a);
    assert(do_wait(first, NULL) == 0 && do_wait(second, NULL) == 0);
    assert(!a.owner && a.gate.value == 1 && wait_queue_empty(&a.gate.wait_queue));
    cprintf("[sync] contention, direct handoff and reuse PASS\n");
#if LAB7_CHALLENGE == 1
    check_rcu();
#endif
}
#endif
