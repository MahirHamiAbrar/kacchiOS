/* ctxsw.S - Context switch and timer interrupt entry */
.section .text
.global ctxsw
.global timer_isr
.extern timer_handler

/*
 * void ctxsw(uint32_t *old_esp, uint32_t new_esp)
 *
 * 1. Push EFLAGS and the callee-saved registers on the current stack.
 * 2. Store the stack pointer in *old_esp (the old process's PCB).
 * 3. Load new_esp (the new process's saved stack pointer).
 * 4. Pop that process's registers and "ret" to where it stopped
 *    (or to its start function, see create_process).
 * (eax, ecx, edx are caller-saved in C, so the caller already saved them.)
 */
ctxsw:
    pushfl
    pushl %ebp
    pushl %ebx
    pushl %esi
    pushl %edi

    movl 24(%esp), %eax      /* eax = old_esp (5 pushes + return addr = 24) */
    movl %esp, (%eax)        /* *old_esp = esp */
    movl 28(%esp), %esp      /* esp = new_esp -> now on the new stack */

    popl %edi
    popl %esi
    popl %ebx
    popl %ebp
    popfl
    ret

/*
 * Timer interrupt (IRQ0) entry point.
 * Save all registers, call the C handler (which may switch to another
 * process), then restore registers and return from the interrupt.
 */
timer_isr:
    pushal
    cld
    call timer_handler
    popal
    iret

.section .note.GNU-stack, "", @progbits
