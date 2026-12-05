/* timer.c - Timer interrupt setup (IDT + PIC + PIT)
 *
 * To take the CPU away from a running process we need a periodic
 * interrupt:
 *   1. IDT: tell the CPU that interrupt vector 32 runs timer_isr.
 *   2. PIC: move hardware IRQs to vectors 32..47 (0..31 are CPU
 *      exceptions) and unmask only IRQ0, the timer.
 *   3. PIT: make IRQ0 fire 'hz' times per second.
 */
#include "timer.h"
#include "scheduler.h"
#include "io.h"

#define PIC1_CMD       0x20
#define PIC1_DATA      0x21
#define PIC2_CMD       0xA0
#define PIC2_DATA      0xA1
#define PIC_EOI        0x20

#define PIT_CHANNEL0   0x40
#define PIT_CMD        0x43
#define PIT_FREQUENCY  1193182   /* PIT input clock in Hz */

#define TIMER_VECTOR   32

/* One IDT entry (interrupt gate) */
struct idt_entry {
    uint16_t offset_low;    /* handler address bits 0..15 */
    uint16_t selector;      /* code segment */
    uint8_t  zero;
    uint8_t  type_attr;     /* 0x8E = present, ring 0, 32-bit interrupt gate */
    uint16_t offset_high;   /* handler address bits 16..31 */
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[256];

extern void timer_isr(void);   /* ctxsw.S */

static void set_idt_entry(int vector, void (*handler)(void)) {
    uint16_t code_segment;
    __asm__ volatile ("mov %%cs, %0" : "=r"(code_segment));

    uint32_t addr = (uint32_t)handler;
    idt[vector].offset_low = addr & 0xFFFF;
    idt[vector].selector = code_segment;
    idt[vector].zero = 0;
    idt[vector].type_attr = 0x8E;
    idt[vector].offset_high = addr >> 16;
}

static void pic_remap(void) {
    outb(PIC1_CMD, 0x11);    /* start initialization */
    outb(PIC2_CMD, 0x11);
    outb(PIC1_DATA, 0x20);   /* master PIC: IRQ0-7  -> vectors 32-39 */
    outb(PIC2_DATA, 0x28);   /* slave PIC:  IRQ8-15 -> vectors 40-47 */
    outb(PIC1_DATA, 0x04);   /* slave is connected to master's IRQ2 */
    outb(PIC2_DATA, 0x02);
    outb(PIC1_DATA, 0x01);   /* 8086 mode */
    outb(PIC2_DATA, 0x01);
    outb(PIC1_DATA, 0xFE);   /* mask everything except IRQ0 (timer) */
    outb(PIC2_DATA, 0xFF);
}

void timer_init(int hz) {
    set_idt_entry(TIMER_VECTOR, timer_isr);
    struct idt_pointer idtp = { sizeof(idt) - 1, (uint32_t)idt };
    __asm__ volatile ("lidt %0" : : "m"(idtp));

    pic_remap();

    uint32_t divisor = PIT_FREQUENCY / hz;
    outb(PIT_CMD, 0x36);                     /* channel 0, square wave mode */
    outb(PIT_CHANNEL0, divisor & 0xFF);
    outb(PIT_CHANNEL0, (divisor >> 8) & 0xFF);
}

void timer_handler(void) {
    /* Acknowledge the interrupt first, because scheduler_tick() may
     * switch to another process and not come back here for a while. */
    outb(PIC1_CMD, PIC_EOI);
    scheduler_tick();
}
