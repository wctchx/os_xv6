# 学生画像 · lab4 内存管理与懒分配（AI 动态维护）

> 继承 `../lab3/profile.md`（lab3 = 进程调度）。学生不必手动编辑。
> 本 lab 是一个实验的两半：前半段 = 内存分配（立即分配，eager，CP①~③），后半段 = 懒分配（lazy，CP④⑤），选做支线 CP⑥。

## 历史继承
- lab3 的强项：trapframe/ecall/epc、状态机、锁语义已建立；三个调度 CP 自主实现并通过；能自己 build/run。
- lab3 的弱项：验证时习惯口头确认、不贴原始输出；曾出现变量未初始化（`struct proc *p`）。
- 本 lab 需要延续的教学节奏：一次一个概念、先机制后代码；验收必须拿到原始输出；运行通过不等于机制理解。

## 五维达成度
- 器：能自己 `make build` / `make fs` / `make run`；已知 `build` 不更新 `fs.img`、改了 `xv6-user/` 必须 `make fs`；能自己改 `UPROGS` 添加用户程序。
- 技：会用 `argaddr`/`argint`，知道 `mmap`/`munmap` 的 length 在 slot 1；能写用户态测试程序。
- 术：能写对 `brk` 增长/收缩两支；`mmap` 返回旧 sz；`munmap` 返回 0；知道 `growproc` 按 int 正负分流。后半段能写对 lazy 补页（`kalloc`+`memset`+双表 `mappages`、失败 kill/回滚），知道用户表带 `PTE_U`、内核表不带。2026-11-28 进一步：能把同一套补页逻辑搬到内核态入口（`kerneltrap`），理解“用户态 kill、内核态 panic”的处置差异；能写新的 syscall 链路（sysnum/表/桩/原型/UProgs）并写用户态测试。
- 法：理解 `sz` 是右开边界 `[0, sz)`；理解 `brk` 返新边界、`sbrk` 返旧边界、`mmap` 返起点；理解 `mmap` 可由 `brk` 等价实现；理解 lazy 下 `sz` 是承诺、物理页是兑现。2026-11-28 建立：**缺页有三种来源**——没兑现（lazy）、兑现了但权限不对、两张表不一致；只有第一种该补；“有效”用 `PTE_V` 判，不能用 `walkaddr`（它多查 `PTE_U`，守卫页和内核表映射都会被误判）。理解守卫页是“有效但不许用”，故意与 lazy 的“不存在”区分。
- 道：已能区分前半段"承诺即兑现"（eager）与后半段"承诺≠兑现"（lazy）；`getpgcnt` 把“真 lazy”变成数字（sbrk 后不变、触碰 +1）；与 lab5 页面替换的串联未开始，COW 已讲清“从共享到私有”与 lazy“从无到有”的分岔。

## 主线记录
- CP① brk：已完成并自查验证。查询 `addr==0` 返回 `myproc()->sz`；增长/收缩分两支，收缩用 `-(old_addr - addr)`；成功返回新 `sz`。曾反复混淆 `brk` 与 `sbrk` 的返回语义，经表格与追问后纠正。
- CP② mmap：已完成。`argint(1,&length)`、`length<=0` 返回 -1、先记 `old_sz`（曾误写成 `int`，经"超过 2GB 会怎样"追问改为 `uint64`）、`growproc(length)`、返回旧 `sz`。
- CP③ munmap：已完成。`argint(1,&length)`、非正返回 -1、`growproc(-length)`、成功返回 0（曾返回 `myproc()->sz`，经"返回值是状态还是数据"追问纠正）。
- CP④ sys_sbrk 改 lazy：已完成（代码由学生自己写）。正向 `n>=0` 只 `myproc()->sz += n` 不分配；负向仍 `growproc(n)` 真收缩；返回旧 `sz`（`addr` 声明已从骨架的 `int` 改为 `uint64`，是 CP② `int old_sz` 同一坑的第二次出现，学生自行改对）。`growproc` 未被误改。
- CP⑤ usertrap 的 page fault 分支：已完成（2026-11-27，代码由学生自己写），`lazytest` 通过。实现：`scause==13||15` 且 `r_stval() < p->sz` 才补页；`PGROUNDDOWN` 后 `kalloc`+`memset`+两遍 `mappages`（用户表含 `PTE_U`，内核表去掉 `U`）；`kalloc` 失败或任一 `mappages` 失败都 kill 并回滚（内核表失败用 `vmunmap(用户表,1,1)` 撤映射并释放物理页，避免双 free）；`epc` 不动；非 13/15 保留原兜底 `printf`+kill。
  - 过程中纠正的四个控制流漏洞：越界只 printf 未停、`kalloc` 失败后继续 `memset(NULL)`、内核表失败时 `kfree`+`vmunmap(...,1)` 双 free、把兜底 kill 整段注释导致其他异常无人杀。统一用"失败 = 立 flag + 挡住后续步骤"讲通。
  - 曾把对齐方向写成 `PGROUNDUP`（与 `uvmalloc` 内部 `PGROUNDUP(oldsz)` 混淆），代入 `0x5008` 对比 `0x5000/0x6000` 后纠正。曾问"是否直接调 `uvmalloc`"，讲清"补洞 vs 扩边"后改为单页三步。
