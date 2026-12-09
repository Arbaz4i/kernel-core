#ifndef KERNEL_SCHED_H
#define KERNEL_SCHED_H

#include "types.h"
#include "mm.h"

typedef enum {
    TASK_UNUSED = 0,
    TASK_READY,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_ZOMBIE,
} task_state_t;

typedef struct cpu_context {
    uint64_t rsp;
    uint64_t rip;
    uint64_t rflags;
    uint64_t rbx, rbp, r12, r13, r14, r15;
} cpu_context_t;

typedef struct task {
    pid_t            pid;
    const char      *name;
    task_state_t     state;
    uint8_t          priority;
    uint32_t         time_slice;
    uint32_t         remaining_ticks;
    address_space_t *aspace;
    vaddr_t          kernel_stack_top;
    cpu_context_t    ctx;
    struct task     *next;
} task_t;

void    sched_init(void);
task_t *sched_create_task(const char *name, void (*entry)(void *), void *arg,
                          uint8_t priority, address_space_t *shared_aspace);
void    sched_enqueue(task_t *task);
void    sched_block_current(task_state_t wait_state);
void    sched_wake(task_t *task);
void    sched_tick(void);
void    sched_yield(void);
task_t *sched_current(void);

void arch_context_switch(cpu_context_t *prev, cpu_context_t *next);

#endif
