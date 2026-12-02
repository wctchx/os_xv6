#ifndef __SYSNUM_H
#define __SYSNUM_H

// System call numbers
#define SYS_fork         1
#define SYS_exit         2
#define SYS_wait         3
#define SYS_pipe         4
#define SYS_read         5
#define SYS_kill         6
#define SYS_exec         7
#define SYS_fstat        8
#define SYS_chdir        9
#define SYS_dup         10
#define SYS_getpid      11
#define SYS_sbrk        12
#define SYS_sleep       13
#define SYS_uptime      14
#define SYS_open        15
#define SYS_write       16
#define SYS_remove      17
#define SYS_trace       18
#define SYS_sysinfo     19
#define SYS_mkdir       20
#define SYS_close       21
#define SYS_test_proc   22
#define SYS_dev         23
#define SYS_readdir     24
#define SYS_getcwd      25
#define SYS_rename      26

// lab4 新增 syscall 号（前半段·内存分配 主线 CP①~③，链路已预填，
// 实现挖空在 kernel/sysproc.c；后半段·懒分配 CP④~⑤ 不新增 syscall，复用 sbrk）
#define SYS_brk         27   // CP① oscomp brk(0) 语义
#define SYS_mmap        28   // CP② 匿名内存映射
#define SYS_munmap      29   // CP③ 解除映射
#define SYS_pgcnt       31   // CP⑤ 统计当前进程占用的物理页数

// Scheduler syscalls (merged from lab3)
#define SYS_set_timeslice 32
#define SYS_set_priority  33

#endif
#define SYS_halt 30
