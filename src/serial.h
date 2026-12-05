/* serial.h - Serial port driver interface */
#ifndef SERIAL_H
#define SERIAL_H

#include "types.h"

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char* str);
char serial_getc(void);
int  serial_has_input(void);

/* Minimal printf: supports %d %u %x %p %s %c %% and a width like %-10s or %5d */
void printf(const char* fmt, ...);

#endif
