/* memory.c - Memory manager (stack and heap allocation)
 *
 * The HEAP_SIZE bytes right after the kernel image (__kernel_end) are
 * split into blocks. Every block starts with a small header:
 *
 *   [header|data....][header|data..][header|data........]
 *
 * The headers form a linked list in address order.
 *
 * Allocation (FIRST FIT): walk the list, take the first free block that
 * is big enough, and split the unused part off as a new free block.
 *
 * Freeing: mark the block free, then merge free neighbours into one
 * block (coalescing) so memory does not break into many tiny pieces.
 *
 * Process stacks and heap memory come from the same pool. The header
 * remembers the block type and the owner pid, so when a process
 * terminates all of its memory can be given back.
 */
#include "memory.h"
#include "process.h"
#include "serial.h"
#include "io.h"

#define BLOCK_FREE   0
#define BLOCK_HEAP   1
#define BLOCK_STACK  2

typedef struct block {
    uint32_t size;        /* usable bytes after the header */
    int type;             /* BLOCK_FREE, BLOCK_HEAP or BLOCK_STACK */
    int owner;            /* pid of the owner, -1 when free */
    struct block* next;   /* next block in memory, NULL for the last one */
} block_t;

#define HEADER_SIZE  sizeof(block_t)   /* 16 bytes */
#define MIN_SPLIT    16                /* don't leave free pieces smaller than this */

extern char __kernel_end[];            /* defined in link.ld */
static block_t* heap_start;

void memory_init(void) {
    /* At the start the whole pool is one big free block */
    heap_start = (block_t*)__kernel_end;
    heap_start->size = HEAP_SIZE - HEADER_SIZE;
    heap_start->type = BLOCK_FREE;
    heap_start->owner = -1;
    heap_start->next = NULL;

    printf("[memory] pool at %p, %d KB\n", heap_start, HEAP_SIZE / 1024);
}

static void* block_data(block_t* b) {
    return (uint8_t*)b + HEADER_SIZE;
}

/* First fit allocation, used by both kmalloc and stack_alloc */
static void* alloc_block(uint32_t size, int type, int owner) {
    if (size == 0 || size > HEAP_SIZE) {
        return NULL;
    }
    size = (size + 7) & ~7u;   /* round up to a multiple of 8 */

    uint32_t mask = disable();
    for (block_t* b = heap_start; b != NULL; b = b->next) {
        if (b->type != BLOCK_FREE || b->size < size) {
            continue;
        }

        /* Split: the leftover part becomes a new free block */
        if (b->size >= size + HEADER_SIZE + MIN_SPLIT) {
            block_t* rest = (block_t*)((uint8_t*)b + HEADER_SIZE + size);
            rest->size = b->size - size - HEADER_SIZE;
            rest->type = BLOCK_FREE;
            rest->owner = -1;
            rest->next = b->next;
            b->size = size;
            b->next = rest;
        }

        b->type = type;
        b->owner = owner;
        restore(mask);
        return block_data(b);
    }
    restore(mask);
    return NULL;   /* no free block is big enough */
}

/* Join every run of neighbouring free blocks into a single block */
static void merge_free_blocks(void) {
    for (block_t* b = heap_start; b != NULL; b = b->next) {
        while (b->type == BLOCK_FREE && b->next != NULL && b->next->type == BLOCK_FREE) {
            b->size += HEADER_SIZE + b->next->size;
            b->next = b->next->next;
        }
    }
}

/* Mark the block holding ptr free. Rejects pointers we never handed out. */
static void free_block(void* ptr, int type, const char* caller) {
    if (ptr == NULL) {
        return;
    }

    uint32_t mask = disable();
    block_t* b = heap_start;
    while (b != NULL && block_data(b) != ptr) {
        b = b->next;
    }

    if (b == NULL || b->type != type) {
        printf("[memory] %s: invalid or already freed pointer %p\n", caller, ptr);
    } else {
        b->type = BLOCK_FREE;
        b->owner = -1;
        merge_free_blocks();
    }
    restore(mask);
}

void* kmalloc(uint32_t size) {
    return alloc_block(size, BLOCK_HEAP, getpid());
}

void kfree(void* ptr) {
    free_block(ptr, BLOCK_HEAP, "kfree");
}

void* stack_alloc(int pid, uint32_t size) {
    return alloc_block(size, BLOCK_STACK, pid);
}

void stack_free(void* stack_base) {
    free_block(stack_base, BLOCK_STACK, "stack_free");
}

int free_process_memory(int pid) {
    int count = 0;
    uint32_t mask = disable();
    for (block_t* b = heap_start; b != NULL; b = b->next) {
        if (b->type == BLOCK_HEAP && b->owner == pid) {
            b->type = BLOCK_FREE;
            b->owner = -1;
            count++;
        }
    }
    merge_free_blocks();
    restore(mask);
    return count;
}

void print_memory_map(void) {
    const char* type_names[] = { "free", "heap", "stack" };
    uint32_t used = 0, free = 0;

    uint32_t mask = disable();
    printf("ADDRESS     SIZE      TYPE   OWNER\n");
    for (block_t* b = heap_start; b != NULL; b = b->next) {
        printf("%p  %-8u  %-5s  ", block_data(b), b->size, type_names[b->type]);
        if (b->owner >= 0) printf("%d\n", b->owner);
        else               printf("-\n");

        if (b->type == BLOCK_FREE) free += b->size;
        else                       used += b->size;
    }
    printf("used: %u bytes, free: %u bytes\n", used, free);
    restore(mask);
}
