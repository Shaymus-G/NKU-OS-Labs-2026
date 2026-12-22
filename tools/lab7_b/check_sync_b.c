/* B-only test entry, copied over check_sync.c ONLY in an isolated tree. */
#include <stdio.h>
#include <proc.h>
#include <monitor.h>
#include <monitor.h> /* Deliberately verify the include guard. */
#include <assert.h>
#include <test_lab7.h>

static monitor_t test_mt;
static semaphore_t waiter_ready, entrant_go;
static volatile int phase;
static int entrant_pid;

static void
leave_monitor(monitor_t *mtp) {
    if (mtp->next_count > 0) {
        up(&mtp->next);
    } else {
        up(&mtp->mutex);
    }
}

static void
assert_idle(monitor_t *mtp, int n) {
    int i;
    assert(mtp->mutex.value == 1 && mtp->next.value == 0);
    assert(mtp->next_count == 0);
    assert(wait_queue_empty(&mtp->mutex.wait_queue));
    assert(wait_queue_empty(&mtp->next.wait_queue));
    for (i = 0; i < n; i++) {
        assert(mtp->cv[i].count == 0 && mtp->cv[i].sem.value == 0);
        assert(wait_queue_empty(&mtp->cv[i].sem.wait_queue));
    }
}

static int
ordinary_entrant(void *arg) {
    (void)arg;
    down(&entrant_go);
    down(&test_mt.mutex);
    assert(phase == 3); /* Both the waiter and original signaler ran first. */
    assert(test_mt.next_count == 0);
    phase = 4;
    leave_monitor(&test_mt);
    return 0;
}

static int
priority_waiter(void *arg) {
    (void)arg;
    down(&test_mt.mutex);
    up(&waiter_ready);
    cond_wait(&test_mt.cv[0]);
    assert(test_mt.mutex.value == 0 && test_mt.next_count == 1);
    assert(phase == 0);
    phase = 1;
    up(&entrant_go);

    /* Test orchestration only: let the entrant actually block on mutex.
     * Production philosopher thinking/eating must stay outside the monitor. */
    do_sleep(2);
    assert(phase == 1);
    wait_t *wait = wait_queue_first(&test_mt.mutex.wait_queue);
    assert(wait != NULL && wait->proc == find_proc(entrant_pid));
    assert(wait->proc->state == PROC_SLEEPING);
    assert(wait->proc->wait_state == WT_KSEM);
    assert(!wait_queue_empty(&test_mt.next.wait_queue));
    phase = 2;
    leave_monitor(&test_mt);
    return 0;
}

static void
test_entrant_priority(void) {
    int round;
    monitor_init(&test_mt, 1);
    for (round = 0; round < 3; round++) {
        int waiter_pid;
        phase = 0;
        sem_init(&waiter_ready, 0);
        sem_init(&entrant_go, 0);
        waiter_pid = kernel_thread(priority_waiter, NULL, 0);
        entrant_pid = kernel_thread(ordinary_entrant, NULL, 0);
        assert(waiter_pid > 0 && entrant_pid > 0);
        down(&waiter_ready);
        down(&test_mt.mutex);
        assert(test_mt.cv[0].count == 1);
        cond_signal(&test_mt.cv[0]);
        assert(phase == 2 && test_mt.next_count == 0);
        assert(test_mt.cv[0].count == 0);
        assert(test_mt.mutex.value == 0);
        phase = 3;
        leave_monitor(&test_mt);
        assert(do_wait(waiter_pid, NULL) == 0);
        assert(do_wait(entrant_pid, NULL) == 0);
        assert(phase == 4);
        assert_idle(&test_mt, 1);
        down(&test_mt.mutex);
        cond_signal(&test_mt.cv[0]); /* Empty signal after actual use. */
        leave_monitor(&test_mt);
        assert_idle(&test_mt, 1);
    }
    monitor_free(&test_mt, 1);
    cprintf("[B extra] entrant priority/reuse/cleanup: PASS\n");
}

static semaphore_t nested_ready;
static volatile int nested_done;

static int
nested_waiter(void *arg) {
    int id = (int)(intptr_t)arg;
    down(&test_mt.mutex);
    up(&nested_ready);
    cond_wait(&test_mt.cv[id]);
    assert(test_mt.mutex.value == 0);
    if (id == 0) {
        cond_signal(&test_mt.cv[1]);
    } else {
        /* Root signaler and waiter 0 have both yielded the monitor. */
        assert(test_mt.next_count == 2);
    }
    nested_done++;
    leave_monitor(&test_mt);
    return 0;
}

static void
test_nested_signalers(void) {
    int pids[2], i;
    monitor_init(&test_mt, 2);
    sem_init(&nested_ready, 0);
    nested_done = 0;
    for (i = 0; i < 2; i++) {
        pids[i] = kernel_thread(nested_waiter, (void *)(intptr_t)i, 0);
        assert(pids[i] > 0);
    }
    down(&nested_ready);
    down(&nested_ready);
    down(&test_mt.mutex);
    assert(test_mt.cv[0].count == 1 && test_mt.cv[1].count == 1);
    cond_signal(&test_mt.cv[0]);
    assert(test_mt.mutex.value == 0);
    leave_monitor(&test_mt);
    for (i = 0; i < 2; i++) {
        assert(do_wait(pids[i], NULL) == 0);
    }
    assert(nested_done == 2);
    assert_idle(&test_mt, 2);
    monitor_free(&test_mt, 2);
    cprintf("[B extra] nested signalers/cleanup: PASS\n");
}

void
check_sync(void) {
    test_lab7_condvar();
    test_entrant_priority();
    test_nested_signalers();
    cprintf("[B isolated] condition-variable suite completed\n");
}