- CP⑥ 支线（getpgcnt 方向）：已完成（2026-11-28，链路由学生自己接）。
  - 编号 `SYS_pgcnt 31`（`kernel/include/sysnum.h`）；`syscall.c` extern + 函数表 + 名字表；`proc.h` 声明；实现 `kernel/proc.c` 的 `pgcnt()`：遍历 `[0, sz)` 每页，`walkaddr(p->pagetable, cur) != 0` 计数；`user.h` 原型；`usys.pl` 加 `entry("pgcnt")`；Makefile `UPROGS` 加 `$U/_pgcnttest`。
  - 曾漏写 `return cnt;`（lab2 老坑：非 void 函数无返回）与 `int sz = p->sz` 截断（`int old_sz` 同类坑第三次），均已自行改对（`uint64`）。
  - `pgcnttest.c`（AI 按学生要求代写）：`sbrk(3*PGSIZE)` 前/后/逐页触碰后各量一次，断言“sbrk 后不变、每触一页 +1”。
  - **学生决定保留 `walkaddr`**，即故意不统计守卫页（`PTE_U=0`）。语义因此是“用户可访问页数”而非“全部物理页数”。已讨论清楚，学生明确选择不改；后续 AI 不应再劝说改为 `walk`+`PTE_V`，可复述两种语义的差别。
- CP⑥ 的另一方向 COW：未做，学生计划下一次做（2026-11-29）。

## 2026-11-28：usertests 驱动的两处缺陷修复（超出主线验收，机制价值高）
- 学生自主跑完整 `usertests`，最终 `ALL TESTS PASSED`（两处修复见下）。
- **内核态 lazy 缺页（`kernel/trap.c` 的 `kerneltrap`）**：`sbrkarg` 触发 `panic: kerneltrap`，`scause=0xd`、`sepc` 在 `memmove`、`stval=0xf000`。根因：本移植的 `copyin2/copyout2` 直接 `memmove` 用户虚拟地址（kernel 跑在 `kpagetable` 上），lazy 洞在两张表里都没有，内核自己踩空。
  - 学生初版把 `usertrap` 的 lazy 分支原样复制进 `kerneltrap`：无条件 `panic` 紧随其后（补好也崩）、`p` 可能为 NULL、未判“已映射”、越界/已映射仍走补页。
  - 最终实现：`scause 13/15` 且 `p != 0` 且 `stval < p->sz`；两张表 `walk(...,0)` 并判 `PTE_V`，**都无效**才补；补页成功 `return`（不改 `sepc`，由 `kernelvec` 的 `sret` 重试）；`kalloc`/任一 `mappages` 失败、越界、任一表有效 → `panic`。
  - 多轮纠正的控制流：先删掉末尾 `panic` 导致“不该补的情况”原地死循环（`sret` 反复重试同一指令，`killed` 在内核态无效）；后把 `panic` 放回并给成功路径加 `return`。
