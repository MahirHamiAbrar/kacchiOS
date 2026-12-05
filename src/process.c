/* process.c - Process manager
 *
 * The process table (proctab) has NPROC entries; the index is the pid.
 * Slot 0 is the null process (kmain itself), which never terminates and
 * always stays READY or CURRENT, so the scheduler always has something
 * to run.
 *
 * State transitions:
 *
 *   create ----> READY <------------> CURRENT ----> TERMINATED
 *                  ^     resched()       |    kill / return
 *                  |                     |
 *                  +--- SLEEPING <-------+  sleep()
 *                  +--- RECEIVING <------+  receive()
 *                       (send() wakes it up)
 */
#include "process.h"
#include "memory.h"
#include "scheduler.h"
#include "serial.h"
#include "io.h"

pcb_t proctab[NPROC];
int current_pid = NULL_PID;

static void copy_name(char* dest, const char* src) {
    int i = 0;
    while (src[i] && i < PROC_NAME_LEN - 1) {
        dest[i] = src[i];
        i++;
    }
    dest[i] = '\0';
}

void process_init(void) {
    /* proctab lives in .bss, so every slot already starts as PR_FREE.
     * kmain becomes the null process; it keeps using the boot stack. */
    pcb_t* p = &proctab[NULL_PID];
    copy_name(p->name, "null");
    p->state = PR_CURRENT;
    p->priority = 0;          /* lowest priority of all */
    p->stack_base = NULL;
    current_pid = NULL_PID;
}

/* Find an unused slot (never used, or the process already terminated) */
static int find_free_slot(void) {
    for (int pid = 1; pid < NPROC; pid++) {
        if (proctab[pid].state == PR_FREE || proctab[pid].state == PR_TERMINATED) {
            return pid;
        }
    }
    return -1;
}

int create_process(const char* name, void (*func)(void), int priority) {
    if (func == NULL || priority < 1 || priority > MAX_PRIORITY) {
        printf("[process] create failed: bad function or priority %d\n", priority);
        return -1;
    }

    uint32_t mask = disable();

    int pid = find_free_slot();
    if (pid == -1) {
        printf("[process] create failed: process table is full\n");
        restore(mask);
        return -1;
    }

    void* stack = stack_alloc(pid, STACK_SIZE);
    if (stack == NULL) {
        printf("[process] create failed: out of memory\n");
        restore(mask);
        return -1;
    }

    pcb_t* p = &proctab[pid];
    copy_name(p->name, name ? name : "noname");
    p->priority = priority;
    p->age = 0;
    p->stack_base = stack;
    p->cpu_ticks = 0;
    p->sleep_ticks = 0;
    p->msg = 0;
    p->has_msg = 0;

    /*
     * Build the stack so the first ctxsw() into this process "returns"
     * into func. It must look exactly like what ctxsw() pushes:
     *
     *   top -> process_exit   (func returns here when it is done)
     *          func           (ctxsw's "ret" jumps here)
     *          EFLAGS         (0x200 = interrupts enabled)
     *          ebp, ebx, esi, edi = 0
     */
    uint32_t* sp = (uint32_t*)((uint8_t*)stack + STACK_SIZE);
    *--sp = (uint32_t)process_exit;
    *--sp = (uint32_t)func;
    *--sp = 0x200;
    *--sp = 0;   /* ebp */
    *--sp = 0;   /* ebx */
    *--sp = 0;   /* esi */
    *--sp = 0;   /* edi */
    p->esp = (uint32_t)sp;

    p->state = PR_READY;
    printf("[process] created pid %d '%s' (priority %d)\n", pid, p->name, priority);

    restore(mask);
    return pid;
}

int kill_process(int pid) {
    uint32_t mask = disable();

    if (!is_valid_pid(pid) || pid == NULL_PID ||
        proctab[pid].state == PR_FREE || proctab[pid].state == PR_TERMINATED) {
        restore(mask);
        return -1;
    }

    pcb_t* p = &proctab[pid];

    /* Give back all memory of the process.
     * If it is the current process we are still running on this stack,
     * but nothing can reuse it before we switch away below. */
    stack_free(p->stack_base);
    int blocks = free_process_memory(pid);
    p->stack_base = NULL;
    p->has_msg = 0;
    p->state = PR_TERMINATED;

    printf("[process] pid %d '%s' terminated (stack freed, %d heap block(s) freed)\n",
           pid, p->name, blocks);

    if (pid == current_pid) {
        resched();   /* never returns: this process is gone */
    }

    restore(mask);
    return 0;
}

/* A process whose function returns ends up here (see create_process) */
void process_exit(void) {
    kill_process(current_pid);
}

/* ------------------------- Utility functions ------------------------- */

int getpid(void) {
    return current_pid;
}

int is_valid_pid(int pid) {
    return pid >= 0 && pid < NPROC;
}

const char* get_process_name(int pid) {
    return is_valid_pid(pid) ? proctab[pid].name : "?";
}

proc_state_t get_process_state(int pid) {
    return is_valid_pid(pid) ? proctab[pid].state : PR_FREE;
}

int get_process_priority(int pid) {
    return is_valid_pid(pid) ? proctab[pid].priority : -1;
}

uint32_t get_process_cpu_ticks(int pid) {
    return is_valid_pid(pid) ? proctab[pid].cpu_ticks : 0;
}

const char* state_name(proc_state_t state) {
    switch (state) {
    case PR_FREE:       return "FREE";
    case PR_CURRENT:    return "CURRENT";
    case PR_READY:      return "READY";
    case PR_SLEEPING:   return "SLEEPING";
    case PR_RECEIVING:  return "RECEIVING";
    case PR_TERMINATED: return "TERMINATED";
    }
    return "?";
}

void print_process_table(void) {
    uint32_t mask = disable();
    printf("PID  NAME            STATE       PRIO  AGE  CPU\n");
    for (int pid = 0; pid < NPROC; pid++) {
        pcb_t* p = &proctab[pid];
        if (p->state == PR_FREE) {
            continue;
        }
        printf("%-3d  %-14s  %-10s  %-4d  %-3d  %u\n",
               pid, p->name, state_name(p->state), p->priority, p->age, p->cpu_ticks);
    }
    restore(mask);
}

/* ------------------------ Inter-process communication ------------------------
 * Each process has room for ONE message. send() fails if the receiver
 * already has an unread message (first message wins, sender never blocks).
 * receive() blocks in PR_RECEIVING until a message arrives.
 */

int send(int pid, uint32_t msg) {
    uint32_t mask = disable();

    if (!is_valid_pid(pid) || proctab[pid].state == PR_FREE ||
        proctab[pid].state == PR_TERMINATED || proctab[pid].has_msg) {
        restore(mask);
        return -1;
    }

    proctab[pid].msg = msg;
    proctab[pid].has_msg = 1;
    if (proctab[pid].state == PR_RECEIVING) {
        proctab[pid].state = PR_READY;   /* wake up the waiting receiver */
    }

    restore(mask);
    return 0;
}

uint32_t receive(void) {
    uint32_t mask = disable();
    pcb_t* p = &proctab[current_pid];

    /* The null process must never block, otherwise nothing could run */
    if (!p->has_msg && current_pid != NULL_PID) {
        p->state = PR_RECEIVING;
        resched();   /* comes back here after send() made us READY */
    }

    uint32_t msg = p->msg;
    p->has_msg = 0;
    restore(mask);
    return msg;
}
