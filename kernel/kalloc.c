// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.
//
// Lab3 任务一：把原来「一条全局空闲页链表 + 一把 kmem.lock」改成
// 「每个 CPU 一条空闲页链表 + 每 CPU 一把锁」。CPU 优先在自己的链表上
// 分配/释放，本地链表为空时才到其他 CPU 的链表中借一页。
// 新增锁统一用 initlock() 初始化且名字以 kmem 开头，
// 这样 kalloctest 的锁统计才能把它们归到 kmem 统计里。

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

// 每个 CPU 一份空闲页链表，各自用一把锁保护。
// 不变式：任意一张空闲页在任意时刻只挂在其中一条链表上。
struct {
  struct spinlock lock;
  struct run *freelist;
} kmem[NCPU];

void
kinit()
{
  for (int i = 0; i < NCPU; i++)
    initlock(&kmem[i].lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;
  int id;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  // 先关中断再取 CPU 编号：否则读到的 id 可能在关中断/加锁之前就被
  // 定时器中断并迁移到别的 CPU 上，导致锁住的链表与实际归属不一致。
  push_off();
  id = cpuid();
  acquire(&kmem[id].lock);
  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  release(&kmem[id].lock);
  pop_off();
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;
  int id;

  push_off();
  id = cpuid();

  // 1) 先在自己的链表上分配：绝大多数分配都走这条路径，
  //    不会和其他 CPU 抢同一把锁。
  acquire(&kmem[id].lock);
  r = kmem[id].freelist;
  if(r)
    kmem[id].freelist = r->next;
  release(&kmem[id].lock);

  // 2) 本地链表为空时才去别的 CPU 借一页。
  //    一次只从一条链表借一页，并且每次只持有一把锁（不留任何嵌套），
  //    因此借页过程不会引入新的死锁可能。
  if(r == 0){
    for(int i = 0; i < NCPU; i++){
      if(i == id)
        continue;
      acquire(&kmem[i].lock);
      r = kmem[i].freelist;
      if(r)
        kmem[i].freelist = r->next;
      release(&kmem[i].lock);
      if(r)
        break;
    }
  }

  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
