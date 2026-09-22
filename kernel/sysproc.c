#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64 sys_exit(void) {
  int n;
  if (argint(0, &n) < 0) return -1;
  exit(n);
  return 0;  // not reached
}

uint64 sys_getpid(void) { return myproc()->pid; }

uint64 sys_fork(void) { return fork(); }

uint64 sys_wait(void) {
  uint64 p;
  int flags;
  if (argaddr(0, &p) < 0) return -1;
  if (argint(1, &flags) < 0) return -1;
  return wait(p, flags);
}

// Lab2 task 3: yield() system call.
// Print the scheduling-related information and let the current
// process voluntarily give up the CPU.
uint64 sys_yield(void) {
  struct proc *p = myproc();
  struct proc *next = 0;

  // The kernel-thread context of the current process will be saved
  // into [&p->context, &p->context + 1).
  printf("Save the context of the process to the memory region from address %p to %p\n",
         &p->context, &p->context + 1);
  printf("Current running process pid is %d and user pc is %p\n",
         p->pid, p->trapframe->epc);

  // Like scheduler(), scan the process table for a RUNNABLE process,
  // but starting from the current process in a circular way.
  struct proc *q = p;
  for (;;) {
    q = (q == &proc[NPROC - 1]) ? proc : q + 1;
    if (q == p) break;
    acquire(&q->lock);
    if (q->state == RUNNABLE) {
      next = q;
      release(&q->lock);
      break;
    }
    release(&q->lock);
  }
  // In case no other process is runnable, the current process itself
  // becomes RUNNABLE again right after yield().
  if (next == 0) next = p;
  printf("Next runnable process pid is %d and user pc is %p\n",
         next->pid, next->trapframe->epc);

  yield();
  return 0;
}

// Lab2 additional problem: seccomp_ctl() system call.
// op == 0: set the syscall allowlist bitmask (bit N allows syscall N).
// op == 1: set the maximum number of children this process may have.
uint64 sys_seccomp_ctl(void) {
  int op;
  uint64 arg;

  if (argint(0, &op) < 0) return -1;
  if (argaddr(1, &arg) < 0) return -1;

  struct proc *p = myproc();
  if (op == 0) {
    p->seccomp_mask = arg;
    return 0;
  } else if (op == 1) {
    p->seccomp_max_child = (int)arg;
    return 0;
  }
  return -1;
}

// Lab2 additional problem: seccomp_getlog() system call.
// Copy up to *len audit-log entries (blocked syscall numbers) to buf
// and write the actual number of copied entries back to *len.
uint64 sys_seccomp_getlog(void) {
  uint64 buf;
  uint64 lenaddr;
  int len;

  if (argaddr(0, &buf) < 0) return -1;
  if (argaddr(1, &lenaddr) < 0) return -1;
  if (argint(1, &len) < 0) return -1;

  struct proc *p = myproc();
  int n = p->seccomp_log_n;
  if (n > SECCOMP_LOG_MAX) n = SECCOMP_LOG_MAX;
  if (n > len) n = len;

  if (n > 0 && copyout(p->pagetable, buf, (char *)p->seccomp_log, n * sizeof(uint64)) < 0)
    return -1;
  if (copyout(p->pagetable, lenaddr, (char *)&n, sizeof(n)) < 0) return -1;

  return n;
}

uint64 sys_sbrk(void) {
  int addr;
  int n;

  if (argint(0, &n) < 0) return -1;
  addr = myproc()->sz;
  if (growproc(n) < 0) return -1;
  return addr;
}

uint64 sys_sleep(void) {
  int n;
  uint ticks0;

  if (argint(0, &n) < 0) return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (myproc()->killed) {
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64 sys_kill(void) {
  int pid;

  if (argint(0, &pid) < 0) return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64 sys_uptime(void) {
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

uint64 sys_rename(void) {
  char name[16];
  int len = argstr(0, name, MAXPATH);
  if (len < 0) {
    return -1;
  }
  struct proc *p = myproc();
  memmove(p->name, name, len);
  p->name[len] = '\0';
  return 0;
}
