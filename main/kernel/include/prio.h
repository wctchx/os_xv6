#ifndef _PRIO_H
#define _PRIO_H
#include "types.h"
#include "param.h"
#include "proc.h"
#include "list.h"

typedef struct list runQueue;
// runQueue runQueues[NLEVELS];

void    MLFQ_init();
void    MLFQ_enqueue(struct proc *p);
void    MLFQ_dequeue(struct proc *p);
void    MLFQ_motify_priority(struct proc *p, int new_priority);
struct proc* MLFQ_get_next_proc();

#endif