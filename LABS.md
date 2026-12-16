# xv6-riscv 操作系统实验（HITSZ 2026 秋）

本仓库是 [xv6-riscv](https://github.com/mit-pdos/xv6-riscv) 的工作副本，四个实验各在**独立分支**上，
每个实验的实现都在该分支的提交历史里（可按提交逐步阅读）。

| 分支 | 实验 | 实现内容 | 验收结果 |
|---|---|---|---|
| `util` | Lab1 实用程序 | `sleep` / `pingpong`（管道通信）/ `find`（递归目录遍历）+ gdb 调试 | `make grade` **60/60** |
| `syscall` | Lab2 系统调用 | 进程退出信息打印、非阻塞 `wait`、`yield` 系统调用 + seccomp 沙箱（附加题） | `make grade` **100/100**，`grade-extra` **20/20** |
| `lock` | Lab3 锁优化 | `kalloc` 每 CPU 空闲页链表、`bcache` 哈希桶（减少锁竞争） | `make grade` **70/70**（含 usertests） |
| `pgtbl` | Lab4 页表 | 页表打印 `vmprint`、**进程私有内核页表**、**用户映射共享 + `copyin` 硬件翻译** | `make grade` **100/100** |
| `main` | 概述分支 | 只放 README + LABS.md（本说明）；四个实验的代码在各自分支上 | — |

## Lab4（`pgtbl` 分支）——本仓库最完整的工作

一条硬件约束推出三个任务：RISC-V 的 MMU 取根页表地址**只能来自 `satp`**，因此任一时刻只有一个生效的地址空间。

| 提交 | 内容 |
|---|---|
| `41f375c` | task1：`vmprint` / `vmprint_tree`（`exec()` 中 `pid==1` 时打印用户页表） |
| `3ff7ea8` | task2-1：`struct proc` 增加 `k_pagetable` / `kstack_pa` |
| `48c2e7b` | task2-2：`kvmcreate()` 建私有内核页表（不映 CLINT，避免与人共享窗口冲突） |
| `849389c` | task2-3：`procinit()` 记下内核栈物理地址 |
| `c0b81aa` | task2-4：`allocproc()` 装配私有表并把 `kstack` 映射进去 |
| `5fd8409` | task2-5：调度器切 `satp` + `usertrapret` 写 `kernel_satp` |
| `4f0a9c4` | task2-6：`freeproc()` 回收（`kvmfreewalk` 叶子只清 PTE，不释放共享页） |
| `c3a7522` | task3-1：`sync_pagetable` / `unsync_pagetable`（共享用户 `L1[0..95]`） |
| `7f2afda` | task3-2：四个同步点（`userinit` / `fork` / `growproc` / `exec`） |
| `b309882` | task3-3：`copyin` / `copyinstr` 走 `copyin_new` + `sstatus.SUM` |
| `cd548e9` | 记录工时 `time.txt` |

要点：`sync_pagetable` 只同步 96 项（用户 va 低于 PLIC `0x0c000000`）；
`copyin_new` 用 `p->sz` 上界 + 溢出检查替代 `walkaddr` 的 `PTE_U` 校验；
`freeproc` 必须 `unsync → proc_freepagetable → kvmfreewalk`，否则共享的 L0 页表页会被双释放。

## 如何验证

```bash
# Lab4
git checkout pgtbl
python3 grade-lab-pgtbl          # 期望 Score: 100/100

# 其他实验
git checkout util    && make grade                        # 60/60
git checkout syscall && make grade && make grade-extra    # 100/100 + 20/20
git checkout lock    && make grade                        # 70/70
```

需要 `riscv64-unknown-elf-gcc`、`qemu-system-riscv64`、`python3`。

## 备注

- `origin` 指向课程上游（gitee）；四个实验分支在同名 GitHub 远端上。
- 详细讲解、问答与代码分析见文档仓库 [os-labs-hitsz](https://github.com/Hsisyphus/os-labs-hitsz)：
  `labs/lab4-pgtbl/Lab4-代码分析报告.md`、`docs/lab4/lab4-讲解流程与问答.md`。
- `Lab4.md` 是写 Lab4 时关于 "为什么不能切到用户页表做硬件翻译" 的理解笔记。

## 相关仓库

- [os-labs-hitsz](https://github.com/Hsisyphus/os-labs-hitsz) —— 实验报告、代码分析与答辩文档
- [user-land-filesystem](https://github.com/Hsisyphus/user-land-filesystem) —— Lab5 FUSE 用户态 EXT2 文件系统
