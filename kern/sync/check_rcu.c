/* Lab7 Challenge 2, 2412456. Readers span two real publications. */
#if defined(LAB7_CHALLENGE) && LAB7_CHALLENGE == 1
#include <assert.h>
#include <check_sync.h>
#include <kmalloc.h>
#include <proc.h>
#include <rcu.h>
#include <stdio.h>

struct record {
    unsigned version, inverse;
};

static rcu_domain_t domain;
static semaphore_t ready, release_reader;
static unsigned reclaimed;

static struct record *
new_record(unsigned version)
{
    struct record *p = kmalloc(sizeof(*p));
    assert(p);
    p->version = version;
    p->inverse = ~version;
    return p;
}

static void
verify_record(const struct record *p, unsigned version)
{
    assert(p && p->version == version && p->inverse == ~version);
}

static int
slow_reader(void *arg)
{
    rcu_token_t token = {0};
    const struct record *old = rcu_read_lock(&domain, &token);
    verify_record(old, 1);
    up(&ready);
    down(&release_reader);
    assert(reclaimed == 0);
    verify_record(old, 1);
    rcu_read_unlock(&token);
    return 0;
}

static int
publish(void *arg)
{
    unsigned version = (uintptr_t)arg;
    struct record *replacement = new_record(version);
    up(&ready);
    struct record *old = rcu_replace(&domain, replacement);
    verify_record(old, version - 1);
    kfree(old);
    reclaimed++;
    cprintf("[rcu] retired v%u after grace period\n", version - 1);
    return 0;
}

void
check_rcu(void)
{
    sem_init(&ready, 0);
    sem_init(&release_reader, 0);
    reclaimed = 0;
    rcu_init(&domain, new_record(1));
    rcu_token_t t1 = {0}, t2 = {0};
    const struct record *v1 = rcu_read_lock(&domain, &t1);
    int reader = kernel_thread(slow_reader, NULL, 0);
    assert(reader > 0);
    down(&ready);
    int writer1 = kernel_thread(publish, (void *)2, 0);
    assert(writer1 > 0);
    down(&ready);
    /* Each worker runs to a blocking point before init resumes. */
    assert(!wait_queue_empty(&domain.drained.wait_queue));
    const struct record *v2 = rcu_read_lock(&domain, &t2);
    verify_record(v1, 1);
    verify_record(v2, 2);
    assert(v1 != v2 && domain.readers[0] == 2 && domain.readers[1] == 1);
    cprintf("[rcu] two readers retain v1, new reader sees v2 PASS\n");

    int writer2 = kernel_thread(publish, (void *)3, 0);
    assert(writer2 > 0);
    down(&ready);
    assert(find_proc(writer2)->waiting_on == &domain.writer);
    rcu_read_unlock(&t1);
    assert(domain.readers[0] == 1 && reclaimed == 0);
    up(&release_reader);
    assert(do_wait(reader, NULL) == 0);
    assert(do_wait(writer1, NULL) == 0);
    assert(reclaimed == 1);
    verify_record(v2, 2);  // v2 did not extend the v1 grace period
    cprintf("[rcu] overlapping readers and serialized writers PASS\n");
    rcu_read_unlock(&t2);
    assert(do_wait(writer2, NULL) == 0 && reclaimed == 2);

    /* Exercise repeated epoch reuse and the no-reader fast path. */
    for (unsigned i = 4; i <= 67; i++) {
        struct record *retired = rcu_replace(&domain, new_record(i));
        verify_record(retired, i - 1);
        kfree(retired);
        reclaimed++;
    }
    struct record *last = rcu_replace(&domain, NULL);
    verify_record(last, 67);
    kfree(last);
    reclaimed++;
    assert(rcu_read_lock(&domain, &t1) == NULL);
    rcu_read_unlock(&t1);
    assert(reclaimed == 67 && !domain.readers[0] && !domain.readers[1]);
    assert(!domain.writer.owner && domain.writer.gate.value == 1);
    assert(!domain.drained.value && wait_queue_empty(&domain.drained.wait_queue));
    cprintf("[rcu] 67 objects reclaimed, empty domain and balanced permits PASS\n");
}
#endif
