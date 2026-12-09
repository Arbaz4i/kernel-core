#ifndef KERNEL_TYPES_H
#define KERNEL_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint64_t paddr_t;
typedef uint64_t vaddr_t;
typedef uint32_t pid_t;
typedef int32_t  kstatus_t;

enum {
    K_OK        =  0,
    K_ERR_INVAL = -1,
    K_ERR_NOMEM = -2,
    K_ERR_NOENT = -3,
    K_ERR_BUSY  = -4,
    K_ERR_PERM  = -5,
};

#define PAGE_SIZE 4096ULL

#endif
