/* process.h - Process manager */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define NPROC          16    /* size of the process table */
#define NULL_PID       0     /* the null process always uses slot 0 */
#define MAX_PRIORITY   20    /* user processes get priority 1..MAX_PRIORITY */
#define PROC_NAME_LEN  16

/* Process states */
typedef enum {
    PR_FREE = 0,     /* table slot never used */
    PR_CURRENT,      /* running on the CPU right now */
    PR_READY,        /* waiting for the CPU */
    PR_SLEEPING,     /* waiting for some timer ticks to pass */
    PR_RECEIVING,    /* waiting for a message (IPC) */
    PR_TERMINATED    /* finished; slot can be reused */
} proc_state_t;

/* One entry of the process table (Process Control Block) */
typedef struct {
    char name[PROC_NAME_LEN];
    proc_state_t state;
    int priority;          /* fixed priority, higher runs first */
    int age;               /* bonus added while waiting (aging) */
    uint32_t esp;          /* saved stack pointer while not running */
    void* stack_base;      /* lowest address of the stack (NULL for null process) */
    uint32_t cpu_ticks;    /* timer ticks this process has run */
    int sleep_ticks;       /* ticks left to sleep (PR_SLEEPING) */
    uint32_t msg;          /* one-word message buffer (IPC) */
    int has_msg;           /* 1 if msg holds an unread message */
} pcb_t;

extern pcb_t proctab[NPROC];
extern int current_pid;

void process_init(void);
int  create_process(const char* name, void (*func)(void), int priority);
int  kill_process(int pid);
void process_exit(void);

/* Utility functions */
int          getpid(void);
int          is_valid_pid(int pid);
const char*  get_process_name(int pid);
proc_state_t get_process_state(int pid);
int          get_process_priority(int pid);
uint32_t     get_process_cpu_ticks(int pid);
const char*  state_name(proc_state_t state);
void         print_process_table(void);

/* Inter-process communication (one-word messages, like XINU) */
int      send(int pid, uint32_t msg);
uint32_t receive(void);

#endif
