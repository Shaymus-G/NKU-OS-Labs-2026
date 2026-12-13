/* Lab6 Challenge 1, 2412456. Both policies run to a voluntary scheduling
 * point. They share arrival order and use estimates declared before wakeup. */
#include <assert.h>
#include <clock.h>
#include <default_sched.h>
#include <lab6_sched_bench.h>
#include <proc.h>

static void
job_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->lab6_run_pool = NULL;
}

static void
job_enqueue(struct run_queue *rq, struct proc_struct *p)
{
    assert(p != idleproc && p->rq == NULL && list_empty(&p->run_link));
    p->ready_tick = ticks;
    list_add_before(&rq->run_list, &p->run_link);
    p->rq = rq;
    rq->proc_num++;
}

static void
job_dequeue(struct run_queue *rq, struct proc_struct *p)
{
    assert(p->rq == rq && rq->proc_num > 0 && !list_empty(&p->run_link));
    list_del_init(&p->run_link);
    p->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
pick_job(struct run_queue *rq, bool hrrn)
{
    struct proc_struct *best = NULL;
    uint32_t best_length = 0;
    uint64_t now = ticks;
    list_entry_t *head = &rq->run_list;
    for (list_entry_t *le = list_next(head); le != head; le = list_next(le)) {
        struct proc_struct *p = le2proc(le, run_link);
        uint32_t length = lab6_bench_estimate(p);
        if (!length) length = 1;
        /* HRRN maximizes 1 + wait / length. Compare exactly, keeping the
         * earliest enqueue on ties, even for waits beyond 32 bits. */
        if (!best || (hrrn ?
            (unsigned __int128)(now - p->ready_tick) * best_length >
            (unsigned __int128)(now - best->ready_tick) * length :
            length < best_length)) {
            best = p;
            best_length = length;
        }
    }
    return best;
}

static struct proc_struct *
sjf_pick_next(struct run_queue *rq)
{
    return pick_job(rq, 0);
}

static struct proc_struct *
hrrn_pick_next(struct run_queue *rq)
{
    return pick_job(rq, 1);
}

static void
job_tick(struct run_queue *rq, struct proc_struct *p)
{
    /* Do not preempt or cancel a pending explicit reschedule. */
}

struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler",
    .init = job_init,
    .enqueue = job_enqueue,
    .dequeue = job_dequeue,
    .pick_next = sjf_pick_next,
    .proc_tick = job_tick,
};

struct sched_class hrrn_sched_class = {
    .name = "HRRN_scheduler",
    .init = job_init,
    .enqueue = job_enqueue,
    .dequeue = job_dequeue,
    .pick_next = hrrn_pick_next,
    .proc_tick = job_tick,
};