- **用户态守卫页（`usertrap`）**：`stacktest` 触发 `panic: remap`。根因：`exec.c` 用 `uvmclear(pagetable, sz-2*PGSIZE)` 把守卫页设为 `V=1, U=0`；原 CP⑤ 分支只看“13/15 且 addr<sz”，把守卫页当 lazy 洞补页，`mappages` 撞 `remap`。
  - 修复：补页前先 `walk(p->pagetable, addr, 0)` 判 `PTE_V`；有效 → 不是洞 → 杀进程；无效 → 补页。
  - 纠正的两个坑：C 优先级写成 `(*upte & (PTE_V) == 0)`（实为 `*upte & 0`，恒假）；越界分支设 `killed` 后未挡住后续，`kernmem` 会把内核地址映射进用户表并在 `kpagetable` 撞 `remap`（用户一次违规访问可崩内核）。

## 异常驱动理解（后半段专有）
- 能否口述 sbrk→fault→补映射→重试：已闭环（2026-11-27）。学生能说出 CP④ 只抬 `sz`（承诺）、CP⑤ `kalloc`+两张表映射（兑现）、写缺页 `scause=15`、地址取自 `stval`、补完不改 `epc` 让指令重试；问"`epc+=4` 会怎样"能答"有一条指令没执行，之后可能出错"。
- scause 13/15 区分：已建立（13=读缺页、15=写缺页），并能解释"只接15会导致读操作无人接住"；曾把"硬件报异常"和"内核接住"混为一谈，经纠正区分"触发 vs 处理"
- 假通甄别（passed≠真 lazy）：已建立；本次再确认骨架（eager）下 `lazytest` 也 passed，靠口述链 + `sh` 不再崩来区分
- CP④⑤ 配套是否理解：已通过运行现象建立——CP④ 落地后未做 CP⑤，shell 自身 `malloc→sbrk` 写新堆触发 `scause 0xf` 被杀，`init` 重启 shell；学生能指出"崩的是 sh 不是 brktest"及全局语义变化

## 运行证据
- mmaptest 各步：
  ```
  -> / $ mmaptest
  brk(0) = 0x3000
  mmap returned 0x3000
  mmap read/write OK
  lab4 test passed
  ```
- 自写 brktest（验证 brk 设置分支）：
  ```
  -> / $ brktest
  brk(0) = 0x3000
  brk(heap + page) = 0x4000
  brk read/write OK
  brk(heap) = 0x3000
  brktest passed
  ```
- lazytest 结果（骨架状态，未改 CP④⑤）：
  ```
  -> / $ lazytest
  sbrk returned 0x3000
  lazy alloc read/write OK
  lab4 lazy test passed
  ```
  已确认这是假通：lazytest 不区分 eager/lazy；学生最初预测会失败，经源码分析理解 passed≠真 lazy。
- CP④ 落地、CP⑤ 未做的中间状态（学生自跑）：
  ```
  -> / $ brktest

  usertrap(): unexpected scause 0x000000000000000f pid=2 sh
              sepc=0x0000000000001806 stval=0x0000000000005008
  init: starting sh
  ```
  学生已能解读：0xf=15 写缺页、stval=触发地址、崩的是 sh（`umalloc.c:54` 的 `sbrk` 后写 Header）。
- CP⑤ 落地后（2026-11-27）：
  ```
  -> / $ lazytest
  sbrk returned 0x3000
  lazy alloc read/write OK
  lab4 lazy test passed
  ```
  `brktest` 亦完整跑完、无 `unexpected scause` 打印。注意：`brktest` 自身用 `brk`（eager `growproc`），其读写成败不是 lazy 证据；真正的信号是 `sh` 的 `malloc→sbrk` 写新堆不再被杀。
- 本次两次读数异常已澄清：一次误把 `test` 的输出（`memory left` / `process amount`）当成 `lazytest`，核对 `fs.img` 内两个 `lazytest` 均含正确字符串；一次串口丢字符导致 `exec lazytest failed`，第三次输入正常后通过。
- pgcnttest（CP⑥，2026-11-28）：
  ```
  -> / $ pgcnttest
  pgcnt = 2, brk(0) = 0x3000
  after sbrk: pgcnt = 2, brk(0) = 0x6000
  after touch page 0: pgcnt = 3
  after touch page 1: pgcnt = 4
  after touch page 2: pgcnt = 5
  pgcnttest passed
  ```
  已解释初始值 2 的来源：该程序 ELF `MemSiz=0xb30`（代码/数据 1 页）+ 栈 2 页 = 3 页物理页；`walkaddr` 因守卫页 `PTE_U=0` 漏计 1，故报 2。学生知情并选择保留该语义。
