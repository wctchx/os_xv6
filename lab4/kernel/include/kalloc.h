#ifndef __KALLOC_H
#define __KALLOC_H

#include "types.h"

void*           kalloc(void);
void            kfree(void *);
void            kinit(void);
uint64          freemem_amount(void);

void page_ref_inc(uint64 pa);
void page_ref_dec(uint64 pa);
int page_ref_count(uint64 pa);

#endif