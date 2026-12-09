#include "kernel/mm.h"

#define BITS_PER_WORD 64u

static uint64_t *bitmap = NULL;
static size_t    total_frames = 0;
static size_t    free_frames = 0;
static size_t    search_hint = 0;
static paddr_t   phys_base = 0;

static inline void bitmap_set(size_t idx) {
    bitmap[idx / BITS_PER_WORD] |= (1ULL << (idx % BITS_PER_WORD));
}

static inline void bitmap_clear(size_t idx) {
    bitmap[idx / BITS_PER_WORD] &= ~(1ULL << (idx % BITS_PER_WORD));
}

static inline bool bitmap_test(size_t idx) {
    return (bitmap[idx / BITS_PER_WORD] & (1ULL << (idx % BITS_PER_WORD))) != 0;
}

void pmm_init(paddr_t base, size_t length, uint64_t *bitmap_storage) {
    phys_base = base & ~(PAGE_SIZE - 1ULL);
    total_frames = length / PAGE_SIZE;
    bitmap = bitmap_storage;
    free_frames = 0;
    search_hint = 0;

    size_t words = (total_frames + BITS_PER_WORD - 1u) / BITS_PER_WORD;
    for (size_t i = 0; i < words; i++) {
        bitmap[i] = UINT64_MAX;
    }
}

void pmm_mark_region_free(paddr_t start, size_t len) {
    if (!bitmap || len < PAGE_SIZE) {
        return;
    }

    paddr_t aligned_start = (start + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
    paddr_t aligned_end   = (start + len) & ~(PAGE_SIZE - 1ULL);
    paddr_t phys_end      = phys_base + (paddr_t)total_frames * PAGE_SIZE;

    if (aligned_start < phys_base) aligned_start = phys_base;
    if (aligned_end > phys_end) aligned_end = phys_end;
    if (aligned_end <= aligned_start) return;

    size_t first_idx = (size_t)((aligned_start - phys_base) / PAGE_SIZE);
    size_t count     = (size_t)((aligned_end - aligned_start) / PAGE_SIZE);

    for (size_t i = 0; i < count; i++) {
        size_t idx = first_idx + i;
        if (bitmap_test(idx)) {
            bitmap_clear(idx);
            free_frames++;
        }
    }
}

void pmm_mark_region_used(paddr_t start, size_t len) {
    if (!bitmap || len == 0) {
        return;
    }

    paddr_t aligned_start = start & ~(PAGE_SIZE - 1ULL);
    paddr_t aligned_end   = (start + len + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
    paddr_t phys_end      = phys_base + (paddr_t)total_frames * PAGE_SIZE;

    if (aligned_start < phys_base) aligned_start = phys_base;
    if (aligned_end > phys_end) aligned_end = phys_end;
    if (aligned_end <= aligned_start) return;

    size_t first_idx = (size_t)((aligned_start - phys_base) / PAGE_SIZE);
    size_t count     = (size_t)((aligned_end - aligned_start) / PAGE_SIZE);

    for (size_t i = 0; i < count; i++) {
        size_t idx = first_idx + i;
        if (!bitmap_test(idx)) {
            bitmap_set(idx);
            if (free_frames > 0) free_frames--;
        }
    }
}

paddr_t pmm_alloc_page(void) {
    if (!bitmap || free_frames == 0 || total_frames == 0) {
        return 0;
    }

    size_t idx = search_hint;
    for (size_t scanned = 0; scanned < total_frames; scanned++) {
        if (!bitmap_test(idx)) {
            bitmap_set(idx);
            free_frames--;
            search_hint = (idx + 1u < total_frames) ? (idx + 1u) : 0;
            return phys_base + (paddr_t)idx * PAGE_SIZE;
        }
        idx++;
        if (idx >= total_frames) idx = 0;
    }
    return 0;
}

void pmm_free_page(paddr_t pa) {
    if (!bitmap || pa < phys_base) return;
    paddr_t offset = pa - phys_base;
    if ((offset % PAGE_SIZE) != 0) return;

    size_t idx = (size_t)(offset / PAGE_SIZE);
    if (idx >= total_frames || !bitmap_test(idx)) return;

    bitmap_clear(idx);
    free_frames++;
    if (idx < search_hint) search_hint = idx;
}

size_t pmm_free_frame_count(void) {
    return free_frames;
}
