/* memory.h - Memory manager (stack and heap allocation) */
#ifndef MEMORY_H
#define MEMORY_H

#include "types.h"

#define HEAP_SIZE   (1024 * 1024)   /* 1 MB of memory managed after the kernel */
#define STACK_SIZE  8192            /* stack size given to every process */

void  memory_init(void);

/* Heap: memory a process asks for while running */
void* kmalloc(uint32_t size);
void  kfree(void* ptr);

/* Stack: memory the process manager gives each new process */
void* stack_alloc(int pid, uint32_t size);
void  stack_free(void* stack_base);

/* Free every heap block still owned by pid. Returns how many were freed. */
int   free_process_memory(int pid);

void  print_memory_map(void);

#endif
