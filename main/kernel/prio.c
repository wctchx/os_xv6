#include "./include/prio.h"
#include "./include/spinlock.h"

typedef struct list runQueue;
static runQueue runQueues[NLEVELS];
static struct spinlock runq_lock;

void 
MLFQ_init() {
    initlock(&runq_lock, "runq_lock");
    for (int i = 0; i < NLEVELS; i++) {
        list_init(&runQueues[i]);
    }
}

// It is assumed that the caller holds the proc's lock
// before acquiring the runq_lock.
void 
MLFQ_enqueue(struct proc *p) {
    acquire(&runq_lock);
    list_insert_back(&runQueues[p->priority], p);
    release(&runq_lock);
}

void MLFQ_dequeue(struct proc *p) {
    acquire(&runq_lock);
    list_remove(p);
    release(&runq_lock);
}

void 
MLFQ_motify_priority(struct proc *p, int new_priority) {

    if(new_priority < PRIORITY_TOP)
        new_priority = PRIORITY_TOP;
    else if(new_priority > PRIORITY_LOW)
        new_priority = PRIORITY_LOW;

    acquire(&p->lock);
    acquire(&runq_lock);
    int inque = !list_empty(&p->list);
    if (inque) {
        list_remove(p);
    }
    p->priority = new_priority;
    if (inque && p->state == RUNNABLE) {
        list_insert_back(&runQueues[p->priority], p);
    }
    release(&runq_lock);
    release(&p->lock);
}

struct proc*
MLFQ_get_next_proc(){
    acquire(&runq_lock);
    for(int prio = PRIORITY_TOP; prio <= PRIORITY_LOW; prio++){
        if(!list_empty(&runQueues[prio])){
            // Can not try to acquire the proc's lock here,
            // because we are already holding the runq_lock.
            struct proc *p = list_pop_front(&runQueues[prio]);
            release(&runq_lock);
            return p;
        }
    }
    release(&runq_lock);
    return NULL;
}