- usertests（2026-11-28，修复内核态缺页与守卫页分支后）：`ALL TESTS PASSED`。`sbrkarg`、`stacktest`、`kernmem` 均 OK。

## 提示分寸记录
- 最常用提示等级：L1 反问 + L2 指区域；概念混淆时用表格对照。
- 本次有效手法：把具体数值代入源码（`mappages` 的 `a/last`、`0x5008` 的 `PGROUNDDOWN` vs `PGROUNDUP`）让学生自己算出结果；用运行现象（`unexpected scause 0xf`、崩的是 `sh` 不是 `brktest`）讲全局语义；用"承诺/兑现"框住 lazy；用"失败 = 立 flag + 挡住后续步骤"纠正三处控制流漏洞；用 `sstatus.SUM=0` 解释内核表为何不能带 `PTE_U`；用 `vmunmap` 的 `do_free` 参数解释第二次失败为何不能再 `kfree`。2026-11-28 新增：用 ELF program header（`MemSiz=0xb30`）算出程序物理页数，解释 `pgcnt=2` 与 3 的差异；用“缺页三种来源”表把“查页表”从流程变成证据；把 `panic` 判定树画出来（补成功 return / 其余 panic）；用 `target/kernel.sym` 定位 `sepc` 落在 `memmove`；用“内核态没有返回 -1 的路”解释 kill 与 panic 的分工。
- C 语言细节是本 lab 后半段的主要障碍，需持续盯：`(*pte & PTE_V) == 0` 的括号（写成 `*pte & (PTE_V) == 0` 恒假）；无符号 `addr <= 0` 抓不到 `(uint64)-1`，必须先转 `long`；`sbrk` 用户侧返回 `char*` 而非 `uint64`；非 void 函数漏 `return`（lab2 老坑复发一次）；`int` 接 `uint64 sz`（第三次同类）。
- 术语纠正记录：把"页大小"说成"页表大小"；曾把"硬件报异常"与"内核接住"混为一谈；曾在 `int addr` 上重犯 `mmap` 的 `int old_sz` 老坑（已自行改 `uint64`）。
- 代码代写记录：`pgcnttest.c` 由学生明确要求后 AI 代写（首次）；内核 `kerneltrap`/`usertrap` 的修改全部由学生自己写。
- 是否出现"运行通但机制讲不清"：出现过（`munmap` 返回值、`mmap` 的 `int old_sz`），均经追问修正。
- 学生明确要求 AI 不得主动改代码（已写入 CLAUDE.md 硬规则 11）。

## 给 lab5（页面替换）AI 的建议
- 可加速的地方：syscall 参数模板、`growproc` 路径、分两支处理参数差异已熟；`scause`/`stval`/`sepc` 重试链路已闭环，且已在**用户态与内核态两个入口**都实现过（`usertrap` + `kerneltrap`），可直接迁移到页面替换的缺页处理；“有效/无效”用 `walk`+`PTE_V` 判定、双页表同步映射、失败回滚已建立。新增 syscall 全链路（sysnum/表/桩/原型/UProgs）也走过一遍。
- 需重点补的地方：失败路径上的资源回滚仍会漏（双 free、悬挂 PTE、失败后继续往下执行），进入 lab5 前应继续用"每个失败点已做了什么、要撤什么"自检；C 语言细节反复出错（优先级/无符号比较/指针类型/漏 return/int 截断），建议每次动手前先让他说出“这个变量的类型和取值范围”；内核态与用户态的处置差异（kill vs panic）需继续巩固。
- growproc/sz 理解是否到位：前后半段均已到位。
- 异常驱动机制是否可复用：已可复用（sbrk→fault→补映射→重试），lab5 可在此之上讲“页框不够时置换谁”。`kerneltrap` 的 lazy 分支是 lab5 换页故障处理的现成模板；`pgcnt()` 可作为 lab5 页框统计/置换统计的起点（注意其 `walkaddr` 语义不含守卫页）。
- 下次起点：COW（写时复制）。已讲清它与 lazy 的分岔——“lazy 从无到有，COW 从共享到私有”；入口相同（缺页），证据不同（有无 `PTE_V`）；难点在物理页所有权/引用计数。学生已表示次日做。

