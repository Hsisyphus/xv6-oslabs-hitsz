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

