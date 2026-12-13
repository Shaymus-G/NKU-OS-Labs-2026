/* Only included into proc.c in the runner's temporary source copy. */
#include <clock.h>
#include <lab6_sched_bench.h>
#include "lab6-fifo-tests.inc"

#define BENCH_JOBS 3
#define BENCH_EVENTS 8192
#ifndef BENCH_UNIT_ITERATIONS
#define BENCH_UNIT_ITERATIONS 20000000UL
#endif
#ifndef BENCH_SCENARIO
#define BENCH_SCENARIO 0
#endif

struct bench_job {
    struct proc_struct *proc;
    int pid;
    unsigned units, release_tick;
    bool ready, started, queued, done;
    uint64_t ready_at, first_at, last_enqueue, finish_at, waiting, checksum;
    unsigned selections, resched_requests, timer_ticks;
};

struct bench_event {
    uint64_t at, tick;
    int kind, a, b, state, slice, requested;
};

static struct bench_job bench_jobs[BENCH_JOBS];
static struct bench_job *bench_pending;
static struct bench_event bench_events[BENCH_EVENTS];
static unsigned bench_event_count, bench_switch_count, bench_task_switch_count;
static unsigned bench_start_tick;
static bool bench_live, bench_window;
static int bench_prev_state, bench_prev_slice, bench_prev_requested;

static uint64_t
bench_now(void)
{
    uint64_t now;
    asm volatile("rdtime %0" : "=r"(now));
    return now;
}

static struct bench_job *
bench_lookup(const struct proc_struct *proc)
{
    for (unsigned i = 0; i < BENCH_JOBS; i++)
        if (bench_jobs[i].proc == proc && proc != NULL) return &bench_jobs[i];
    return NULL;
}

static void
bench_record(int kind, int a, int b)
{
    assert(bench_event_count < BENCH_EVENTS);
    struct bench_event *event = &bench_events[bench_event_count++];
    event->tick = ticks;
    event->at = bench_now(); event->kind = kind; event->a = a; event->b = b;
    event->state = bench_prev_state; event->slice = bench_prev_slice;
    event->requested = bench_prev_requested;
}

uint32_t
lab6_bench_estimate(const struct proc_struct *proc)
{
    struct bench_job *job = bench_lookup(proc);
    return job == NULL ? 1 : job->units;
}

bool
lab6_bench_hold(struct proc_struct *proc)
{
    if (bench_pending == NULL) return 0;
    bench_pending->proc = proc;
    bench_pending->pid = proc->pid;
    proc->state = PROC_SLEEPING;
    proc->wait_state = 0;
    return 1; /* Do not publish until the benchmark's planned arrival. */
}

void
lab6_bench_enqueue(struct proc_struct *proc)
{
    struct bench_job *job = bench_lookup(proc);
    if (!bench_live || job == NULL) return;
    assert(!job->done && !job->queued);
    uint64_t now = bench_now();
    if (!job->ready) {
        job->ready = 1;
        job->ready_at = now;
        bench_window = 1;
        bench_record(1, job - bench_jobs, proc->pid);
    }
    job->queued = 1;
    job->last_enqueue = now;
    bench_record(2, job - bench_jobs, proc->pid);
}

void
lab6_bench_dispatch(struct proc_struct *proc)
{
    struct bench_job *job = bench_lookup(proc);
    if (!bench_live || job == NULL) return;
    assert(job->queued && job->ready && !job->done);
    uint64_t now = bench_now();
    job->waiting += now - job->last_enqueue;
    job->queued = 0;
    job->selections++;
    bench_record(3, job - bench_jobs, proc->pid);
}

void
lab6_bench_schedule_begin(struct proc_struct *proc)
{
    if (!bench_live) return;
    bench_prev_state = proc->state;
    bench_prev_slice = proc->time_slice;
    bench_prev_requested = proc->need_resched;
    struct bench_job *job = bench_lookup(proc);
    if (job != NULL && proc->state == PROC_RUNNABLE && proc->need_resched)
        job->resched_requests++;
}

void
lab6_bench_switch(struct proc_struct *prev, struct proc_struct *next)
{
    if (!bench_live || !bench_window) return;
    bench_switch_count++;
    if (bench_lookup(prev) != NULL && bench_lookup(next) != NULL)
        bench_task_switch_count++;
    bench_record(4, prev->pid, next->pid);
}

void
lab6_bench_tick(void)
{
    if (!bench_live) return;
    struct bench_job *running = bench_lookup(current);
    if (running != NULL && !running->done) running->timer_ticks++;
    for (unsigned i = 0; i < BENCH_JOBS; i++) {
        struct bench_job *job = &bench_jobs[i];
        if (!job->ready && ticks >= bench_start_tick + job->release_tick)
            wakeup_proc(job->proc);
    }
}

