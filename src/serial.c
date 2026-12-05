/* serial.c - Serial port driver (COM1) */
#include "serial.h"
#include "io.h"

#define COM1 0x3F8   /* I/O port base address for COM1 */

/*
You can find more information here: https://caro.su/msx/ocm_de1/16550.pdf

Your Keyboard
    ↓
Terminal (stdin)
    ↓
QEMU (-serial stdio)
    ↓
Emulated COM1 port (0x3F8)
    ↓
serial_getc() reads from COM1
    ↓
Your OS receives the character

If you want real keyboard input, you'd need to add a keyboard driver.
*/

void serial_init(void) {
    outb(COM1 + 1, 0x00);    /* Disable interrupts */
    outb(COM1 + 3, 0x80);    /* Enable DLAB (set baud rate divisor) */
    outb(COM1 + 0, 0x03);    /* Divisor low byte (38400 baud) */
    outb(COM1 + 1, 0x00);    /* Divisor high byte */
    outb(COM1 + 3, 0x03);    /* 8 bits, no parity, 1 stop bit */
    outb(COM1 + 2, 0xC7);    /* Enable FIFO, clear, 14-byte threshold */
    outb(COM1 + 4, 0x0B);    /* IRQs enabled, RTS/DSR set */
}

static int is_transmit_empty(void) {
    return inb(COM1 + 5) & 0x20;
}

void serial_putc(char c) {
    if (c == '\n') {
        serial_putc('\r');  /* Add carriage return */
    }
    while (!is_transmit_empty());
    outb(COM1, c);
}

void serial_puts(const char* str) {
    while (*str) {
        serial_putc(*str++);
    }
}

/* Returns non-zero if a character is waiting to be read */
int serial_has_input(void) {
    return inb(COM1 + 5) & 0x01;
}

char serial_getc(void) {
    while (!serial_has_input());
    return inb(COM1);
}

/* ---------------------------------------------------------------
 * printf - tiny formatted output for debugging and messages
 * --------------------------------------------------------------- */

typedef __builtin_va_list va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#define va_end(ap)         __builtin_va_end(ap)

static void print_padding(int count) {
    while (count-- > 0) {
        serial_putc(' ');
    }
}

static void print_string(const char* s, int width, int left_align) {
    int len = 0;
    while (s[len]) {
        len++;
    }
    if (!left_align) print_padding(width - len);
    serial_puts(s);
    if (left_align) print_padding(width - len);
}

static void print_number(uint32_t n, int base, int negative, int width, int left_align) {
    char buf[12];
    int len = 0;

    /* Digits come out in reverse order */
    do {
        buf[len++] = "0123456789abcdef"[n % base];
        n /= base;
    } while (n > 0);
    if (negative) {
        buf[len++] = '-';
    }

    if (!left_align) print_padding(width - len);
    for (int i = len - 1; i >= 0; i--) {
        serial_putc(buf[i]);
    }
    if (left_align) print_padding(width - len);
}

void printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);

    /* Interrupts off so a context switch can't mix two lines together */
    uint32_t mask = disable();

    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            serial_putc(*fmt);
            continue;
        }
        fmt++;

        /* Optional '-' (left align) and width, e.g. %-10s or %4d */
        int left_align = 0, width = 0;
        if (*fmt == '-') {
            left_align = 1;
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }
        if (*fmt == '\0') {
            break;  /* format string ended right after '%' */
        }

        switch (*fmt) {
        case 'd': {
            int v = va_arg(args, int);
            if (v < 0) print_number(-(uint32_t)v, 10, 1, width, left_align);
            else       print_number(v, 10, 0, width, left_align);
            break;
        }
        case 'u': print_number(va_arg(args, uint32_t), 10, 0, width, left_align); break;
        case 'x': print_number(va_arg(args, uint32_t), 16, 0, width, left_align); break;
        case 'p':
            serial_puts("0x");
            print_number((uint32_t)va_arg(args, void*), 16, 0, width, left_align);
            break;
        case 's': {
            const char* s = va_arg(args, const char*);
            print_string(s ? s : "(null)", width, left_align);
            break;
        }
        case 'c': serial_putc((char)va_arg(args, int)); break;
        case '%': serial_putc('%'); break;
        default:  /* unknown format: print it as is */
            serial_putc('%');
            serial_putc(*fmt);
        }
    }

    restore(mask);
    va_end(args);
}
