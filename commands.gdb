# 复现 xv6 启动流程调试过程
# 用法：在终端A执行  make qemu-gdb
#       在终端B执行  gdb
#       然后在 GDB 提示符下执行  source commands.gdb
#
# 调试目标：
#   1. 初始进程 initcode 首次被调度时打印进程名（应为 "initcode"）
#   2. exec("/init") 之后打印进程名（应为 "init"）
#
# 其中 $tp 是当前 CPU 的 hartid（在 start.c 中 w_tp(id) 写入），
# cpus[$tp] 即当前 CPU，cpus[$tp]->proc 指向当前运行的进程。

# 关闭分页，避免输出过长时 GDB 停顿询问
set pagination off
set confirm off

# 连接 QEMU 的 GDB stub（端口与 Makefile 中 GDBPORT 对应）
target remote 127.0.0.1:26000

# 加载内核符号表
symbol-file kernel/kernel

# ---------- 关键位置 1：初始进程 initcode ----------
# 每个进程第一次被调度时，scheduler() 设置 c->proc = p 后 swtch 到 forkret，
# 此时 cpus[$tp]->proc->name 即为该进程名。第一个进程是 initcode。
break forkret
continue

# 打印当前进程名，预期为 "initcode"
p cpus[$tp]->proc->name

# ---------- 关键位置 2：exec("/init") 之后的 init ----------
# exec() 在 kernel/exec.c:90 执行 safestrcpy(p->name, last, ...) 把进程名
# 更新为 "init"，在下一行(第93行)打断点，此时进程名已经是 "init"。
break exec.c:93
continue

# 打印当前进程名，预期为 "init"
p cpus[$tp]->proc->name
