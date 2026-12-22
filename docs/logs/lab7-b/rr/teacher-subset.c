#include <defs.h>
#include <stdio.h>
#include <proc.h>
#include <sem.h>
#include <monitor.h>
#include <test_lab7.h>

#define TEST_LAB7_N             5
#define TEST_LAB7_THINKING      0
#define TEST_LAB7_HUNGRY        1
#define TEST_LAB7_EATING        2
#define TEST_LAB7_LEFT(i)       (((i) + TEST_LAB7_N - 1) % TEST_LAB7_N)
#define TEST_LAB7_RIGHT(i)      (((i) + 1) % TEST_LAB7_N)

extern monitor_t mt;
extern int state_condvar[];
extern int philosopher_using_condvar(void *arg);

static monitor_t test_cv_mt;
static semaphore_t test_cv_ready;
static volatile int test_cv_awake;
static volatile int test_cv_waiter_error;
static monitor_t test_handoff_mt;
static semaphore_t test_handoff_started, test_handoff_done;
static volatile int test_handoff_error;
static volatile int test_phi_running;
static volatile int test_phi_bad;

static int
test_cv_waiter(void *arg)
{
    (void)arg;

    down(&test_cv_mt.mutex);
    up(&test_cv_ready);
    cond_wait(&test_cv_mt.cv[0]);

    /* A correct Hoare monitor wakes this thread as the monitor owner. */
    if (test_cv_mt.mutex.value != 0 || test_cv_mt.next_count != 1) {
        test_cv_waiter_error = 1;
    }
    test_cv_awake++;

    /* Leave the monitor and let the blocked signaler resume. */
    if (test_cv_mt.next_count > 0) {
        up(&test_cv_mt.next);
    } else {
        up(&test_cv_mt.mutex);
    }
    return 0;
}

static int
test_cv_handoff_waiter(void *arg)
{
    (void)arg;

    down(&test_handoff_mt.mutex);
    up(&test_handoff_started);
    cond_wait(&test_handoff_mt.cv[0]);
    cond_wait(&test_handoff_mt.cv[1]);

    if (test_handoff_mt.mutex.value != 0 ||
        test_handoff_mt.next_count != 1) {
        test_handoff_error = 1;
    }
    up(&test_handoff_mt.next);
    up(&test_handoff_done);
    return 0;
}

static int
test_cv_handoff(void)
{
    int pid;

    test_handoff_error = 0;
    sem_init(&test_handoff_started, 0);
    sem_init(&test_handoff_done, 0);
    monitor_init(&test_handoff_mt, 2);

    pid = kernel_thread(test_cv_handoff_waiter, NULL, 0);
    if (pid <= 0) {
        monitor_free(&test_handoff_mt, 2);
        return 0;
    }

    down(&test_handoff_started);
    down(&test_handoff_mt.mutex);
    cond_signal(&test_handoff_mt.cv[0]);

    if (test_handoff_mt.cv[1].count != 1 ||
        test_handoff_mt.next_count != 0 ||
        test_handoff_mt.mutex.value != 0) {
        test_handoff_error = 1;
    }

    cond_signal(&test_handoff_mt.cv[1]);
    up(&test_handoff_mt.mutex);
    down(&test_handoff_done);
    do_wait(pid, NULL);
    monitor_free(&test_handoff_mt, 2);
    return test_handoff_error == 0;
}

void
test_lab7_condvar(void)
{
    int ok = 1;
    int old_count, old_next_count, old_mutex_value;
    int old_next_value, old_cv_value, old_queue_empty;
    int pid1, pid2;

    test_cv_awake = 0;
    test_cv_waiter_error = 0;
    sem_init(&test_cv_ready, 0);
    monitor_init(&test_cv_mt, 1);

    /* Signaling an empty condition variable must be a no-op. */
    down(&test_cv_mt.mutex);
    old_count = test_cv_mt.cv[0].count;
    old_next_count = test_cv_mt.next_count;
    old_mutex_value = test_cv_mt.mutex.value;
    old_next_value = test_cv_mt.next.value;
    old_cv_value = test_cv_mt.cv[0].sem.value;
    old_queue_empty = wait_queue_empty(&test_cv_mt.cv[0].sem.wait_queue);

    cond_signal(&test_cv_mt.cv[0]);

    if (test_cv_mt.cv[0].count != old_count ||
        test_cv_mt.next_count != old_next_count ||
        test_cv_mt.mutex.value != old_mutex_value ||
        test_cv_mt.next.value != old_next_value ||
        test_cv_mt.cv[0].sem.value != old_cv_value ||
        wait_queue_empty(&test_cv_mt.cv[0].sem.wait_queue) != old_queue_empty) {
        ok = 0;
    }
    up(&test_cv_mt.mutex);

    if (!ok) {
        monitor_free(&test_cv_mt, 1);
        cprintf("[Test 1] Condition Variable: FAIL (empty signal changed state)\n");
        return;
    }

    pid1 = kernel_thread(test_cv_waiter, NULL, 0);
    pid2 = kernel_thread(test_cv_waiter, NULL, 0);
    if (pid1 <= 0 || pid2 <= 0) {
        monitor_free(&test_cv_mt, 1);
        cprintf("[Test 1] Condition Variable: FAIL (create waiter)\n");
        return;
    }

    /* Both waiters have entered cond_wait and released the monitor. */
    down(&test_cv_ready);
    down(&test_cv_ready);
    down(&test_cv_mt.mutex);
    if (test_cv_mt.cv[0].count != 2) {
        ok = 0;
    }

    /* One signal must wake exactly one waiter and transfer monitor ownership. */
    cond_signal(&test_cv_mt.cv[0]);
    if (test_cv_awake != 1 || test_cv_mt.cv[0].count != 1 ||
        test_cv_mt.next_count != 0) {
        ok = 0;
    }

    /* The second signal wakes the remaining waiter. */
    cond_signal(&test_cv_mt.cv[0]);
    if (test_cv_awake != 2 || test_cv_mt.cv[0].count != 0 ||
        test_cv_mt.next_count != 0) {
        ok = 0;
    }
    up(&test_cv_mt.mutex);

    do_wait(pid1, NULL);
    do_wait(pid2, NULL);
    if (test_cv_waiter_error) {
        ok = 0;
    }
    if (!test_cv_handoff()) {
        ok = 0;
    }
    monitor_free(&test_cv_mt, 1);

    if (ok) {
        cprintf("[Test 1] Condition Variable: PASS (50/50)\n");
    } else {
        cprintf("[Test 1] Condition Variable: FAIL (wake/count/monitor state)\n");
    }
}

