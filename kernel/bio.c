// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.
//
// Lab3 任务二：把原来「一条全局 LRU 链表 + 一把 bcache.lock」改成
// 「按 blockno 哈希成 NBUCKET 个桶 + 每桶一把锁」，命中查找只需要
// 该桶的锁；再用一把全局的分配锁（bcacheev）把未命中时的
// “选牺牲者 + 迁桶”串行化，从而在保持“同一磁盘块只有一份副本”的
// 前提下避免跨桶持锁带来的死锁。
//
// 三条不变式：
//   1. 每个 buf 最多挂在一条桶链表上，且它所在的桶一定是
//      bucket_of(b->dev, b->blockno)；未分配（dev = blockno = 0）
//      的 buf 由该式自然落到 0 号桶。
//   2. 同一个 (dev, blockno) 在缓存中最多只有一份副本。
//   3. 加锁顺序：先 bcacheev（分配锁），再取桶锁，且一次只取一把桶锁。

#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 13

struct {
  struct spinlock lock[NBUCKET]; // 每个桶一把锁：保护桶链表与桶内 buf 的元数据
  struct spinlock evict_lock;    // 分配锁：串行化未命中时的分配/迁移（跨桶操作）
  struct buf buf[NBUF];
  struct buf bucket[NBUCKET];    // 每桶一个哨兵结点，组成双向循环链表
} bcache;

// 由 (dev, blockno) 决定 buf 该待在哪个桶里。
// 桶数取质数，减少 blockno 规律性与桶数对齐造成的集中碰撞。
static uint
bucket_of(uint dev, uint blockno)
{
  return blockno % NBUCKET;
}

// 把 b 插到第 k 个桶的链表头部（最近使用端）。
// 调用者必须持有 bcache.lock[k]。
static void
bucket_push_front(uint k, struct buf *b)
{
  b->next = bcache.bucket[k].next;
  b->prev = &bcache.bucket[k];
  bcache.bucket[k].next->prev = b;
  bcache.bucket[k].next = b;
}

// 把 b 从它当前所在的桶链表上摘下，并清空它的前后指针。
// 调用者必须持有该桶的锁。
static void
bucket_remove(struct buf *b)
{
  b->prev->next = b->next;
  b->next->prev = b->prev;
  b->prev = 0;
  b->next = 0;
}

// 把 b 移到它所在桶的头部，表示“刚刚被用过”。
// 调用者必须持有该桶的锁。
static void
bucket_touch(struct buf *b)
{
  uint k = bucket_of(b->dev, b->blockno);
  bucket_remove(b);
  bucket_push_front(k, b);
}

void
binit(void)
{
  struct buf *b;
  int i;

  for(i = 0; i < NBUCKET; i++){
    initlock(&bcache.lock[i], "bcache");
    bcache.bucket[i].prev = &bcache.bucket[i];
    bcache.bucket[i].next = &bcache.bucket[i];
  }
  initlock(&bcache.evict_lock, "bcacheev");

  // 初始时所有 buf 都还没有缓存任何块（dev = blockno = 0），
  // 按 bucket_of() 的定义它们都属于 0 号桶。
  for(b = bcache.buf; b < bcache.buf + NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    b->dev = 0;
    b->blockno = 0;
    b->valid = 0;
    b->refcnt = 0;
    bucket_push_front(0, b);
  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  uint k = bucket_of(dev, blockno);

  // 快路径：命中只需要目标桶的锁。
  // 不同 CPU 访问落在不同桶的块时互不等待，这是降低 bcache 锁竞争的关键。
  acquire(&bcache.lock[k]);
  for(b = bcache.bucket[k].next; b != &bcache.bucket[k]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.lock[k]);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.lock[k]);

  // 未命中：进入分配流程。全局分配锁保证任意时刻只有一个执行流在
  // 选择牺牲者并修改桶归属，这样就不需要同时持有两把桶锁，
  // 也不会让两个 CPU 给同一个块各分配一份副本。
  acquire(&bcache.evict_lock);

  // 重新检查：从上面放锁到抢到分配锁之间，别的执行流可能已经把
  // 这个块放进缓存了；第一次“未命中”的结论此刻已经过期。
  acquire(&bcache.lock[k]);
  for(b = bcache.bucket[k].next; b != &bcache.bucket[k]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.lock[k]);
      release(&bcache.evict_lock);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.lock[k]);

  // 选一个 refcnt == 0 的 buf 复用：从目标桶开始环形扫描各桶，
  // 每个桶都从链表尾部（最久未使用端）开始找，优先复用本来就在
  // 目标桶里的空闲 buf（多数情况下不需要跨桶搬动）。
  for(uint off = 0; off < NBUCKET; off++){
    uint j = (k + off) % NBUCKET;

    acquire(&bcache.lock[j]);
    for(b = bcache.bucket[j].prev; b != &bcache.bucket[j]; b = b->prev){
      if(b->refcnt == 0){
        // 在桶锁内确认 refcnt == 0 并立刻把它摘下：
        // 摘下之后命中路径再也看不到它，也就不会有人再增加它的引用，
        // 因此接下来的迁移过程不会被并发命中干扰。
        bucket_remove(b);
        release(&bcache.lock[j]);

        b->dev = dev;
        b->blockno = blockno;
        b->valid = 0;
        b->refcnt = 1;

        acquire(&bcache.lock[k]);
        bucket_push_front(k, b);
        release(&bcache.lock[k]);

        release(&bcache.evict_lock);
        acquiresleep(&b->lock);
        return b;
      }
    }
    release(&bcache.lock[j]);
  }

  release(&bcache.evict_lock);
  panic("bget: no buffers");
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  // 调用者持有这个 buf 的引用，所以它的 (dev, blockno) 不会在此时被
  // 分配流程改写，据此算出的桶号是稳定的。
  uint k = bucket_of(b->dev, b->blockno);

  acquire(&bcache.lock[k]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    // 挪到桶头：最近使用过的块更可能再次被访问，替换时优先选桶尾的块。
    bucket_touch(b);
  }
  release(&bcache.lock[k]);
}

void
bpin(struct buf *b) {
  uint k = bucket_of(b->dev, b->blockno);
  acquire(&bcache.lock[k]);
  b->refcnt++;
  release(&bcache.lock[k]);
}

void
bunpin(struct buf *b) {
  uint k = bucket_of(b->dev, b->blockno);
  acquire(&bcache.lock[k]);
  b->refcnt--;
  release(&bcache.lock[k]);
}
