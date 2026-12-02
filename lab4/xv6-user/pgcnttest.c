#include "kernel/include/types.h"
#include "user.h"

// CP⑥ 支线验收程序：用 pgcnt 把"承诺 vs 兑现"变成可测量的数字。
//   sbrk 之后：页数不变（只抬 sz，不分配物理页）
//   第一次触摸每一页之后：页数 +1（缺页补页）
// 注意：本测试在 eager（立即分配）骨架下会失败，这正是它和 lazytest 的区别。

#define PGSIZE 4096
#define NPAGES 3

// ---------------- COW section ----------------
// 验证 fork 之后的写时复制契约：
//   1. fork 不改变任何一方的映射数量（pgcnt 不变）；
//   2. 子进程写自己那份，父进程仍看到原值（隔离）；
//   3. 子进程写完，它自己的映射数量也不变（COW 换的是物理页，不是新增映射）。
// 注意：这三条在 eager fork 下同样成立，所以它证明的是"契约"，
// 不能单独证明"复制被推迟"；是否真的推迟，看 cowbench 的内存数字。
static int
cow_check(void)
{
  int fds[2], pid;
  char sync;

  char *page = sbrk(2 * PGSIZE);
  if((long)page < 0){
    printf("cow: sbrk failed\n");
    return -1;
  }
  page[0] = 'A';
  page[PGSIZE] = 'B';          // 触碰，确保两页都已兑现
  int p0 = pgcnt();
  printf("cow: parent pgcnt before fork = %d\n", p0);

  if(pipe(fds) < 0){
    printf("cow: pipe failed\n");
    return -1;
  }
  if((pid = fork()) < 0){
    printf("cow: fork failed\n");
    return -1;
  }

  if(pid == 0){
    int c0 = pgcnt();
    page[0] = 'X';             // 真 COW：这一写触发复制
    int c1 = pgcnt();
    printf("cow: child pgcnt before=%d after=%d\n", c0, c1);
    char ok = (c0 == p0 && c1 == p0) ? 1 : 0;
    write(fds[1], &ok, 1);     // 无论成败都写，别让父进程卡在 read
    if(!ok)
      exit(1);
    for(;;)                    // 保持存活，让父进程在共享期间检查
      sleep(1);
  }

  if(read(fds[0], &sync, 1) != 1){
    printf("cow: child did not report\n");
    kill(pid);
    wait(0);
    return -1;
  }

  // 子进程仍存活：如果它的写落到了共享页，这里读到的就是 'X'
  int p1 = pgcnt();
  int ok = (sync == 1) && (page[0] == 'A') && (p1 == p0);
  printf("cow: parent sees %d (expect 65), pgcnt after = %d\n", page[0], p1);

  kill(pid);
  wait(0);

  if(!ok){
    printf("cow: isolation FAILED\n");
    return -1;
  }
  printf("cow: isolation OK\n");
  return 0;
}

int
main(void)
{
  int before, after;

  before = pgcnt();
  if(before < 0){
    printf("pgcnt failed\n");
    exit(1);
  }
  printf("pgcnt = %d, brk(0) = 0x%x\n", before, brk(0));

  // 承诺 3 页：lazy 下只抬 sz，不分配物理页
  char *mem = sbrk(NPAGES * PGSIZE);
  if((long)mem < 0){
    printf("sbrk failed\n");
    exit(1);
  }

  after = pgcnt();
  printf("after sbrk: pgcnt = %d, brk(0) = 0x%x\n", after, brk(0));
  if(after != before){
    printf("pgcnttest failed: sbrk allocated pages (not lazy)\n");
    exit(1);
  }

  // 逐页触摸：每碰一页应该 +1
  for(int i = 0; i < NPAGES; i++){
    mem[i * PGSIZE] = (char)('a' + i);
    after = pgcnt();
    printf("after touch page %d: pgcnt = %d\n", i, after);
    if(after != before + i + 1){
      printf("pgcnttest failed: expected %d pages, got %d\n",
             before + i + 1, after);
      exit(1);
    }
  }

  if(cow_check() < 0){
    printf("pgcnttest failed: cow section\n");
    exit(1);
  }

  printf("pgcnttest passed\n");
  exit(0);
}