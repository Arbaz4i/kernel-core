#include "kernel/mm.h"

#define HEAP_MAGIC 0x4B484550u
#define ALIGNMENT  16u

typedef struct heap_block {
    uint32_t           magic;
    bool               free;
    size_t             size;
    struct heap_block *next;
    struct heap_block *prev;
} heap_block_t;

static heap_block_t *heap_head = NULL;

static inline void *phys_to_virt(paddr_t pa) {
    return (void *)(uintptr_t)pa;
}

static inline size_t align_up(size_t val, size_t align) {
    return (val + align - 1u) & ~(align - 1u);
}

static void split_block(heap_block_t *blk, size_t req_size) {
    size_t min_remainder = align_up(sizeof(heap_block_t), ALIGNMENT) + ALIGNMENT;
    if (blk->size < req_size + min_remainder) return;

    uint8_t *payload = (uint8_t *)(blk + 1);
    heap_block_t *rem = (heap_block_t *)(payload + req_size);

    rem->magic = HEAP_MAGIC;
    rem->free  = true;
    rem->size  = blk->size - req_size - sizeof(heap_block_t);
    rem->next  = blk->next;
    rem->prev  = blk;

    if (blk->next) blk->next->prev = rem;
    blk->next = rem;
    blk->size = req_size;
}

static heap_block_t *coalesce_block(heap_block_t *blk) {
    if (blk->next && blk->next->free) {
        uint8_t *end_of_blk = (uint8_t *)(blk + 1) + blk->size;
        if (end_of_blk == (uint8_t *)blk->next) {
            heap_block_t *nxt = blk->next;
            blk->size += sizeof(heap_block_t) + nxt->size;
            blk->next  = nxt->next;
            if (nxt->next) nxt->next->prev = blk;
        }
    }

    if (blk->prev && blk->prev->free) {
        heap_block_t *prv = blk->prev;
        uint8_t *end_of_prv = (uint8_t *)(prv + 1) + prv->size;
        if (end_of_prv == (uint8_t *)blk) {
            prv->size += sizeof(heap_block_t) + blk->size;
            prv->next  = blk->next;
            if (blk->next) blk->next->prev = prv;
            blk = prv;
        }
    }

    return blk;
}

static heap_block_t *grow_heap(size_t min_payload_size) {
    size_t needed = sizeof(heap_block_t) + align_up(min_payload_size, ALIGNMENT);
    size_t pages  = (needed + PAGE_SIZE - 1u) / PAGE_SIZE;
    if (pages > 1u) return NULL;

    paddr_t pa = pmm_alloc_page();
    if (pa == 0) return NULL;

    heap_block_t *blk = (heap_block_t *)phys_to_virt(pa);
    blk->magic = HEAP_MAGIC;
    blk->free  = true;
    blk->size  = PAGE_SIZE - sizeof(heap_block_t);
    blk->next  = NULL;
    blk->prev  = NULL;

    if (!heap_head) {
        heap_head = blk;
        return blk;
    }

    heap_block_t *tail = heap_head;
    while (tail->next) tail = tail->next;
    tail->next = blk;
    blk->prev  = tail;

    return coalesce_block(blk);
}

void kheap_init(void) {
    heap_head = NULL;
    (void)grow_heap(64u);
}

void *kmalloc(size_t size) {
    if (size == 0) return NULL;

    size_t aligned_size = align_up(size, ALIGNMENT);
    heap_block_t *curr = heap_head;

    while (curr) {
        if (curr->free && curr->size >= aligned_size) {
            split_block(curr, aligned_size);
            curr->free = false;
            return (void *)(curr + 1);
        }
        curr = curr->next;
    }

    heap_block_t *grown = grow_heap(aligned_size);
    if (!grown || grown->size < aligned_size) return NULL;

    split_block(grown, aligned_size);
    grown->free = false;
    return (void *)(grown + 1);
}

void kfree(void *ptr) {
    if (!ptr) return;

    heap_block_t *blk = ((heap_block_t *)ptr) - 1;
    if (blk->magic != HEAP_MAGIC || blk->free) return;

    blk->free = true;
    (void)coalesce_block(blk);
}
