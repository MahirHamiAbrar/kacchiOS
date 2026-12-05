/* timer.h - Timer interrupt setup */
#ifndef TIMER_H
#define TIMER_H

void timer_init(int hz);
void timer_handler(void);   /* called from timer_isr in ctxsw.S */

#endif
