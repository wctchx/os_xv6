# Lab4 操作系统实验报告：内存管理与懒分配——从 growproc 到写时复制

## 学号：OS20260220   姓名：王天沆

## 一、实验目的

- 前半段（内存分配）：实现 `brk` / `mmap` / `munmap`，理解进程地址空间是 `[0, sz)` 的一条连续区间，`growproc` 是这条区间的"右边界挪动器"，三个系统调用只是它的不同包装。
- 后半段（懒分配）：把 `sbrk` 改成只抬 `sz`、不分配物理页，在缺页异常里按需补页；理解"承诺 ≠ 兑现"，以及 `scause` / `stval` / `epc` 在异常驱动分配中的角色。
- 扩展 ：实现写时复制（COW），把 `fork` 的整段复制推迟到第一次写；并用实验回答"COW 在什么负载下划算"。

## 二、实验背景与初始认知

**背景**

- xv6 的进程地址空间由 `p->sz` 描述，`[0, sz)` 是用户可访问的范围；`growproc(n)` 通过 `uvmalloc` / `uvmdealloc` 改变这个边界，并在增长时立即分配物理页。
- 内核为每个进程维护**两张页表**：用户表 `p->pagetable` 和内核表 `p->kpagetable`，同一用户虚拟地址在两张表里映射同一个物理页。内核的 `copyout2` / `copyin2` 直接通过内核表 `memmove` 用户地址，因此内核表里的权限位也会影响内核自己。
- `fork` 的 `uvmcopy` 原本逐页 `kalloc` + `memmove`，把父进程的整段地址空间复制给子进程。

**我的初始认知**

- 一开始把 `sz` 当成"已经分配了多少内存"，直到"懒分配"后才明白" `sz` 是承诺、物理页是兑现。
- 对缺页的理解最初停留在"硬件报异常"，后来才区分"谁触发（用户指令）"和"谁处理（内核 trap）"。
- COW 最初被理解成"共享同一页"，但真正的难点是**物理页的所有权与引用计数**。

## 三、实验过程与原理探究

### 3.1 内存分配
- 接口调用层：`sys_brk` ，`sys_sbrk` ，前者实现绝对地址的接口调用，后者实现相对地址(变化量)的接口调用；`sys_mmap` 和 `sys_munmap` 则是前半段的另外两个包装，前者在末尾追加并返回旧 `sz`(映射起点)，后者在末尾收缩并返回 `0`(状态码)。特殊的是，`sys_brk` 在参数为 `0` 的时候表示查询进程的 `sz`；`sys_mmap` 本实验只做匿名映射，只取第二个参数 `length`，`addr`、`prot`、`flags` 这些都没有用上。前半段(eager)里，这几个入口都通过 `growproc` 修改 `sz` 字段，`sys_sbrk` 也是返旧 `sz`；后半段 `sys_sbrk` 改成 lazy 后正向只抬 `sz`，详见 3.2。所以 `brk` / `mmap` / `munmap` 其实就是同一个 `growproc` 的三种包装：`brk` 传绝对值的增量，`mmap` 在末尾追加，`munmap` 在末尾收缩。
- 进程机制层：`growproc` ，其实可以叫做分发层，上层传过来的地址可能为正，也可能为负，正值表示扩大，转调 `uvmalloc` 进行空间分配，负值表示缩小，转调 `uvmdealloc` 进行空间回收。
- 虚拟地址层：`uvmalloc`,`uvmdealloc`，函数对每一虚拟页进行操作，即**分配/回收**物理页，**映射/解除映射**对应的页表项（用户表 `p->pagetable` 和内核表 `p->kpagetable` 各一次），同时，函数也在某次操作失败时，对之前进行过的操作进行逆操作。其中，页表映射交由 `mappages` 执行，解除映射交由 `vmunmap` 执行。
- 硬件操作层：`kalloc`, `kfree`，前者负责将空闲物理页取下来，交由调用者使用（本实验里还会把这一页的 `cow_cnt` 置 1），后者只负责将给定的页面回收，放入空闲页表链中。  

`1` 负责获取参数，并将不同的调用统一交付给 `growproc` 进行操作；`2` 负责将**扩大/缩小**操作分开，并交由不同的函数处理;`3` 负责对每一虚拟页分配对应的物理页并且进行映射，同时分配失败也有相应的退回机制；`4` 只负责和物理内存地址打交道，`找出/放回` 页面。

这些函数合作，完成了虚拟页面大小的修改，页表映射的修改以及物理内存的管理，使用者只需要调用函数，即可直接使用对应的页面，而完全不用担心背后的执行细节。

