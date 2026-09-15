C 语言里 read/write 这类函数的标准用法：先声明一块缓冲区，再让系统调用往里写数据

---

在 xv6 中，目录项结构通常为：
```c
struct dirent {
  ushort inum;
  char name[DIRSIZ];
};
```
其中 inum == 0 表示该目录项空闲，name 是文件名，DIRSIZ 通常为 14。

---

$tp 保存当前 CPU 的 hartid（在 start.c 中通过 w_tp(id) 写入）。
cpus[$tp] 是当前 CPU 的结构体，cpus[$tp]->proc 指向当前正在运行的进程。
forkret 断点确保在第一个进程刚被调度时暂停，此时进程名还是 "initcode"。
exec.c:93 断点确保在 exec 提交新镜像前暂停，此时进程名已被改为 "init"。