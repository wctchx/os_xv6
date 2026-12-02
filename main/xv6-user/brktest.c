#include "kernel/include/types.h"
#include "user.h"
const uint64 page = 4096;

int 
main(void)
{
    uint64 heap = brk(0);
    printf("brk(0) = 0x%x\n", heap);
    
    uint64 addr = brk(heap + page);
    if(addr <= 0){
        printf("brk(heap + page) failed\n");
        exit(1);
    }
    printf("brk(heap + page) = 0x%x\n", addr);

    char *ptr = (char *)heap;
    ptr[0] = 'A';
    ptr[page - 1] = 'Z';
    if(ptr[0] != 'A' || ptr[page - 1] != 'Z') {
        printf("brk read/write FAILED\n");
        exit(1);
    }
    printf("brk read/write OK\n");

    addr = brk(heap);
    if(addr <= 0){
        printf("brk(heap) failed\n");
        exit(1);
    }
    printf("brk(heap) = 0x%x\n", addr);

    ptr[-1] = '0';
    if(ptr[-1] != '0') {
        printf("brk read/write after shrink FAILED\n");
        exit(1);    
    }
    printf("brk read/write after shrink OK\n");

    printf("brktest passed\n");
    exit(0);
}