### 3.2 懒分配
#### 3.2.1 懒分配原因及原理
如果进程申请了地址但是暂时不用，或者只用一部分，就会造成地址空间的极大浪费。因此引入懒分配思想(在数据结构 `线段树` 中，节点的更新同样使用懒更新的机制，使得时间复杂度能大幅度降低，这里思想类似)。  
懒分配，即你申请的时候我承诺给你，但是真正到你使用的时候，我才将物理页面真正的分配给你(兑现)。  
但是，在页面缩小的时候，**必须立刻执行**，因为懒分配如果没有真正分配，会在映射时报错，陷入态可以进行相关处理，而缩小时如果不立即执行，页表中还有映射，进程依旧能访问到数据，仅修改 `sz` 字段使得缩小部分的空间既无人使用，又被人占着，造成内存泄漏。
#### 3.2.2 实现机制与细节
在 `sys_sbrk` 中，需要扩大页面时，只修改 `sz` 字段，不调用 `growproc()` 函数。  
进程在访问页面但无对应的映射时，会陷入异常，此时 `r_scause() == 13 || r_scause() == 15`，前者为读出异常，后者为写入异常(读出和写入在本处并无区别，但是在后面 `COW` 时会有区别)。  
若虚页面 `va` 小于 `sz`，且 `walk` 之后 `PTE_V == 0`，说我之前**承诺**了但并未兑现，因此要在此处真正的为虚页面分配对应的物理页面(kalloc())，完成页表的映射(mappages())，并且在**失败时**进行回滚。  
**注意** 在内核陷入中也需要进行懒分配，因为内核陷入时，访问用户页表使用的 `copyin2 / copyout2` 不用 `walk` 而是直接 `memmove`，因此不映射会直接 `panic`。


### 3.3 扩展：getpgcnt
统计进程中使用的物理页面数。通过 `walkaddr` 直接判断物理页面以及是否有合法的 `U` 和 `V` 属性，`walkaddr` 中调用 `walk` 函数去具体的三级页表中查找物理页面。

### 3.4 扩展：写时复制(COW)
#### 3.4.1 引入 COW 原因
每次 `fork` 出子进程时，都需要将父进程的页表在子进程中重建一遍，每个页表项的虚拟地址映射到新的物理页上。但如果子进程很快 `exit`，或者只用访问而不需要写入内存，那么重建页表的工作就是完全的浪费时间和空间，因此引入写时复制( `COW` )机制。
#### 3.4.2 共享页面计数
我们在只读的情况下想让两个进程同时访问某个页面，那就会产生谁来释放这个页面的问题，因此我们引入共享页面计数 `cow_cnt[]` 数组，映射下标为 `pa` -> `(pa - KERNBASE) / PGSIZE`。  
每个位置记录对应页面号的共享计数量 `cnt`:
- `cnt == 0` ：页面空闲；
- `cnt == 1` ：页面只有一个进程拥有，此时允许在写缺页时恢复 `W` 权限，随后即可写入；
- `cnt > 1 ` ：页面有两个以上访问，此时，所有进程对该页面都没有写入权限。  

`cnt` 变化及对应操作：
- `cnt == 0` -> `cnt == 1`：物理页面被分配，进程对页面拥有 `W` 权限；
- `cnt == 1` -> `cnt > 1` ：父进程 `fork` 出子进程，需要清除父进程的 `W` 权限，然后将子进程的对应虚拟地址映射到同一物理地址，复制父进程权限，修改 `cow_cnt[]` 计数。**如果映射失败**，取消子进程映射，父进程权限**可以不管**，因为陷入以后，根据 `cow_cnt` 自动修改父进程的权限。
- `cnt > 1` -> `cnt == 1` : 页面只有一个进程拥有，此时允许在写缺页时给进程恢复 `W` 权。
- `cnt == 1` -> `cnt == 0` : 此时没有进程占有页面，需要释放 `kfree` 页面。

