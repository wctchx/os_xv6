#include "kernel/include/types.h"
#include "user.h"

// 同优先级轮转测试：
//   三个子进程都设成 priority 1，各自做一段长时间的纯计算，
//   每做完一段打印一个字母，最后打印 done。
//
// 单 CPU 下观察输出：
//   轮转正常 -> A/B/C 交替出现（例如 A B C A B C ...）
//   没有轮转 -> 一个字母先连续打完（例如 A A A A A B B B ...）
//
// 注意：默认 make run 是 -smp 2，两个 CPU 会同时跑两个进程，
//       看起来也会“交替”，所以要用 CPUS=1 跑。

#define NCHILD 3
#define ROUNDS 5
#define BURN   400000000LL

int
main(void)
{
  for(int i = 0; i < NCHILD; i++){
    int pid = fork();
    if(pid < 0){
      printf("fork failed\n");
      exit(1);
    }
    if(pid == 0){
      set_priority(1);     // 三个孩子同优先级
      set_timeslice(1);    // 让时间片短一点，轮转更容易看出来

      for(int r = 0; r < ROUNDS; r++){
        // 纯计算，尽量不触发系统调用
        volatile long long x = 0;
        for(long long j = 0; j < BURN * (0 + 1); j++)
          x += j;
        printf("%c", 'A' + i);
      }
      printf("\n%c done\n", 'A' + i);
      exit(0);
    }
  }

  int st;
  while(wait(&st) > 0){
    // 等所有孩子退出
  }
  printf("\nrrtest done\n");
  printf("单 CPU 下：同优先级应看到 A/B/C 交替，而不是整块连续输出\n");
  exit(0);
}