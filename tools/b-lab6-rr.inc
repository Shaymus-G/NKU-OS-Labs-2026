/* Included only in an isolated test copy, before init_main. */
#include <default_sched.h>

static void
b_rr_tests(void)
{
    struct run_queue q;
    struct proc_struct p[3];
    memset(&q, 0, sizeof(q));
    memset(p, 0, sizeof(p));
    default_sched_class.init(&q);
    assert(q.max_time_slice == MAX_TIME_SLICE && q.proc_num == 0);
    assert(default_sched_class.pick_next(&q) == NULL);
    for (int i = 0; i < 3; i++) {
        list_init(&p[i].run_link);
        p[i].pid = 100 + i;
        p[i].state = PROC_RUNNABLE;
        p[i].lab6_priority = 10 - i;
    }
    p[0].time_slice = -1;
    p[1].time_slice = MAX_TIME_SLICE + 1;
    p[2].time_slice = 2;
    for (int i = 0; i < 3; i++) default_sched_class.enqueue(&q, &p[i]);
    assert(q.proc_num == 3 && p[0].rq == &q && p[2].rq == &q);
    assert(p[0].time_slice == MAX_TIME_SLICE);
    assert(p[1].time_slice == MAX_TIME_SLICE && p[2].time_slice == 2);
    assert(default_sched_class.pick_next(&q) == &p[0]);
    assert(default_sched_class.pick_next(&q) == &p[0] && q.proc_num == 3);

    /* Remove a middle member, then put it at the tail with its remainder. */
    default_sched_class.dequeue(&q, &p[1]);
    assert(p[1].rq == NULL && list_empty(&p[1].run_link) && q.proc_num == 2);
    p[1].time_slice = 3;
    default_sched_class.enqueue(&q, &p[1]);
    int order[] = {0, 2, 1};
    for (int i = 0; i < 3; i++) {
        assert(default_sched_class.pick_next(&q) == &p[order[i]]);
        default_sched_class.dequeue(&q, &p[order[i]]);
    }
    assert(q.proc_num == 0 && default_sched_class.pick_next(&q) == NULL);
    assert(p[1].time_slice == 3);

    p[0].time_slice = 2;
    p[0].need_resched = 0;
    default_sched_class.proc_tick(&q, &p[0]);
    assert(p[0].time_slice == 1 && !p[0].need_resched);
    default_sched_class.proc_tick(&q, &p[0]);
    assert(p[0].time_slice == 0 && p[0].need_resched);
    default_sched_class.proc_tick(&q, &p[0]);
    assert(p[0].time_slice == 0);  /* No negative underflow. */
    default_sched_class.enqueue(&q, &p[0]);
    assert(p[0].time_slice == MAX_TIME_SLICE);
    default_sched_class.dequeue(&q, &p[0]);
    cprintf("B RR: order, ownership, remainder, limits and tick boundaries PASS\n");
}