第二个过程，需要在父进程 `fork` 出子进程时，修改调用的 `uvmcopy` 函数，在函数中清除进程的 `W` 位。
第三、四个过程(即减少共享者)，我将其交由额外的函数 `page_ref_dec` 判断，如果是第三种情况，只需减少计数即可，`W` 权限添加交给陷入函数处理；对于第四种情况，释放页面即可。
#### 3.4.3 实现细节
- 对 `cow_cnt` 封闭，访问和操作只允许调用 `page_ref_inc`、`page_ref_dec` 和 `page_ref_count` 函数，第一个函数增加计数，第二个函数减少计数并且释放页面，第三个函数返回计数值，用户陷入中判断是否需要设置 `W` 权限。访问数组需要持有锁。
- 将释放页面调用的 `kfree` 修改为调用 `page_ref_dec`，**注意**，映射失败将仍然调用 `kfree`，因为只有成功时才会增加页面计数，因此之后分配后的释放才要减少页面计数。
- 陷入处理。这里只需要修改**写入**情况。首先，区分修改权限的标志位情况：
    - `V = 0`：无物理地址，分配即可。
    - `V = 1`: 如下：
    - `U = 0` :守卫页面，防止溢出，无需修改，直接杀死；
    - `U = 1` & `W = 1` :正常页面，不应陷入，直接杀死进程；

    - `U = 1` & `W = 0` : `COW` 页面；`cnt > 1` 时另外分配页面，新页计数由 `kalloc` 置 1，旧页调用 `page_ref_dec`；`cnt == 1` 时只恢复 `W`。  

  **注意**：用户陷入和内核陷入都需要处理。

### 3.5 正确性验证与"假通"

| 测试 | 结果 |
|---|---|
| `mmaptest` | `lab4 test passed` |
| `lazytest` | `lab4 lazy test passed`，无 `unexpected scause` |
| `pgcnttest`（COW 契约段） | `cow: isolation OK`，`pgcnttest passed` |
| `usertests`（COW 内核） | `ALL TESTS PASSED` |

`pgcnttest` 的 COW 段：

```
cow: parent pgcnt before fork = 7
cow: child pgcnt before=7 after=7
cow: parent sees 65 (expect 65), pgcnt after = 7
cow: isolation OK
```

它验证了三件事：`fork` 前后父进程映射数不变；子进程写后自身映射数不变（COW 换的是物理页，不是新增映射）；子进程**仍存活**时父进程读到的仍是 `'A'`，写时隔离成立。

**几种"假通"**

1. **`lazytest` 在 eager 骨架下也会 passed**：它只验证"访问新地址能读写"，不区分页是立即分配还是缺页补的。所以"passed"不等于"真 lazy"，要么口述 `sbrk → fault → 补页 → 重试` 的链，要么用 `pgcnt` 看数字。
2. **`pgcnt` 的数字要先理解它的语义**：它遍历 `[0, sz)` 用 `walkaddr` 数页，而 `walkaddr` 要求 `PTE_U`，所以守卫页（`U = 0`）不计入。启动后 `pgcnt = 2` 而不是 3，差的那一页就是它。它统计的是"用户可访问页数"，不是"全部物理页数"。
3. **`usertests` 全过也不直接证明 COW 是对的**：fork/wait/exec 的测试能发现"共享后写坏别人"的错误，但证明不了"复制被推迟"。真正的证据是内存占用和写时复制的开销，所以才有下面的 `cowbench`。

### 3.6 性能评测：COW vs eager

**方法**

对照组 `~/os/lab4_org` 是除 COW 外的同一份主线代码（eager `fork`，整段复制）。两侧使用同一份 `cowbench`：

1. `fork_nowrite` / `fork_write1` / `fork_writeall`：每轮 4 个子进程，分别不写、写 1 页、写满 128 页；子进程存活时测 `freemem` 下降；
2. `churn_*`：重复 `fork → 子进程干活 → exit → wait`，累积 tick；
3. `sweep_0/25/50/75/100`：同样 300 轮，改变每个子进程写的页数比例。

本移植 `PHYSTOP = 0x80600000`、`KERNBASE = 0x80200000`，内核只管理约 4MB 物理内存；定时器改为 `FREQUENCY = 10000000`、`INTERVAL = FREQUENCY / 100`，QEMU timebase 10MHz，**1 tick = 10ms（100Hz）**。因此堆取 512KB（128 页）；绝对时间仍受 QEMU 和主机负载影响，只做同一轮内的相对比较。

**内存占用（每个子进程）**

| 场景 | COW 内核 | eager 内核 | COW 节省 |
|---|---|---|---|
| fork 后不写 | 52KB | 572KB | 90.9% |
| 写 1 页 | 56KB | 572KB | 90.2% |
| 写满 128 页 | 564KB | 572KB | 1.4% |

**churn 耗时（ticks）**

| 场景 | 轮数 × 子进程 | COW | eager | COW 每轮 | eager 每轮 |
|---|---|---|---|---|---|
| 不写 | 200 × 4 | 29 | 178 | 0.145 | 0.89 |
| 写 1 页 | 100 × 4 | 17 | 89 | 0.17 | 0.89 |
| 写满 | 50 × 4 | 74 | 45 | 1.48 | 0.90 |

