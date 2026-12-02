# lab4：内存管理与懒分配——从「承诺即兑现」到「承诺后兑现」

**一个实验的两半**：前半段 = **内存分配（立即分配，eager）**，新增 3 个内存管理 syscall `brk`（heap 顶语义）/ `mmap`（匿名映射简化版）/ `munmap`（解除映射），链路预填，学生聚焦 `sysproc.c` 实现（复用 growproc）；后半段 = **懒分配（lazy）**，把 `sbrk` 改成只抬 `sz`、不分配物理页，并在 `usertrap` 的 page fault 分支里补上延迟到的映射。两段合起来是一条完整的内存主线：先学会"承诺就兑现"，再学会"先承诺、后兑现"。

## 怎么开始

1. **先过 lab0~lab3**（环境 + syscall 链路 + 进程管理 + 进程调度）
2. 读 `lab4-实验指导书-v3.md` 了解进程地址空间、立即分配与 lazy 原理 + page fault
3. 按 `AI-CHECKPOINT` 顺序做题（路径 `~/Desktop/xv6开头的实验仓库/lab4`，实验仓库 = 桌面上以 xv6 开头的文件夹，路径以实际为准；代码树根目录 `lab4/`）：
   - **主线 CP①~CP⑤**（必做，五个）：`sys_brk` → `sys_mmap` → `sys_munmap` → `sys_sbrk` 改 lazy → `usertrap` 的 page fault 分支
   - **支线 CP⑥**（可选）：COW + `getpgcnt`，以及完整 mmap / VMA 进阶方向（+ oscomp 适配 + 平台提交）
4. 用 Claude Code 辅助：进目录自动加载 `CLAUDE.md`，AI 先问后写
5. 验收：在 shell 跑 `mmaptest` 和 `lazytest`，分别看到 "lab4 test passed" / "lab4 lazy test passed"

## 文件说明

| 文件 | 用途 |
|------|------|
| `lab4-实验指导书-v3.md` | 任务说明 + 知识点 + 验收（学生主读） |
| `CLAUDE.md` | AI 行为约束（填空/修改题模式 + CP④⑤ 配套 + 假通甄别） |
| `kernel/sysproc.c` | CP①~③ 挖空（`sys_brk` / `sys_mmap` / `sys_munmap`）；CP④ 修改题（`sys_sbrk` 改 lazy，不挖空） |
| `kernel/trap.c` | CP⑤（`usertrap` 加 lazy / page fault 分支） |
| `kernel/include/sysnum.h` | 新 syscall 号（预填） |
| `kernel/syscall.c` | dispatch（预填） |
| `xv6-user/usys.pl` + `user.h` | stub + 原型（预填） |
| `xv6-user/mmaptest.c` | 前半段验收程序（跑 `mmaptest`） |
| `xv6-user/lazytest.c` | 后半段验收程序（跑 `lazytest`） |
| `Makefile` | 构建 + 跑 + fs 入口：`make build` 只编译不更新 `fs.img`，`make fs` 把 `mmaptest` / `lazytest` 打进 `fs.img`，`make run` 依赖 build 不依赖 fs（没有 `fs.img` 时不能正常启动） |

## 退出 qemu

`Ctrl+A` 然后按 `X`。

## 验收

- **前半段（内存分配）**：`-> / $ mmaptest` → "lab4 test passed"
- **后半段（懒分配）**：`-> / $ lazytest` → "lab4 lazy test passed"（CP④⑤ 配套完成）
- **支线 CP⑥**：oscomp 测例在希冀平台拿分（COW + `getpgcnt`；`getpgcnt` 才能客观区分"真 lazy"和"骨架 eager"）
- ⚠️ `lazytest` 在骨架状态（立即分配）也 passed —— "lab4 lazy test passed" 本身**不能**证明懒分配生效，必须口述异常驱动机制（sbrk 抬 sz → 访问触发 fault → usertrap 补映射 → 重试）。

## ⚠️ 关键

CP④⑤ **配套**——只改 CP④（`sbrk` 改 lazy）不改 CP⑤（page fault 补映射），`sbrk` 后一访问就 crash；只改 CP⑤ 不改 CP④，lazy 分支永远不会触发（因为没有 page fault）。两个一起改。
