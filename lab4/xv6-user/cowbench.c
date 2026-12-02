#include "kernel/include/types.h"
#include "kernel/include/sysinfo.h"
#include "user.h"

// COW 性能 / 内存占用基准。
// 同一份源码在"有 COW / 无 COW"两个内核上各跑一次，对比输出即可。
//
// 三个场景，每组 fork NCHILD 个子进程，子进程做完自己的事就睡住：
//   fork_nowrite  : 子进程只 fork，不写      —— COW 只花页表/内核栈/trapframe
//   fork_write1   : 子进程写 1 页            —— COW 每子多复制 1 页
//   fork_writeall : 子进程把整片堆写一遍     —— COW 复制量与 eager 相同
//
// 输出：
//   ticks         : uptime() 的 tick 差（本移植 tick 较粗，只看趋势）
//   freemem_drop  : fork 之后空闲内存下降多少 KB（主要指标）
//   per_child     : 平均每个子进程占用多少 KB
//
// 另外跑三组 churn_*：重复 fork → 子进程干活 → exit → wait，
// 把时间累积到能跨过 tick 的量级，看 fork 吞吐的差异。
// 最后跑 sweep_0/25/50/75/100：同样 300 轮，子进程写不同比例的堆，
// 用来找 COW 与 eager 的时间交叉点（实测约在"写掉一半"附近）。
//
// 前提：父进程先 touch_all() 把堆兑现，否则 fork 时没有页可共享/复制。

#define PGSIZE   4096
// 注意：本移植 PHYSTOP=0x80600000、KERNBASE=0x80200000，
// 内核只管理约 4MB 物理内存（不是 QEMU 的 -m 128M），
// 所以基准必须在这个预算内：堆 + 子进程复制量都要小。
#define HEAP_KB  512
#define NPAGES   (HEAP_KB * 1024 / PGSIZE)
#define NCHILD   4

static char *heap;

static void
touch_all(void)
{
  for(int i = 0; i < NPAGES; i++)
    heap[i * PGSIZE] = (char)i;
}

static void
run(char *name, int mode)   // 0: 不写  1: 写 1 页  2: 写全部
{
  int fds[2];
  int pids[NCHILD];
  int made = 0;
  char sync;
  struct sysinfo s0, s1;
  int t0, t1;

  if(pipe(fds) < 0){
    printf("cowbench: pipe failed\n");
    exit(1);
  }

  sysinfo(&s0);
  t0 = uptime();

  for(int i = 0; i < NCHILD; i++){
    int pid = fork();
    if(pid < 0)
      break;
    pids[made++] = pid;
    if(pid == 0){
      if(mode == 1)
        heap[0] = 1;
      else if(mode == 2)
        touch_all();
      write(fds[1], "x", 1);
      for(;;)
        sleep(1);
    }
  }

  for(int i = 0; i < made; i++)
    read(fds[0], &sync, 1);

  t1 = uptime();
  sysinfo(&s1);

  long drop = (long)s0.freemem - (long)s1.freemem;
  int per = made ? (int)(drop / made / 1024) : 0;
  printf("%s: children=%d ticks=%d freemem_drop=%dKB per_child=%dKB\n",
         name, made, t1 - t0, (int)(drop / 1024), per);

  for(int i = 0; i < made; i++){
    kill(pids[i]);
    wait(0);
  }

  sysinfo(&s1);
  printf("%s: freemem_after_reap=%dKB\n", name, (int)(s1.freemem / 1024));

  close(fds[0]);
  close(fds[1]);
}

// 反复 fork/退出/回收，用来测"fork 吞吐"。
// 子进程写 pages 页：0 = 不写；NPAGES = 写满整片堆。
// 同样 rounds 下扫不同的 pages，就能找到 COW 与 eager 的时间交叉点。
static void
churn(char *name, int pages, int rounds)
{
  int t0 = uptime();

  for(int r = 0; r < rounds; r++){
    int made = 0;
    for(int i = 0; i < NCHILD; i++){
      int pid = fork();
      if(pid < 0)
        break;
      made++;
      if(pid == 0){
        for(int k = 0; k < pages; k++)
          heap[k * PGSIZE] = 1;
        exit(0);
      }
    }
    for(int i = 0; i < made; i++)
      wait(0);
  }

  int t1 = uptime();
  printf("%s: pages/child=%d rounds=%d children_per_round=%d ticks=%d\n",
         name, pages, rounds, NCHILD, t1 - t0);
}

int
main(void)
{
  struct sysinfo s;

  sysinfo(&s);
  printf("cowbench: heap=%dKB pages=%d children=%d freemem_start=%dKB\n",
         HEAP_KB, NPAGES, NCHILD, (int)(s.freemem / 1024));
  printf("cowbench: note 1 tick is coarse on this port; freemem is the main metric\n");

  heap = sbrk(HEAP_KB * 1024);
  if((long)heap < 0){
    printf("cowbench: sbrk failed\n");
    exit(1);
  }
  touch_all();
  sysinfo(&s);
  printf("cowbench: heap_ready freemem=%dKB (after %dKB touched)\n",
         (int)(s.freemem / 1024), HEAP_KB);

  run("fork_nowrite", 0);
  run("fork_write1", 1);
  run("fork_writeall", 2);

  // 时间分辨率：本移植 tick 很粗，靠重复来累积
  churn("churn_nowrite", 0, 200);
  churn("churn_write1", 1, 100);
  churn("churn_writeall", NPAGES, 50);

  // 交叉点扫描：同样 rounds，改变每个子进程写多少页。
  // 在 COW 内核上，写比例越高越慢；eager 内核三组应基本一样。
  churn("sweep_0",     0,              300);
  churn("sweep_25",    NPAGES / 4,     300);
  churn("sweep_50",    NPAGES / 2,     300);
  churn("sweep_75",    NPAGES * 3 / 4, 300);
  churn("sweep_100",   NPAGES,         300);

  printf("cowbench done\n");
  exit(0);
}