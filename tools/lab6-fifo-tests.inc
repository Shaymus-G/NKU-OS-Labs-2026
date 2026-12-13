/* Local queues only; the live scheduler queue is never replaced. */
#include <default_sched.h>

static void
lab6_fifo_tests(void)
{
    struct run_queue rq;
    struct proc_struct p[3];
    memset(&rq, 0, sizeof(rq));
    memset(p, 0, sizeof(p));
    fifo_sched_class.init(&rq);
    assert(rq.proc_num == 0 && fifo_sched_class.pick_next(&rq) == NULL);
    for (int i = 0; i < 3; i++) {
        list_init(&p[i].run_link);
        p[i].state = PROC_RUNNABLE;
        p[i].lab6_priority = 3 - i;
        fifo_sched_class.enqueue(&rq, &p[i]);
    }
    assert(rq.proc_num == 3);
    assert(fifo_sched_class.pick_next(&rq) == &p[0]);
    assert(fifo_sched_class.pick_next(&rq) == &p[0] && rq.proc_num == 3);
    fifo_sched_class.dequeue(&rq, &p[1]);
    assert(p[1].rq == NULL && list_empty(&p[1].run_link));
    fifo_sched_class.enqueue(&rq, &p[1]);
    int order[] = {0, 2, 1};
    for (int i = 0; i < 3; i++) {
        assert(fifo_sched_class.pick_next(&rq) == &p[order[i]]);
        fifo_sched_class.dequeue(&rq, &p[order[i]]);
    }
    assert(rq.proc_num == 0 && fifo_sched_class.pick_next(&rq) == NULL);
    p[0].time_slice = 1;
    for (int i = 0; i < 100; i++) fifo_sched_class.proc_tick(&rq, &p[0]);
    assert(p[0].time_slice == 1 && !p[0].need_resched);
    p[0].time_slice = 0;
    fifo_sched_class.proc_tick(&rq, &p[0]);
    assert(!p[0].need_resched);
    p[0].need_resched = 1;
    fifo_sched_class.proc_tick(&rq, &p[0]);
    assert(p[0].need_resched);
    cprintf("FIFO TEST: order, reuse, ownership, empty and non-preemptive tick PASS\n");
}
