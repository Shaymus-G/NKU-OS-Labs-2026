/* Included before check_sync only in the temporary regression image.
 * Use real waiters, with barriers instead of guessed sleep durations. */
static semaphore_t entered, granted, release;
static int diner(void *arg)
{
    int i = (uintptr_t)arg;
    up(&entered);
    phi_take_forks_condvar(i);
    up(&granted);
    down(&release);
    phi_put_forks_condvar(i);
    return 0;
}

static int queue_diner(int i)
{
    int pid = kernel_thread(diner, (void *)(uintptr_t)i, 0);
    assert(pid > 0);
    down(&entered);
    down(&mt.mutex);
    assert(state_condvar[i] == HUNGRY && mt.cv[i].count == 1);
    assert(!wait_queue_empty(&mt.cv[i].sem.wait_queue));
    phi_leave_monitor();
    return pid;
}

static void balanced(void)
{
    assert(mt.next_count == 0 && mt.next.value == 0 && mt.mutex.value == 1);
    assert(wait_queue_empty(&mt.next.wait_queue) && wait_queue_empty(&mt.mutex.wait_queue));
    for (int i = 0; i < N; i++) {
        assert(state_condvar[i] == THINKING && mt.cv[i].count == 0);
        assert(mt.cv[i].sem.value == 0 && wait_queue_empty(&mt.cv[i].sem.wait_queue));
    }
}

static void check_phi_edges(void)
{
    monitor_init(&mt, N);
    sem_init(&entered, 0);
    sem_init(&granted, 0);
    sem_init(&release, 0);
    for (int i = 0; i < N; i++) {
        /* Both neighbours eat. Releasing just one side must not suffice. */
        phi_take_forks_condvar(LEFT);
        phi_take_forks_condvar(RIGHT);
        int pid = queue_diner(i);
        phi_put_forks_condvar(LEFT);
        down(&mt.mutex);
        assert(state_condvar[i] == HUNGRY && mt.cv[i].count == 1);
        assert(!try_down(&granted));
        phi_leave_monitor();
        phi_put_forks_condvar(RIGHT);
        down(&granted);
        up(&release);
        assert(do_wait(pid, NULL) == 0);
        balanced();

        /* One diner holds both forks. Its two neighbours can then eat together. */
        phi_take_forks_condvar(i);
        int left = queue_diner(LEFT), right = queue_diner(RIGHT);
        phi_put_forks_condvar(i);
        down(&granted);
        down(&granted);
        down(&mt.mutex);
        assert(state_condvar[LEFT] == EATING && state_condvar[RIGHT] == EATING);
        assert(state_condvar[i] == THINKING);
        phi_leave_monitor();
        up(&release);
        up(&release);
        assert(do_wait(left, NULL) == 0 && do_wait(right, NULL) == 0);
        balanced();
    }
    monitor_free(&mt, N);
    cprintf("[phi] both blockers, two grants and balanced monitor x5 PASS\n");
}