**写比例扫描（300 轮 × 4 子进程）**

| 每子进程写入比例 | 页数 | COW/tick | eager/tick |
|---|---|---|---|
| 0% | 0 | 46 | 281 |
| 25% | 32 | 150 | 288 |
| 50% | 64 | 253 | 285 |
| 75% | 96 | 345 | 282 |
| 100% | 128 | 448 | 284 |

**分析**
- eager：三种负载分别是 0.89 / 0.89 / 0.90 tick/轮，几乎不变——因为它在 `fork` 时**不管子进程写不写，把整个用户地址空间（堆、栈、ELF 页）连同页表一起复制**，成本由地址空间大小决定，与写入量无关。
- COW：0.145 / 0.17 / 1.48 tick/轮——成本随"子进程真正写了多少页"移动。不写时只剩共享映射的固定成本；写满时每页一次缺页 + 一次整页复制，反而比 eager 慢约 1.6 倍。

sweep 把这条成本模型画成了两条线：eager 是水平线（281–288 ticks，取 284），COW 近似线性上升，约 `ticks ≈ 46 + 402f`（300 轮 × 4 子进程，`f` 为写比例）。解 `46 + 402f = 284` 得 **f ≈ 0.59**，与 50%–75% 区间的局部插值（约 58%–59%）一致。

换算成单次 `fork`（1200 次）：eager 约 **2.4ms/次**（整个地址空间一起复制，按 128 个堆页分摊约 18.5µs/页），与写多少无关；COW 约 **0.38ms/次**的固定成本，写时复制约 **26µs/页**（缺页陷入 + 复制 + 两张表改 PTE）。所以交叉点由"按页复制的单价差"和"实际写页数"共同决定。

**结论**

1. 内存：COW 在任何写比例下都不比 eager 差；不写时省约 91%，写满时仍少约 8KB——子进程从未写过的 ELF 页（`_cowbench` 的 text+bss 共 1 页）和守卫页仍保持共享；栈页在 `fork` 返回后的函数调用中会被写，因此已经各自复制。
2. 时间：子进程写掉地址空间**约六成（约 59%）以下**时 COW 更快；超过这一比例，eager 的成批复制更省。可以当做实际使用的分界线。
3. 适用场景：`fork` 后很快 `exec` 或退出的子进程（几乎不写）最适合 COW；长期存活且大量写内存的子进程，逐页缺页开销会抵消共享收益。

**局限**：tick 为 10ms，单点量化误差已经很小，但 QEMU/主机负载会带来约 10%–20% 的轮间波动，交叉点仍有约 ±5 个百分点的合理区间（约 55%–65%）；受 4MB 内存限制，堆仅 512KB；只测了 `fork`/`exit` 负载。

## 四、实验思考
1. 内核陷入。  
懒分配开始只完善了用户态陷入，然后运行后 `panic`，这是才知道内核态缺页也需要完善相应的机制，否则内核没有相应的处理方法，只能 **panic**。
2. 守卫页特判。  
内核中补页前必须先用 walk(..., 0) 判断 PTE_V，只有 V=0 才是真正没兑现的 `lazy`，可以分配并映射。这里不能调用 `walkaddr`，因为它会额外检查 `PTE_U` 属性，而内核中 `U = 0`，因此不适用。
3. `COW`实现想法。  
最初想将物理页仍归属于父进程，子进程写时另外复制页面，但发现这样会有父进程无法写入以及父进程先退出的问题。因此采用共享页计数。
4. COW内存陷阱。  
实现 `COW` 机制以后，测试 `usertests` 时遇到 ``panic``，发现是在分配页面过程中(``kalloc``)，`COW` 机制和 `wait` 函数有些冲突：`wait` 要把子进程的退出码 `np->xstate` 通过 `copyout2` 写到父进程 `wait(addr)` 指定的用户地址(通常是父进程栈)，而父进程的栈页这时可能还和子进程 COW 共享(`cnt = 2`)，这次写入会触发内核缺页，需要 `kalloc` 复制一页；但是僵尸子进程还占着内存，系统没有空闲页，内核陷入只能 `panic`。  
这个在 `eager` 版本时，没有内存在 `fork` 时便会显现，因此不会导致内核 `panic` 。  
修复也不复杂：在 `wait` 里先把 `np->xstate` 读出来存成局部变量，再 `freeproc(np)` 把僵尸进程的资源回收掉，最后 `copyout2(addr, &xstate, ...)` 把退出码交给父进程；这时父进程栈页的 `cnt` 已经降到 1，内核缺页只需要恢复 `W`，不需要再 `kalloc` 新页。这样便可以解决内存问题(我倒觉得这个有点像内存泄漏：只分配却无法释放)。 



