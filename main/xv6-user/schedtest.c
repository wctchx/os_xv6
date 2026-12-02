#include "kernel/include/types.h"
#include "user.h"

// 优先级调度测试：设 priority 1/2/3，priority 1 应最先 done。
// 子进程使用一个足够长的静态时间片，避免动态优先级老化把三个进程
// 都降到同一级，从而让静态优先级顺序可观察。
int
main(void)
{
  if(set_timeslice(10) < 0) {
    printf("set_timeslice FAILED\n");
    exit(1);
  }
  printf("set_timeslice OK\n");

  for(int i = 0; i < 3; i++) {
    int pid = fork();
    if(pid < 0) {
      printf("fork failed\n");
      exit(1);
    }
    if(pid == 0) {
      if(set_priority(i + 1) < 0) {
        printf("set_priority FAILED\n");
        exit(99);
      }
      // 长切片：本测试只观察静态优先级，不希望老化改变它。
      set_timeslice(100000);

      volatile long long x = 0;
      for(long long j = 0; j < 5000000LL; j++) x += j;
      printf("process priority %d done\n", i + 1);
      exit(i + 1);
    }
  }
  // 父进程等所有子进程
  int status;
  while(wait(&status) > 0) {
    // 等所有子进程退出
  }
  printf("scheduler test done\n");
  printf("priority 1 should finish first, priority 3 last\n");
  exit(0);
}
