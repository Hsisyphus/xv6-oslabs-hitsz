#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  int p2c[2];  // parent -> child
  int c2p[2];  // child  -> parent

  pipe(p2c);
  pipe(c2p);

  if (fork() == 0) {
    // 子进程：从 p2c 读，向 c2p 写
    int mypid = getpid();
    close(p2c[1]);
    close(c2p[0]);

    int sender;
    read(p2c[0], &sender, sizeof(sender));
    printf("%d: received ping from pid %d\n", mypid, sender);

    write(c2p[1], &mypid, sizeof(mypid));

    close(p2c[0]);
    close(c2p[1]);
    exit(0);
  } else {
    // 父进程：向 p2c 写，从 c2p 读
    int mypid = getpid();
    close(p2c[0]);
    close(c2p[1]);

    write(p2c[1], &mypid, sizeof(mypid));

    int sender;
    read(c2p[0], &sender, sizeof(sender));
    printf("%d: received pong from pid %d\n", mypid, sender);

    close(p2c[1]);
    close(c2p[0]);
    wait(0);
    exit(0);
  }
}
