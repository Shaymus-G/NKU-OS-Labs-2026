/* Compiled only in the temporary tree created by check-lab6-c.py. */
#include <proc.h>
#include <default_sched.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct proc_struct tasks[5];

static void
reset_tasks(void)
{
    memset(tasks, 0, sizeof(tasks));
    for (int i = 0; i < 5; i++) {
        tasks[i].pid = 100 + i;
        tasks[i].lab6_priority = i + 1;
        list_init(&tasks[i].run_link);
    }
}

static void
check_stride(void)
{
    struct sched_class *s = &stride_sched_class;
    struct run_queue q;
    struct proc_struct *a = &tasks[0], *b = &tasks[1], *c = &tasks[2];
    reset_tasks();
    s->init(&q);
    assert(s->pick_next(&q) == NULL && q.max_time_slice == MAX_TIME_SLICE);
    a->lab6_stride = 0xfffffff0U;
    b->lab6_stride = 4;
    c->lab6_stride = 6;
    a->time_slice = 2;
    b->time_slice = -1;
    c->time_slice = MAX_TIME_SLICE + 1;
    a->lab6_priority = 0;
    s->enqueue(&q, b);
    s->enqueue(&q, a);
    s->enqueue(&q, c);
    assert(a->time_slice == 2 && b->time_slice == MAX_TIME_SLICE);
    assert(c->time_slice == MAX_TIME_SLICE && q.proc_num == 3);
    s->dequeue(&q, b);  /* non-root */
    assert(!b->rq && !b->lab6_run_pool.parent && !b->lab6_run_pool.left &&
           !b->lab6_run_pool.right);
    s->enqueue(&q, b);
    assert(s->pick_next(&q) == a && a->lab6_stride == (1U << 20) - 16);
    assert(a->rq == &q && q.proc_num == 3);
    s->dequeue(&q, a);
    s->enqueue(&q, a);
    b->lab6_priority = ~0U;
    assert(s->pick_next(&q) == b && b->lab6_stride == 5);
    s->dequeue(&q, b);
    s->dequeue(&q, c);
    s->dequeue(&q, a);
    assert(!q.proc_num && !q.lab6_run_pool && !s->pick_next(&q));
    s->proc_tick(&q, a);
    assert(!a->need_resched && a->time_slice == 1);
    s->proc_tick(&q, a);
    s->proc_tick(&q, a);
    assert(a->need_resched && a->time_slice == 0);
    cprintf("C stride: wrap, zero/extreme weight, reuse, interior removal and tick PASS\n");

    reset_tasks();
    /* A sleeper missed more than half the ring. It rejoins at the floor. */
    a->lab6_stride = 0x90000000U;
    s->init(&q);
    s->enqueue(&q, a);
    assert(s->pick_next(&q) == a);
    s->dequeue(&q, a);
    s->enqueue(&q, a);
    s->enqueue(&q, b);
    assert(b->lab6_stride == 0x90000000U && s->pick_next(&q) == b);
    s->dequeue(&q, b);
    s->dequeue(&q, a);
    cprintf("C stride: late arrival outside active pass window PASS\n");

    s->init(&q);
    reset_tasks();
    unsigned count[5] = {0};
    for (int i = 4; i >= 0; i--) s->enqueue(&q, &tasks[i]);
    for (int n = 0; n < 150000; n++) {
        struct proc_struct *p = s->pick_next(&q);
        if (!n) assert(p == a);  /* equal passes, lowest PID */
        assert(p && p->rq == &q && q.proc_num == 5);
        s->dequeue(&q, p);
        count[p - tasks]++;
        s->enqueue(&q, p);
    }
    for (int i = 0; i < 5; i++) {
        unsigned target = (i + 1) * 10000;
        assert(count[i] >= target - 2 && count[i] <= target + 2);
        s->dequeue(&q, &tasks[i]);
    }
    assert(!q.proc_num && !s->pick_next(&q));
    cprintf("C stride: 150000 picks %u %u %u %u %u PASS\n",
            count[0], count[1], count[2], count[3], count[4]);
}

static void
check_jobs(struct sched_class *s)
{
    struct run_queue q;
    reset_tasks();
    s->init(&q);
    assert(!s->pick_next(&q));
    for (int i = 2; i >= 0; i--) s->enqueue(&q, &tasks[i]);
    s->dequeue(&q, &tasks[1]);
    s->enqueue(&q, &tasks[1]);
    int order[] = {2, 0, 1};
    for (int i = 0; i < 3; i++) {
        struct proc_struct *p = s->pick_next(&q);
        assert(p == &tasks[order[i]] && p->rq == &q);
        s->dequeue(&q, p);
        assert(!p->rq && list_empty(&p->run_link));
        for (int t = 0; t < 100; t++) s->proc_tick(&q, p);
        assert(!p->need_resched);
        p->need_resched = 1;
        s->proc_tick(&q, p);
        assert(p->need_resched);
    }
    assert(!q.proc_num && !s->pick_next(&q));
    cprintf("C %s: stable default, reuse, empty and non-preemption PASS\n", s->name);
}

static void
check_cfs(void)
{
    struct sched_class *s = &cfs_sched_class;
    struct run_queue q;
    struct proc_struct *a = &tasks[0], *b = &tasks[1], *c = &tasks[2];
    reset_tasks();
    s->init(&q);
    assert(!s->pick_next(&q));
    q.min_vruntime = 100;
    b->vruntime = 200;
    s->enqueue(&q, b);
    s->enqueue(&q, a);
    s->enqueue(&q, c);
    assert(a->vruntime == 100 && c->vruntime == 100);
    assert(s->pick_next(&q) == a && q.proc_num == 3);
    s->dequeue(&q, a);
    a->lab6_priority = 0;
    a->exec_start -= 10000000;
    s->proc_tick(&q, a);
    assert(a->need_resched && a->vruntime >= 10000000ULL * 1024);
    assert(q.min_vruntime == 100);
    s->enqueue(&q, a);
    assert(s->pick_next(&q) == c);
    s->dequeue(&q, c);
    assert(s->pick_next(&q) == b && q.min_vruntime == 200);
    s->dequeue(&q, b);
    b->exec_start -= 10000000;
    s->account(&q, b);
    assert(b->vruntime >= 10000000ULL * 512 && b->vruntime < a->vruntime);
    s->proc_tick(&q, b);
    assert(!b->need_resched && q.min_vruntime == b->vruntime);
    s->enqueue(&q, c);
    assert(c->vruntime == q.min_vruntime);  /* returning sleeper */
    s->dequeue(&q, a);
    s->dequeue(&q, c);
    b->need_resched = 1;
    s->proc_tick(&q, b);
    assert(b->need_resched && !q.proc_num && !s->pick_next(&q));
    cprintf("C CFS: placement, stable ties, weighted time, preemption, sleeper floor PASS\n");
}

void lab6_c_tests(void)
{
    check_stride();
    check_jobs(&sjf_sched_class);
    check_jobs(&hrrn_sched_class);
    check_cfs();
    cprintf("C callbacks PASS\n");
}
