/* scheduler.h - Priority scheduler with round robin, aging and preemption */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#define TIMER_HZ      100   /* timer interrupts per second (1 tick = 10 ms) */
#define TIME_QUANTUM  10    /* default ticks a process may run before preemption */

void resched(void);         /* pick the next process and switch to it */
void yield(void);           /* give up the CPU voluntarily */
void sleep(int ticks);      /* block the current process for some ticks */
void scheduler_tick(void);  /* called on every timer interrupt */

int  set_time_quantum(int ticks);
int  get_time_quantum(void);

#endif
