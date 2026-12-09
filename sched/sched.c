#include "kernel/sched.h"

#define SCHED_MAX_PRIORITIES 8u
#define SCHED_DEFAULT_SLICE   4u
#define SCHED_MAX_TASKS      64u

typedef struct runqueue {
    task_t *head;
    task_t *tail;
} runqueue_t;

static runqueue_t runqueues[SCHED_MAX_PRIORITIES];
static task_t     task_pool[SCHED_MAX_TASKS];
static task_t     idle_task;
static task_t    *current_task = NULL;
static pid_t      next_pid = 1;
static volatile bool need_resched = false;

extern void     arch_context_switch(cpu_context_t *prev, cpu_context_t *next);
extern void     arch_task_init_context(cpu_context_t *ctx, void (*entry)(void *),
                                       void *arg, vaddr_t stack_top);
extern void     arch_idle_halt(void);
extern uint64_t arch_irq_save(void);
extern void     arch_irq_restore(uint64_t flags);

static inline void *phys_to_virt(paddr_t pa) {
    return (void *)(uintptr_t)pa;
}

static void rq_push_back(runqueue_t *rq, task_t *t) {
    t->next = NULL;
    if (!rq->tail) {
        rq->head = t;
        rq->tail = t;
    } else {
        rq->tail->next = t;
        rq->tail = t;
    }
}

static task_t *rq_pop_front(runqueue_t *rq) {
    task_t *t = rq->head;
    if (!t) return NULL;
    rq->head = t->next;
    if (!rq->head) rq->tail = NULL;
    t->next = NULL;
    return t;
}

static void rq_remove(runqueue_t *rq, task_t *target) {
    task_t *prev = NULL;
    task_t *curr = rq->head;
    while (curr) {
        if (curr == target) {
            if (prev) prev->next = curr->next;
            else rq->head = curr->next;
            if (rq->tail == curr) rq->tail = prev;
            curr->next = NULL;
            return;
        }
        prev = curr;
        curr = curr->next;
    }
}

static task_t *pick_next_task(void) {
    for (uint8_t prio = 0; prio < SCHED_MAX_PRIORITIES; prio++) {
        task_t *next = rq_pop_front(&runqueues[prio]);
        if (next) return next;
    }
    return &idle_task;
}

static void dispatch_to(task_t *next) {
    task_t *prev = current_task;
    need_resched = false;

    if (prev == next) {
        if (next != &idle_task) {
            next->state = TASK_RUNNING;
            if (next->remaining_ticks == 0) next->remaining_ticks = next->time_slice;
        }
        return;
    }

    if (prev && prev != &idle_task && prev->state == TASK_RUNNING) {
        prev->state = TASK_READY;
        if (prev->remaining_ticks == 0) prev->remaining_ticks = prev->time_slice;
        rq_push_back(&runqueues[prev->priority], prev);
    }

    next->state = TASK_RUNNING;
    if (next != &idle_task && next->remaining_ticks == 0) {
        next->remaining_ticks = next->time_slice;
    }

    current_task = next;
    arch_context_switch(&prev->ctx, &next->ctx);
}

void sched_init(void) {
    for (size_t i = 0; i < SCHED_MAX_TASKS; i++) {
        task_pool[i].state = TASK_UNUSED;
    }
    for (uint8_t p = 0; p < SCHED_MAX_PRIORITIES; p++) {
        runqueues[p].head = NULL;
        runqueues[p].tail = NULL;
    }

    paddr_t idle_stack_pa = pmm_alloc_page();
    vaddr_t idle_stack_top = (vaddr_t)(uintptr_t)phys_to_virt(idle_stack_pa) + PAGE_SIZE;

    idle_task.pid = 0;
    idle_task.name = "idle";
    idle_task.state = TASK_RUNNING;
    idle_task.priority = SCHED_MAX_PRIORITIES - 1u;
    idle_task.time_slice = 1u;
    idle_task.remaining_ticks = 1u;
    idle_task.aspace = NULL;
    idle_task.kernel_stack_top = idle_stack_top;
    idle_task.next = NULL;

    current_task = &idle_task;
    need_resched = false;
}

task_t *sched_create_task(const char *name, void (*entry)(void *), void *arg,
                          uint8_t priority, address_space_t *shared_aspace) {
    if (!entry) return NULL;
    if (priority >= SCHED_MAX_PRIORITIES) priority = SCHED_MAX_PRIORITIES - 1u;

    uint64_t flags = arch_irq_save();
    task_t *slot = NULL;
    for (size_t i = 0; i < SCHED_MAX_TASKS; i++) {
        if (task_pool[i].state == TASK_UNUSED) {
            slot = &task_pool[i];
            break;
        }
    }
    if (!slot) {
        arch_irq_restore(flags);
        return NULL;
    }

    paddr_t stack_pa = pmm_alloc_page();
    if (stack_pa == 0) {
        arch_irq_restore(flags);
        return NULL;
    }

    vaddr_t stack_top = (vaddr_t)(uintptr_t)phys_to_virt(stack_pa) + PAGE_SIZE;

    slot->pid = next_pid++;
    slot->name = name ? name : "task";
    slot->state = TASK_READY;
    slot->priority = priority;
    slot->time_slice = SCHED_DEFAULT_SLICE;
    slot->remaining_ticks = SCHED_DEFAULT_SLICE;
    slot->aspace = shared_aspace;
    slot->kernel_stack_top = stack_top;
    slot->next = NULL;

    arch_task_init_context(&slot->ctx, entry, arg, stack_top);
    rq_push_back(&runqueues[priority], slot);

    if (current_task && priority < current_task->priority) {
        need_resched = true;
    }

    arch_irq_restore(flags);
    return slot;
}

void sched_enqueue(task_t *task) {
    if (!task || task->state == TASK_UNUSED) return;
    uint64_t flags = arch_irq_save();
    task->state = TASK_READY;
    if (task->remaining_ticks == 0) task->remaining_ticks = task->time_slice;
    rq_push_back(&runqueues[task->priority], task);
    if (current_task && task->priority < current_task->priority) {
        need_resched = true;
    }
    arch_irq_restore(flags);
}

void sched_block_current(task_state_t wait_state) {
    uint64_t flags = arch_irq_save();
    if (current_task && current_task != &idle_task) {
        current_task->state = wait_state;
        rq_remove(&runqueues[current_task->priority], current_task);
        task_t *next = pick_next_task();
        dispatch_to(next);
    }
    arch_irq_restore(flags);
}

void sched_wake(task_t *task) {
    if (!task) return;
    uint64_t flags = arch_irq_save();
    if (task->state == TASK_BLOCKED && task != &idle_task) {
        task->state = TASK_READY;
        if (task->remaining_ticks == 0) task->remaining_ticks = task->time_slice;
        rq_push_back(&runqueues[task->priority], task);
        if (current_task && task->priority < current_task->priority) {
            need_resched = true;
        }
    }
    arch_irq_restore(flags);
}

void sched_tick(void) {
    if (!current_task) return;

    if (current_task != &idle_task) {
        if (current_task->remaining_ticks > 0) current_task->remaining_ticks--;
        if (current_task->remaining_ticks == 0) need_resched = true;
    }

    for (uint8_t prio = 0; prio < current_task->priority; prio++) {
        if (runqueues[prio].head != NULL) {
            need_resched = true;
            break;
        }
    }
}

void sched_yield(void) {
    uint64_t flags = arch_irq_save();
    task_t *next = pick_next_task();
    dispatch_to(next);
    arch_irq_restore(flags);
}

task_t *sched_current(void) {
    return current_task;
}
