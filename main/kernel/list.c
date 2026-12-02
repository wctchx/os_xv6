#include "./include/types.h"
#include "./include/list.h"
#include "./include/proc.h"


void 
list_init(struct list *list) {
  list->nextlist = list;
  list->prevlist = list;
}

void 
list_insert_front(struct list *list, struct proc *p) {
    struct list *node = &p->list;

    node->nextlist = list->nextlist;
    node->prevlist = list;
    list->nextlist->prevlist = node;
    list->nextlist = node;
}

void 
list_insert_back(struct list *list, struct proc *p) {
    struct list *node = &p->list;

    node->nextlist = list;
    node->prevlist = list->prevlist;
    list->prevlist->nextlist = node;
    list->prevlist = node;
}

struct proc *
list_pop_front(struct list *list) {
    if (list_empty(list)) {
        return NULL;
    }
    struct list *node = list->nextlist;
    struct proc *p = container_of(node, struct proc, list);
    list_remove(p);
    return p;
}

int 
list_remove(struct proc *p) {
    struct list *node = &p->list;

    // the node is not in any list, return -1
    if(node->nextlist == node){
        return -1;
    }

    node->prevlist->nextlist = node->nextlist;
    node->nextlist->prevlist = node->prevlist;
    node->nextlist = node;
    node->prevlist = node;
    return 0;
}

int 
list_empty(struct list *list) {
    return list->nextlist == list;
}