# Kernel Core Scaffold

This archive contains the initial freestanding C headers and core implementations:

- `include/kernel/types.h` — Core integer/address types and status codes
- `include/kernel/mm.h` & `mm/pmm.c` — Bitmap physical frame allocator
- `mm/kheap.c` — Kernel heap allocator backed by `pmm_alloc_page()`
- `include/kernel/sched.h` & `sched/sched.c` — Priority + round-robin scheduler runqueue
- `include/kernel/driver.h` — Device, driver, and loadable module interfaces

## Next Steps
1. Implement target architecture hooks (`arch_context_switch`, `arch_task_init_context`, `arch_idle_halt`, `arch_irq_save`, `arch_irq_restore`).
2. Implement virtual memory (`vmm_*`) and page-table management.
3. Implement device/driver registration and dynamic module loading (`driver.c`).
