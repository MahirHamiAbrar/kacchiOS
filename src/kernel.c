/* kernel.c - Kernel entry, null process (a small shell) and demo processes */
#include "types.h"
#include "io.h"
#include "serial.h"
#include "string.h"
#include "memory.h"
#include "process.h"
#include "scheduler.h"
#include "timer.h"

#define MAX_INPUT 128

/* ============================ Demo processes ============================
 * Started from the shell with "run <name>". When a process function
 * returns, the process terminates automatically (see create_process).
 */

/* counter: prints a few numbers and sleeps in between */
static void counter_process(void) {
    int pid = getpid();
    for (int i = 1; i <= 4; i++) {
        printf("[counter %d] count %d\n", pid, i);
        sleep(400);   /* 400 ticks = 4 seconds */
    }
}

/* hog: CPU-bound, never gives up the CPU. Only the timer can stop it.
 * It stays quiet while working, so "ps" can be used to watch it. */
static void hog_process(void) {
    int pid = getpid();
    while (get_process_cpu_ticks(pid) < 1000) {
        /* busy: run until we got 1000 ticks (10 seconds) of CPU time */
    }
    printf("[%s %d] finished after 1000 ticks of CPU\n", get_process_name(pid), pid);
}

/* fill: a quiet process used to fill up the process table */
static void sleeper_process(void) {
    sleep(2000);   /* 20 seconds */
}

/* ipc: producer sends numbers, consumer waits for them */
static int consumer_pid = -1;

static void consumer_process(void) {
    for (int i = 0; i < 3; i++) {
        uint32_t msg = receive();   /* waits in RECEIVING state */
        printf("[consumer] received %u\n", msg);
    }
}

static void producer_process(void) {
    for (uint32_t msg = 100; msg <= 300; msg += 100) {
        if (send(consumer_pid, msg) == 0) {
            printf("[producer] sent %u\n", msg);
        } else {
            printf("[producer] send %u failed\n", msg);
        }
        sleep(400);   /* 4 seconds */
    }
    /* The consumer has received 3 messages and exited, so this must fail */
    if (send(consumer_pid, 999) != 0) {
        printf("[producer] send to terminated consumer failed (expected)\n");
    }
}

/* memtest: uses the heap, frees some memory and leaks the rest */
static void memtest_process(void) {
    char* a = kmalloc(100);
    char* b = kmalloc(2000);
    char* c = kmalloc(500);
    printf("[memtest] a=%p b=%p c=%p\n", a, b, c);

    kfree(b);
    char* d = kmalloc(1000);   /* first fit: reuses the hole left by b */
    printf("[memtest] freed b, then d=%p (same place as b)\n", d);

    printf("[memtest] kmalloc(0) = %p, kmalloc(2 MB) = %p\n", kmalloc(0), kmalloc(2 * 1024 * 1024));

    kfree(d);
    kfree(d);                  /* double free: memory manager reports it */

    print_memory_map();
    printf("[memtest] exiting without freeing a and c\n");
}

/* ================================ Shell ================================
 * The null process runs this shell. Because it has the lowest priority
 * it calls yield() while waiting for input, so other processes can run.
 */

static void read_line(char* buf, int max) {
    int pos = 0;
    while (1) {
        if (!serial_has_input()) {
            yield();
            continue;
        }
        char c = serial_getc();

        if (c == '\r' || c == '\n') {
            buf[pos] = '\0';
            serial_puts("\n");
            return;
        } else if ((c == '\b' || c == 0x7F) && pos > 0) {
            pos--;
            serial_puts("\b \b");
        } else if (c >= 32 && c < 127 && pos < max - 1) {
            buf[pos++] = c;
            serial_putc(c);
        }
    }
}

/* Split "cmd arg" in place: returns a pointer to arg ("" if none) */
static char* split_argument(char* line) {
    while (*line && *line != ' ') {
        line++;
    }
    if (*line == '\0') {
        return line;
    }
    *line++ = '\0';
    while (*line == ' ') {
        line++;
    }
    return line;
}

static void show_help(void) {
    printf("Commands:\n");
    printf("  help            show this help\n");
    printf("  ps              show the process table\n");
    printf("  mem             show the memory map\n");
    printf("  run <program>   start a demo: counter, hogs, ipc, memtest, fill\n");
    printf("  kill <pid>      terminate a process\n");
    printf("  quantum [n]     show or set the time quantum (ticks)\n");
}

static void run_program(const char* name) {
    if (strcmp(name, "counter") == 0) {
        create_process("counter", counter_process, 5);
    } else if (strcmp(name, "hogs") == 0) {
        create_process("hog-high", hog_process, 8);
        create_process("hog-low", hog_process, 3);
    } else if (strcmp(name, "ipc") == 0) {
        consumer_pid = create_process("consumer", consumer_process, 5);
        create_process("producer", producer_process, 5);
    } else if (strcmp(name, "memtest") == 0) {
        create_process("memtest", memtest_process, 5);
    } else if (strcmp(name, "fill") == 0) {
        /* keep creating until create_process() reports the table is full */
        while (create_process("sleeper", sleeper_process, 1) != -1) {
        }
    } else {
        printf("unknown program '%s' (try: counter, hogs, ipc, memtest, fill)\n", name);
    }
}

static void shell(void) {
    char line[MAX_INPUT];

    while (1) {
        printf("kacchiOS> ");
        read_line(line, MAX_INPUT);

        char* arg = split_argument(line);

        if (line[0] == '\0') {
            continue;
        } else if (strcmp(line, "help") == 0) {
            show_help();
        } else if (strcmp(line, "ps") == 0) {
            print_process_table();
        } else if (strcmp(line, "mem") == 0) {
            print_memory_map();
        } else if (strcmp(line, "run") == 0) {
            run_program(arg);
        } else if (strcmp(line, "kill") == 0) {
            int pid = str_to_int(arg);
            if (pid < 0) {
                printf("usage: kill <pid>\n");
            } else if (pid == NULL_PID) {
                printf("cannot kill the null process (it runs this shell)\n");
            } else if (kill_process(pid) != 0) {
                printf("kill: no running process with pid '%s'\n", arg);
            }
        } else if (strcmp(line, "quantum") == 0) {
            if (arg[0] != '\0' && set_time_quantum(str_to_int(arg)) != 0) {
                printf("quantum: must be a number >= 1\n");
            }
            printf("time quantum = %d ticks (%d ms)\n",
                   get_time_quantum(), get_time_quantum() * 1000 / TIMER_HZ);
        } else {
            printf("unknown command '%s', type 'help'\n", line);
        }
    }
}

void kmain(void) {
    serial_init();

    printf("\n");
    printf("========================================\n");
    printf("    kacchiOS - Minimal Baremetal OS\n");
    printf("========================================\n");

    memory_init();
    process_init();          /* kmain becomes the null process (pid 0) */
    timer_init(TIMER_HZ);
    printf("[timer] %d Hz, time quantum %d ticks\n", TIMER_HZ, get_time_quantum());
    enable();                /* interrupts on: preemptive scheduling starts */

    printf("Type 'help' for commands.\n\n");
    shell();                 /* the null process never returns */
}