## 五、实验收获与总结
1. 陷入：用户陷入最多走保底机制，直接杀死，不会影响太大，但是内核陷入遇到未知的情况会直接 `panic` 宕机，因此考虑陷入时，一定要处理好内核态陷入，即使现在的 `COW` 机制使得内核陷入添加大量判断显得臃肿，但是至少应该保证能正常工作，优化或者抽象出函数之后的事。
2. `COW` 难的点不是复制，而是页面释放时机，因此这里添加函数 `page_ref_dec` 处理。还有一个复杂的点是陷入态的大量判断；
    - 读出/写入判断；
    - 页表项( `pte` )为空及有效性判断；
    - `PTE_U` 和 `PTE_W` 属性判断；
    - 共享计数 `cnt` 的判断等等。 

处理也比较复杂，并且涉及两张页表，内存分配失败还要考虑退回等等。



## 六、实验感想

- 经过 `COW` 机制的实现，我现在敢于对内核进行一些大的修改了，只要逻辑正确，并且修改要闭环，每一个可能的点都要考虑到，才能尽可能的完善，少出 BUG 。
- `xv6` 内核中，并没有对内存做出系统性的优化，比如我所思考的，内存耗尽时先尽可能的将僵尸态进程释放掉，以腾出空间(极限内存测试时内核因没有空间而 `panic`，详见 `四、实验思考 4`)。
- 内核也并没有页面替换等机制。这里的内存还是一个非常简陋的内存，作为教学理解也已经足够，但是还有很大的改进优化空间。


## 附：性能评测原始输出

两侧均为 `FREQUENCY = 10000000`、`INTERVAL = FREQUENCY / 100`（1 tick = 10ms，100Hz）。

### COW 内核

```
cowbench: heap=512KB pages=128 children=4 freemem_start=3700KB
cowbench: note 1 tick is coarse on this port; freemem is the main metric
cowbench: heap_ready freemem=3188KB (after 512KB touched)
fork_nowrite: children=4 ticks=1 freemem_drop=208KB per_child=52KB
fork_nowrite: freemem_after_reap=3184KB
fork_write1: children=4 ticks=0 freemem_drop=224KB per_child=56KB
fork_write1: freemem_after_reap=3184KB
fork_writeall: children=4 ticks=1 freemem_drop=2256KB per_child=564KB
fork_writeall: freemem_after_reap=3184KB
churn_nowrite: pages/child=0 rounds=200 children_per_round=4 ticks=29
churn_write1: pages/child=1 rounds=100 children_per_round=4 ticks=17
churn_writeall: pages/child=128 rounds=50 children_per_round=4 ticks=74
sweep_0: pages/child=0 rounds=300 children_per_round=4 ticks=46
sweep_25: pages/child=32 rounds=300 children_per_round=4 ticks=150
sweep_50: pages/child=64 rounds=300 children_per_round=4 ticks=253
sweep_75: pages/child=96 rounds=300 children_per_round=4 ticks=345
sweep_100: pages/child=128 rounds=300 children_per_round=4 ticks=448
cowbench done
```

### eager 内核（对照）

```
cowbench: heap=512KB pages=128 children=4 freemem_start=3708KB
cowbench: note 1 tick is coarse on this port; freemem is the main metric
cowbench: heap_ready freemem=3196KB (after 512KB touched)
fork_nowrite: children=4 ticks=1 freemem_drop=2288KB per_child=572KB
fork_nowrite: freemem_after_reap=3192KB
fork_write1: children=4 ticks=1 freemem_drop=2288KB per_child=572KB
fork_write1: freemem_after_reap=3192KB
fork_writeall: children=4 ticks=0 freemem_drop=2288KB per_child=572KB
fork_writeall: freemem_after_reap=3192KB
churn_nowrite: pages/child=0 rounds=200 children_per_round=4 ticks=178
churn_write1: pages/child=1 rounds=100 children_per_round=4 ticks=89
churn_writeall: pages/child=128 rounds=50 children_per_round=4 ticks=45
sweep_0: pages/child=0 rounds=300 children_per_round=4 ticks=281
sweep_25: pages/child=32 rounds=300 children_per_round=4 ticks=288
sweep_50: pages/child=64 rounds=300 children_per_round=4 ticks=285
sweep_75: pages/child=96 rounds=300 children_per_round=4 ticks=282
sweep_100: pages/child=128 rounds=300 children_per_round=4 ticks=284
cowbench done
```