## 2026-11-29：CP⑥ COW 进行中（设计已定，代码未完成）

- **判据**：不新增 COW 位。本移植里用户可见的 `W=0` 页只来自 COW；守卫页靠 `U=0` 区分。trap 写缺页：`U=0` → kill；`U=1` 且 `W=0` → COW（`cnt>1` 复制，`cnt==1` 只恢复 `W`）。
- **引用计数**：全局 `int` 数组按物理页号索引，`(pa - KERNBASE) / PGSIZE`，QEMU 下 1024 项。数组、单独一把锁、`kalloc` 成功时置 1、`pg_put`（锁内减一，减到 0 才在锁外 `kfree`，避免与 `kmem.lock` 死锁）都放 `kalloc.c`，声明对齐 `kfree`（`include/kalloc.h`、`include/defs.h`）。
- **释放漏斗**：`vm.c:242` 的 `vmunmap(do_free)` 改调 `pg_put`，一处覆盖 `uvmfree` / `uvmdealloc` / trap 回滚 / 内核栈 `kvmfree`。B 组四个“新页失败”点（`vm.c:302/391`、`trap.c:139/262`）可不改：页尚未共享、`cnt=1`，但要确认。
- **双表**：内核表也要清 `W`（`copyout2` 走 `kpagetable` 的用户 VA）。因此 `kerneltrap` 要加 COW 分支（失败 `panic`），`usertrap` 对应失败 kill。
- **`uvmcopy` 签名**改为 `(uold, unew, kold, knew, sz)`；`fork` 调用点、`include/vm.h`、`include/defs.h`（原 3 参声明已过期）同步成 5 参。
- **待改四处（学生要求记住）**，针对第二版 `uvmcopy` 草稿：
  1. 循环里缺计数 +1，应放在两道 `mappages` 都成功之后。
  2. 两个失败分支 `vmunmap` 范围错：`i / PGSIZE` 只到第 `i-1` 页，不含刚映射的第 `i` 页；应先 `vmunmap(unew, i, 1, 0)` 撤当前页，再 `goto err`，`err` 处理 `[0, i)`。
  3. `kpte` 无效时不能 `continue`：此时 `unew` 已有第 `i` 页映射，属两表不一致；应撤当前页并 `goto err`。
  4. `err` 中顺序应先 `vmunmap(knew, ..., 0)` 再 `vmunmap(unew, ..., 1)`，先拆内核表再释放物理页。
- 代码代写记录：`uvmcopy` 由学生自己写，AI 只 review。

## 2026-11-30：CP⑥ COW 完成，usertests 全过

