/* scheduler.c - Scheduler and context switch
 *
 * Policy:
 *   - The READY process with the highest (priority + age) runs.
 *   - Ties are broken round robin: the search starts right after the
 *     current process, so equal processes take turns.
 *   - Aging: every time a READY process is passed over, its age goes up
 *     by 1. When it finally runs its age goes back to 0. So even a low
 *     priority process gets the CPU eventually (no starvation).
 *   - Preemption: a timer interrupt arrives every tick. When the current
 *     process has used up its time quantum, resched() is called.
 *
 * resched() must always be called with interrupts disabled.
 */
#include "scheduler.h"
#include "process.h"
#include "io.h"

/* ctxsw.S: save registers on the old stack, load them from the new one */
extern void ctxsw(uint32_t* old_esp, uint32_t new_esp);

static int time_quantum = TIME_QUANTUM;
static int quantum_left = TIME_QUANTUM;

/* Returns the pid that should run next. The null process is always READY
 * (it never sleeps or blocks), so this always finds a process. */
static int pick_next(void) {
    int best = NULL_PID;
    int best_priority = -1;

    /* Start after the current process; the current one is checked last */
    for (int i = 1; i <= NPROC; i++) {
        int pid = (current_pid + i) % NPROC;
        if (proctab[pid].state != PR_READY) {
            continue;
        }
        int effective = proctab[pid].priority + proctab[pid].age;
        if (effective > best_priority) {   /* '>' keeps the first one on ties */
            best = pid;
            best_priority = effective;
        }
    }
    return best;
}

void resched(void) {
    pcb_t* old = &proctab[current_pid];

    /* If the current process is still runnable it competes again.
     * (If it went to sleep / is waiting / terminated, its state is
     * already set and it is simply left out.) */
    if (old->state == PR_CURRENT) {
        old->state = PR_READY;
    }

    int next = pick_next();

    /* Aging: everyone who has to keep waiting gets a little older */
    for (int pid = 0; pid < NPROC; pid++) {
        if (pid != next && proctab[pid].state == PR_READY) {
            proctab[pid].age++;
        }
    }
    proctab[next].age = 0;
    proctab[next].state = PR_CURRENT;
    quantum_left = time_quantum;

    if (next == current_pid) {
        return;   /* same process keeps running */
    }

    current_pid = next;
    ctxsw(&old->esp, proctab[next].esp);
    /* We get here again when someone switches back to the old process */
}

void yield(void) {
    uint32_t mask = disable();
    resched();
    restore(mask);
}

void sleep(int ticks) {
    /* The null process must never sleep, otherwise nothing could run */
    if (ticks <= 0 || current_pid == NULL_PID) {
        yield();
        return;
    }

    uint32_t mask = disable();
    proctab[current_pid].sleep_ticks = ticks;
    proctab[current_pid].state = PR_SLEEPING;
    resched();
    restore(mask);
}

/* Called from the timer interrupt (interrupts are already disabled) */
void scheduler_tick(void) {
    int woke_up = 0;

    /* Wake up sleeping processes whose time is over */
    for (int pid = 0; pid < NPROC; pid++) {
        if (proctab[pid].state == PR_SLEEPING) {
            proctab[pid].sleep_ticks--;
            if (proctab[pid].sleep_ticks <= 0) {
                proctab[pid].state = PR_READY;
                woke_up = 1;
            }
        }
    }

    proctab[current_pid].cpu_ticks++;
    quantum_left--;

    /* Preempt when the quantum is used up, or let a woken process compete now */
    if (quantum_left <= 0 || woke_up) {
        resched();
    }
}

int set_time_quantum(int ticks) {
    if (ticks < 1) {
        return -1;
    }
    time_quantum = ticks;
    return 0;
}

int get_time_quantum(void) {
    return time_quantum;
}