static int
bench_worker(void *arg)
{
    struct bench_job *job = arg;
    assert(!job->started && job->selections > 0 && !job->queued);
    job->first_at = bench_now();
    job->started = 1;
    bench_record(6, job - bench_jobs, current->pid);
    volatile uint64_t value = 1;
    unsigned long iterations = job->units * BENCH_UNIT_ITERATIONS;
    for (unsigned long done = 0; done < iterations;) {
        unsigned long n = iterations - done;
        if (n > 4096) n = 4096;
        for (unsigned long i = 0; i < n; i++)
            value = value * 1664525U + 1013904223U;
        done += n;
        /* Same checkpoint for every policy; FIFO/SJF ticks never request it. */
        if (current->need_resched) schedule();
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    job->checksum = value;
    job->finish_at = bench_now();
    job->done = 1;
    bench_record(5, job - bench_jobs, current->pid);
    local_intr_restore(intr_flag);
    return 0;
}

void
lab6_bench_run(void)
{
    lab6_fifo_tests();
    size_t free_before = nr_free_pages();
    const unsigned lengths[][BENCH_JOBS] = {{4, 4, 4}, {12, 1, 3}, {12, 1, 3}, {12, 3, 1}};
    assert(BENCH_SCENARIO >= 0 && BENCH_SCENARIO < 4);
    for (unsigned i = 0; i < BENCH_JOBS; i++) {
        bench_jobs[i].units = lengths[BENCH_SCENARIO][i];
        bench_jobs[i].release_tick = BENCH_SCENARIO == 2 ? 2 * i : 0;
        bool intr_flag;
        local_intr_save(intr_flag);
        bench_pending = &bench_jobs[i];
        int pid = kernel_thread(bench_worker, &bench_jobs[i], 0);
        bench_pending = NULL;
        local_intr_restore(intr_flag);
        assert(pid > 0 && bench_jobs[i].pid == pid);
        assert(bench_jobs[i].proc->rq == NULL);
        assert(lab6_bench_estimate(bench_jobs[i].proc) == bench_jobs[i].units);
    }
    /* All jobs and estimates exist before the first possible ready event. */
    bool intr_flag;
    local_intr_save(intr_flag);
    bench_start_tick = ticks + 2;
    bench_live = 1;
    local_intr_restore(intr_flag);
    for (unsigned i = 0; i < BENCH_JOBS; i++) {
        int code = -1;
        assert(do_wait(bench_jobs[i].pid, &code) == 0 && code == 0);
    }
    local_intr_save(intr_flag);
    bench_live = 0;
    local_intr_restore(intr_flag);
    assert(nr_process == 2 && initproc->cptr == NULL);
    assert(nr_free_pages() == free_before);
    cprintf("BENCH_CONFIG version=1 scenario=%d jobs=%d unit_iterations=%lu timebase_hz=10000000 checkpoint=4096\n",
            BENCH_SCENARIO, BENCH_JOBS, (unsigned long)BENCH_UNIT_ITERATIONS);
    for (unsigned i = 0; i < BENCH_JOBS; i++) {
        struct bench_job *job = &bench_jobs[i];
        assert(job->done && job->started && !job->queued);
        cprintf("BENCH_JOB id=%d pid=%d estimate=%u release_tick=%u ready=%lu first=%lu finish=%lu waiting=%lu selections=%u resched_requests=%u timer_ticks=%u checksum=%lu\n",
                i, job->pid, job->units, job->release_tick,
                (unsigned long)job->ready_at, (unsigned long)job->first_at,
                (unsigned long)job->finish_at, (unsigned long)job->waiting,
                job->selections, job->resched_requests, job->timer_ticks,
                (unsigned long)job->checksum);
    }
    /* Buffered trace: no serial I/O while the measured jobs execute. */
    for (unsigned i = 0; i < bench_event_count; i++) {
        struct bench_event *event = &bench_events[i];
        cprintf("BENCH_EVENT seq=%u at=%lu tick=%lu kind=%d a=%d b=%d state=%d slice=%d requested=%d\n",
                i, (unsigned long)event->at, (unsigned long)event->tick,
                event->kind, event->a, event->b,
                event->state, event->slice, event->requested);
    }
    cprintf("BENCH_RESULT switches=%u task_switches=%u free_before=%lu free_after=%lu\n",
            bench_switch_count, bench_task_switch_count,
            (unsigned long)free_before, (unsigned long)nr_free_pages());
    cprintf("BENCH_DONE\n");
    for (;;) schedule(); /* init must remain alive; the host stops this demo. */
}