- **代码状态**：`uvmcopy` 共享父页 + 两表清 W + 两表都成功才 `get_page`；`kalloc.c` 的 `cow_cnt`/`cow_lock`（`kinit` 已 `initlock`、`kalloc` 置 1、`get_page`/`put_page`/`get_page_count`，锁内取快照、锁外判 0 再 `kfree`）；`usertrap` COW 分支（U=0 守卫杀、U=1&W=1 杀、U=1&W=0 走 COW，`cnt==1` 置 W、`cnt>1` 复制并改两表）；`kerneltrap` COW 分支（`has_user && has_kernel` + 同 PA + `scause==15` + `kpte` W=0；`cnt==1` 置两表 W、`cnt>1` 复制改两表，成功 `return`，失败 `panic`）。
- **学生自己发现并修的问题**：usertrap 里把 U 判反（`flag & PTE_U` 当守卫页）——用“`uvmclear` 清哪一位”纠正；两表一致性（`kpte` NULL/`!V`/不同 PA）——AI 代改一处；`cnt<=0` 兜底——AI 代改；`mappages` 对有效叶子 `panic("remap")` → 改为直接改写 PTE；`kerneltrap` 处理成功漏 `return`（会掉到 panic）；`cnt==1` 应改 `kpte`（内核重试走内核表），学生曾答 `upte`。
- **重复出现的坑（第三次“快照不用”）**：`put_page` 存了 `cnt` 又读 `cow_cnt[idx]`；`wait` 存了 `xstate` 又传 `&np->xstate`。两次都经“存快照就只认快照”纠正。
- **`wait` 重排（超出 lab 主线的修复）**：`proc.c:500–510` 改为 `int xstate = np->xstate; freeproc(np); copyout2(addr, &xstate, ...)`。解决 `sbrkfail` 的 `kerneltrap: kalloc failed`——僵尸还占着内存时 `copyout2` 写父进程栈（COW，`cnt=2`）需要新页 → OOM。提前 `freeproc` 后父进程栈页 `cnt=1`，内核缺页只恢复 W、不再分配。代价：`copyout2` 失败时僵尸已被回收。
- **运行证据**：`usertests` 全部通过（含 `execout`、`sbrkfail`）；学生随后口头确认 `mmaptest`/`lazytest` 回归也全部通过（未贴原始输出）。
- **已知边界**：内核态 COW 复制时 `kalloc` 失败仍 `panic`（按参考设计；`sbrkfail` 场景已由 `wait` 重排绕开）。`kerneltrap` 里 `printf("pid: %d, name: %s")` 调试打印未清，接住任何异常都会打印。
- **有效手法**：把具体数值代入（`i=0x3000` 时 `vmunmap` 走了几页）；用 `target/kernel` + `addr2line` 把 panic 回溯翻成调用链（`wait`→`copyout2`→`kerneltrap`）；用“失败点有没有返回路”区分 `kill`/`-1`/`panic`；用 `uvmclear` 只清 U、`uvmcopy` 只清 W 的事实排除“本来 W=0”的可能。
- **学生状态**：CP⑥ 后期信息量过载，明确要求 AI 代改两处（kpte 校验、cnt<=0 兜底）；其余代码自己写。COW 机制已能口述，但“快照/失败路径”仍是弱点。
- **下次起点**：① 回归 `mmaptest`、`lazytest`；② 用 COW 验证程序（或 `pgcnttest`）把“fork 后页数不变、写后 +1”变成数字证据；③ 清理 `kerneltrap` 调试打印；④ 进入 lab5 前可复用 `cow_cnt`/`put_page` 的引用计数与两个 trap 入口的缺页处理。

### 2026-11-30 收尾：COW 验证 + 性能对照

- **`pgcnttest` 扩展（COW 契约段）**：fork 前后 pgcnt 都是 7；子进程写 `page[0]='X'` 后自身 pgcnt 仍 7；父进程在子进程存活期间读到 65（`'A'`）→ `cow: isolation OK`，`pgcnttest passed`。（这段在 eager 下也成立，验的是契约；COW 是否真延迟由 cowbench 证明。）
- **`cowbench`（新程序，已进 UPROGS）**：`PHYSTOP=0x80600000`、`KERNBASE=0x80200000`，内核只管理约 4MB，故 heap=512KB、children=4。三组 fork_*（子进程睡住，量 freemem 下降）+ 三组 churn_*（重复 fork/exit/wait，累积 tick）。
- **COW 内核实测**：`fork_nowrite/write1/writeall` 的 `per_child` = 52KB / 56KB / 564KB；`after_reap` 稳定回 3184KB（关 pipe 后无漂移）；churn ticks：nowrite(200×4)=1、write1(100×4)=0、writeall(50×4)=5。
- **`~/os/lab4_org`（新建，主线 CP①~⑤ + 保留 cowbench，无 COW/pgcnt/额外修复）实测**：三组 `per_child` 全部 572KB；after_reap 3192KB；churn ticks：nowrite=11、write1=6、writeall=3。
- **对照结论**：不写时 COW 内存省 ~91%、fork 吞吐约 11×；写一页仍省 ~90%；写满时内存与 eager 持平（564 vs 572KB），且因每页一次缺页，churn 反而慢 ~1.7×（5 vs 3 ticks）。tick≈0.195s（INTERVAL 1.95M / 10MHz），数值只作趋势。
- **遗留**：lab4 的 `kerneltrap` 调试 printf 仍在（学生想改成 `p==0` panic，未落盘）；`~/os/lab4_org/lab4/` 有一份重复骨架副本；`cowbench` 里的 tick 分辨率受限于本移植定时器。