#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

//lab6 function3 2412456
/* Keep a full step well inside the signed half of the uint32_t ring. */
#define BIG_STRIDE (1U << 20)

static int
proc_stride_comp_f(void *a, void *b)
{
    struct proc_struct *p = le2proc(a, lab6_run_pool);
    struct proc_struct *q = le2proc(b, lab6_run_pool);
    uint32_t delta = p->lab6_stride - q->lab6_stride;
    /* The live passes must span less than half a turn. At exactly half
     * a turn there is no unique direction; break that tie as well. */
    if (delta == 0 || delta == 0x80000000U)
        return (p->pid > q->pid) - (p->pid < q->pid);
    return delta > 0x80000000U ? -1 : 1;
}

static void
stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->stride_started = 0;
    rq->stride_floor = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc != idleproc && proc->rq == NULL);
    assert(rq->max_time_slice > 0);
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
        proc->time_slice = rq->max_time_slice;
    /* A new job or a long sleeper can carry an arbitrarily stale key.
     * Keep only credits/debts inside the current one-step window. This
     * cannot change the next pass of a continuously runnable job. */
    if (rq->stride_started && proc->lab6_stride - rq->stride_floor > BIG_STRIDE)
        proc->lab6_stride = rq->stride_floor;
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                         &proc->lab6_run_pool, proc_stride_comp_f);
    proc->rq = rq;
    rq->proc_num++;
}

static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                         &proc->lab6_run_pool, proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL) {
        assert(rq->proc_num == 0);
        return NULL;
    }
    /* schedule() immediately removes this root. Its two subheaps remain
     * ordered and skew_heap_remove only compares nodes in those subheaps. */
    struct proc_struct *p = le2proc(rq->lab6_run_pool, lab6_run_pool);
    rq->stride_started = 1;
    rq->stride_floor = p->lab6_stride;
    uint32_t weight = p->lab6_priority ? p->lab6_priority : 1;
    uint32_t step = BIG_STRIDE / weight;
    p->lab6_stride += step ? step : 1;
    return p;
}

static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
        proc->time_slice--;
    if (proc->time_slice == 0)
        proc->need_resched = 1;
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
