#ifndef __KERN_SCHEDULE_LAB6_SCHED_BENCH_H__
#define __KERN_SCHEDULE_LAB6_SCHED_BENCH_H__

#include <defs.h>
struct proc_struct;

/* SJF integration contract: declared work units, available before first enqueue.
 * Non-benchmark processes have estimate 1; priority remains an independent weight.
 * A future SJF implementation may include this header without enabling the demo.
 */
#ifdef LAB6_SCHED_BENCH
uint32_t lab6_bench_estimate(const struct proc_struct *proc);
bool lab6_bench_hold(struct proc_struct *proc);
void lab6_bench_enqueue(struct proc_struct *proc);
void lab6_bench_dispatch(struct proc_struct *proc);
void lab6_bench_schedule_begin(struct proc_struct *proc);
void lab6_bench_switch(struct proc_struct *prev, struct proc_struct *next);
void lab6_bench_tick(void);
void lab6_bench_run(void) __attribute__((noreturn));
#else
static inline uint32_t
lab6_bench_estimate(const struct proc_struct *proc)
{
    return 1;
}
#endif

#endif
