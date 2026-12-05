/* io.h - Low-level I/O port operations and interrupt control */
#ifndef IO_H
#define IO_H

#include "types.h"

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/*
 * disable() turns interrupts off and returns the old EFLAGS.
 * restore(mask) puts EFLAGS back, so interrupts are only re-enabled
 * if they were enabled before. Use them as a pair around code that
 * must not be interrupted by a context switch (same idea as XINU).
 */
static inline uint32_t disable(void) {
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void restore(uint32_t flags) {
    __asm__ volatile ("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

static inline void enable(void) {
    __asm__ volatile ("sti" : : : "memory");
}

#endif
