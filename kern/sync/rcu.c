/* Lab7 Challenge 2, 2412456. Two generations, one writer per domain. */
#include <rcu.h>
#include <proc.h>
#include <sync.h>

void
rcu_init(rcu_domain_t *domain, void *initial)
{
    domain->published = initial;
    domain->epoch = 0;
    domain->readers[0] = domain->readers[1] = 0;
    checked_mutex_init(&domain->writer, "rcu.writer");
    sem_init(&domain->drained, 0);
}

const void *
rcu_read_lock(rcu_domain_t *domain, rcu_token_t *token)
{
    bool flags;
    local_intr_save(flags);
    assert(!token->domain);
    token->reader = current;
    token->domain = domain;
    token->epoch = domain->epoch;
    domain->readers[token->epoch]++;
    const void *value = domain->published;
    asm volatile ("" ::: "memory");
    local_intr_restore(flags);
    return value;
}

void
rcu_read_unlock(rcu_token_t *token)
{
    bool flags;
    local_intr_save(flags);
    asm volatile ("" ::: "memory");
    rcu_domain_t *domain = token->domain;
    unsigned slot = token->epoch;
    assert(domain && token->reader == current && domain->readers[slot]);
    token->domain = NULL;
    token->reader = NULL;
    domain->readers[slot]--;
    /* Only the last reader of a retired generation owes a notification. */
    if (slot != domain->epoch && domain->readers[slot] == 0)
        up(&domain->drained);
    local_intr_restore(flags);
}

void *
rcu_replace(rcu_domain_t *domain, void *next)
{
    checked_lock(&domain->writer);
    bool flags;
    local_intr_save(flags);
    unsigned old = domain->epoch;
    void *retired = domain->published;
    assert(!next || next != retired);
    assert(domain->readers[old ^ 1] == 0);
    asm volatile ("" ::: "memory");
    domain->published = next;
    domain->epoch = old ^ 1;
    bool wait = domain->readers[old] != 0;
    local_intr_restore(flags);

    /* A last reader arriving before down() leaves a semaphore permit.
     * The writer lock prevents reuse of the old slot during this wait. */
    if (wait)
        down(&domain->drained);
    assert(!domain->readers[old]);
    checked_unlock(&domain->writer);
    return retired;
}
