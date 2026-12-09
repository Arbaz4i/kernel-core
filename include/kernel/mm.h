#ifndef KERNEL_MM_H
#define KERNEL_MM_H

#include "types.h"

enum {
    VM_READ  = 1u << 0,
    VM_WRITE = 1u << 1,
    VM_EXEC  = 1u << 2,
    VM_USER  = 1u << 3,
};

typedef struct vm_region {
    vaddr_t base;
    size_t  length;
    uint32_t flags;
    struct vm_region *next;
} vm_region_t;

typedef struct address_space {
    paddr_t root_table;      /* Architecture page-table root physical address */
    vm_region_t *regions;    /* Tracked virtual mappings for teardown/faults */
} address_space_t;

/* Physical page-frame allocator */
void    pmm_init(paddr_t base, size_t length, uint64_t *bitmap_storage);
void    pmm_mark_region_free(paddr_t start, size_t len);
void    pmm_mark_region_used(paddr_t start, size_t len);
paddr_t pmm_alloc_page(void);
void    pmm_free_page(paddr_t pa);
size_t  pmm_free_frame_count(void);

/* Virtual address space management */
address_space_t *vmm_create_aspace(void);
void             vmm_destroy_aspace(address_space_t *aspace);
kstatus_t        vmm_map(address_space_t *aspace, vaddr_t va, paddr_t pa, uint32_t flags);
kstatus_t        vmm_unmap(address_space_t *aspace, vaddr_t va);

/* Kernel heap allocator */
void  kheap_init(void);
void *kmalloc(size_t size);
void  kfree(void *ptr);

#endif
