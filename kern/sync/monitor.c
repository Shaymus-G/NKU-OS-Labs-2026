#include <stdio.h>
#include <monitor.h>
#include <kmalloc.h>
#include <assert.h>


// Initialize monitor.
void     
monitor_init (monitor_t * mtp, size_t num_cv) {
    int i;
    assert(num_cv>0);
    mtp->next_count = 0;
    mtp->cv = NULL;
    sem_init(&(mtp->mutex), 1); //unlocked
    sem_init(&(mtp->next), 0);
    mtp->cv =(condvar_t *) kmalloc(sizeof(condvar_t)*num_cv);
    assert(mtp->cv!=NULL);
    for(i=0; i<num_cv; i++){
        mtp->cv[i].count=0;
        sem_init(&(mtp->cv[i].sem),0);
        mtp->cv[i].owner=mtp;
    }
}

// Free monitor.
void
monitor_free (monitor_t * mtp, size_t num_cv) {
    kfree(mtp->cv);
}

//lab7 function1 2412559
void
cond_wait(condvar_t *cvp) {
    monitor_t *mtp = cvp->owner;

    // Register before releasing ownership so a signal cannot be lost.
    cvp->count++;
    if (mtp->next_count > 0) {
        up(&mtp->next);
    } else {
        up(&mtp->mutex);
    }
    down(&cvp->sem);
    // The signaler handed us the monitor; do not acquire mutex again.
    cvp->count--;
}

void
cond_signal(condvar_t *cvp) {
    monitor_t *mtp = cvp->owner;

    // Empty signals are discarded, rather than saved as semaphore permits.
    if (cvp->count > 0) {
        mtp->next_count++;
        up(&cvp->sem);
        down(&mtp->next);
        mtp->next_count--;
    }
}
