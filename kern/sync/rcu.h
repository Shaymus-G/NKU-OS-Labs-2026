#ifndef __KERN_SYNC_RCU_H__
#define __KERN_SYNC_RCU_H__

#include <checked_mutex.h>

/* Single-hart, sleepable read sections. A domain and its immutable payload
 * must stay alive for all readers. Use one zeroed token per nested read. */
typedef struct {
    void *published;
    unsigned epoch, readers[2];
    checked_mutex_t writer;
    semaphore_t drained;
} rcu_domain_t;

typedef struct {
    rcu_domain_t *domain;
    struct proc_struct *reader;
    unsigned epoch;
} rcu_token_t;

void rcu_init(rcu_domain_t *domain, void *initial);
const void *rcu_read_lock(rcu_domain_t *domain, rcu_token_t *token);
void rcu_read_unlock(rcu_token_t *token);

/* Publish a distinct, fully initialized object (or NULL to remove).
 * Blocks until previous readers leave. Caller owns the retired object on
 * return. Do not update from within a read section on the same domain. */
void *rcu_replace(rcu_domain_t *domain, void *next);

#endif
