#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

// 返回路径中最后一个 '/' 之后的部分（即文件名）
char *fmtname(char *path) {
  static char buf[DIRSIZ + 1];
  char *p;

  // 找到最后一个 '/' 后面的字符
  for (p = path + strlen(path); p >= path && *p != '/'; p--)
    ;
  p++;

  // 名字太长就直接返回指针，否则拷贝到 buf 并补 0
  if (strlen(p) >= DIRSIZ)
    return p;
  memmove(buf, p, strlen(p));
  memset(buf + strlen(p), 0, DIRSIZ - strlen(p));
  return buf;
}

void find(char *path, char *name) {
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;

  if ((fd = open(path, 0)) < 0) {
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }

  if (fstat(fd, &st) < 0) {
    fprintf(2, "find: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch (st.type) {
    case T_FILE:
      // 路径本身就是一个普通文件
      if (strcmp(fmtname(path), name) == 0)
        printf("%s\n", path);
      break;

    case T_DIR:
      if (strlen(path) + 1 + DIRSIZ + 1 > sizeof buf) {
        printf("find: path too long\n");
        break;
      }
      strcpy(buf, path);
      p = buf + strlen(buf);
      *p++ = '/';
      while (read(fd, &de, sizeof(de)) == sizeof(de)) {
        if (de.inum == 0)
          continue;
        memmove(p, de.name, DIRSIZ);
        p[DIRSIZ] = 0;
        if (stat(buf, &st) < 0) {
          printf("find: cannot stat %s\n", buf);
          continue;
        }
        // 跳过 "." 和 ".."，避免无限递归
        if (strcmp(fmtname(buf), ".") == 0 || strcmp(fmtname(buf), "..") == 0)
          continue;
        // 名称匹配就打印相对路径
        if (strcmp(fmtname(buf), name) == 0)
          printf("%s\n", buf);
        // 如果是目录，递归进入继续查找
        if (st.type == T_DIR)
          find(buf, name);
      }
      break;
  }
  close(fd);
}

int main(int argc, char *argv[]) {
  if (argc != 3) {
    fprintf(2, "usage: find <path> <name>\n");
    exit(1);
  }
  find(argv[1], argv[2]);
  exit(0);
}
