/* Lab6 Challenge 2, 2412456. Single-hart, classic CFS model.
 * A sorted intrusive list suffices for this lab's small run queues. */
#include <assert.h>
#include <default_sched.h>
#include <proc.h>

#define VRUNTIME_SCALE 1024ULL

static uint64_t
cfs_now(void)
{
    uint64_t now;
    asm volatile("rdtime %0" : "=r"(now));
    return now;
}

static void
cfs_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
    rq->min_vruntime = 0;
}

static struct proc_struct *
cfs_first(struct run_queue *rq)
{
    if (list_empty(&rq->run_list))
        return NULL;
    return le2proc(list_next(&rq->run_list), run_link);
}

/* Called with interrupts disabled, including at yield, block, exit and
 * weight changes. Only the running task accrues service; it is off-list. */
static void
cfs_account(struct run_queue *rq, struct proc_struct *p)
{
    uint64_t now = cfs_now(), elapsed = now - p->exec_start;
    p->exec_start = now;
    if (elapsed) {
        uint32_t weight = p->lab6_priority ? p->lab6_priority : 1;
        uint64_t charge = elapsed * VRUNTIME_SCALE / weight;
        p->vruntime += charge ? charge : 1;
    }
    struct proc_struct *first = cfs_first(rq);
    uint64_t floor = p->vruntime;
    if (first && first->vruntime < floor)
        floor = first->vruntime;
    if (floor > rq->min_vruntime)
        rq->min_vruntime = floor;
}

static void
cfs_enqueue(struct run_queue *rq, struct proc_struct *p)
{
    assert(p != idleproc && !p->rq && list_empty(&p->run_link));
    if (p->vruntime < rq->min_vruntime)
        p->vruntime = rq->min_vruntime;
    list_entry_t *head = &rq->run_list, *le = list_next(head);
    while (le != head && le2proc(le, run_link)->vruntime <= p->vruntime)
        le = list_next(le);
    list_add_before(le, &p->run_link);
    p->rq = rq;
    rq->proc_num++;
}

static void
cfs_dequeue(struct run_queue *rq, struct proc_struct *p)
{
    assert(p->rq == rq && rq->proc_num && !list_empty(&p->run_link));
    list_del_init(&p->run_link);
    p->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
cfs_pick_next(struct run_queue *rq)
{
    struct proc_struct *p = cfs_first(rq);
    if (p) {
        assert(p->vruntime >= rq->min_vruntime);
        rq->min_vruntime = p->vruntime;
        p->exec_start = cfs_now();
    }
    return p;
}

static void
cfs_tick(struct run_queue *rq, struct proc_struct *p)
{
    cfs_account(rq, p);
    struct proc_struct *first = cfs_first(rq);
    if (first && p->vruntime >= first->vruntime)
        p->need_resched = 1;
}

struct sched_class cfs_sched_class = {
    .name = "CFS_scheduler",
    .init = cfs_init,
    .enqueue = cfs_enqueue,
    .dequeue = cfs_dequeue,
    .pick_next = cfs_pick_next,
    .proc_tick = cfs_tick,
    .account = cfs_account,
};
