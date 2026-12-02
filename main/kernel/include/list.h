#ifndef _LIST_H
#define _LIST_H

struct proc;
struct list{
    struct list *nextlist;
    struct list *prevlist;
};

#ifndef offsetof
#define offsetof(type, member) __builtin_offsetof(type, member)
#endif  

#ifndef container_of
#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))
#endif

#define LIST_HEAD_INIT(name) { &(name), &(name) }

void            list_init(struct list *list);
void            list_insert_front(struct list *list, struct proc *p);
void            list_insert_back(struct list *list, struct proc *p);
struct  proc *  list_pop_front(struct list *list);
int             list_remove(struct proc *p);
int             list_empty(struct list *list);
#endif