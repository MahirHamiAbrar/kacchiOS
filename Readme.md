# 🍚 kacchiOS

A minimal, educational baremetal operating system designed for teaching OS fundamentals.

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Build](https://img.shields.io/badge/build-passing-brightgreen.svg)]()
[![Platform](https://img.shields.io/badge/platform-x86-lightgrey.svg)]()

## 📖 Overview

kacchiOS is a simple, bare-metal operating system built from scratch for educational purposes. It provides a clean foundation for students to learn operating system concepts by implementing core components themselves.

### Features

- ✅ **Multiboot-compliant bootloader** - Boots via GRUB/QEMU
- ✅ **Serial I/O driver** (COM1) with a small `printf()`
- ✅ **Memory manager** - stack and heap allocation/deallocation (first fit + coalescing)
- ✅ **Process manager** - process table, creation, state transitions, termination, IPC
- ✅ **Scheduler** - preemptive priority round robin with aging and configurable time quantum
- ✅ **Shell** (runs as the null process) with demo programs

## 🚀 Quick Start

### Prerequisites

```bash
# On Ubuntu/Debian
sudo apt-get install build-essential qemu-system-x86 gcc-multilib
```

### Build and Run

```bash
cd src
make clean
make
make run
```

You should see:
```
========================================
    kacchiOS - Minimal Baremetal OS
========================================
[memory] pool at 0x108000, 1024 KB
[timer] 100 Hz, time quantum 10 ticks
Type 'help' for commands.

kacchiOS>
```

### Shell commands

| Command | Description |
|---------|-------------|
| `help` | List commands |
| `ps` | Show the process table |
| `mem` | Show the memory map (every block, its type and owner) |
| `run counter` | Process that prints 4 numbers, sleeping 4 s between them |
| `run hogs` | Two CPU-bound processes (priority 8 and 3), each needing 10 s of CPU: shows preemption and aging (watch with `ps`) |
| `run ipc` | Producer sends 3 messages to a consumer (send / receive) |
| `run memtest` | kmalloc / kfree, first-fit reuse, double free, leaked memory freed on exit |
| `run fill` | Creates sleeping processes until the process table is full |
| `kill <pid>` | Terminate a process |
| `quantum [n]` | Show or set the time quantum in ticks (1 tick = 10 ms) |

## 🧠 Design

### Memory manager (`memory.c`)

- 1 MB pool right after the kernel image (`__kernel_end`).
- The pool is a linked list of blocks; each block has a header with its
  size, type (`free` / `heap` / `stack`) and owner pid.
- **Allocation:** first fit. The first free block that is big enough is
  used and the leftover part is split off as a new free block.
- **Deallocation:** the block is marked free and neighbouring free blocks
  are merged (coalescing), which keeps fragmentation low.
- `kmalloc` / `kfree` for heap memory, `stack_alloc` / `stack_free` for
  process stacks. Invalid pointers and double frees are reported.
- When a process terminates, its stack and any heap blocks it forgot to
  free are released (`free_process_memory`).

### Process manager (`process.c`)

- Process table `proctab[NPROC]` (16 entries); the index is the pid.
- Pid 0 is the **null process** (`kmain` itself). It runs the shell, has
  the lowest priority and never sleeps or terminates.
- States: `FREE`, `CURRENT`, `READY`, `SLEEPING`, `RECEIVING`, `TERMINATED`.

```
create --> READY <---- resched() ----> CURRENT --> TERMINATED
             ^                            |       (kill / function returns)
             +------ SLEEPING <-----------+  sleep()
             +------ RECEIVING <----------+  receive()   (send() wakes it)
```

- `create_process` allocates a stack and builds a fake stack frame so
  the first context switch "returns" into the process function. When the
  function returns, it falls into `process_exit`, which terminates it.
- `kill_process` frees the memory and marks the process `TERMINATED`;
  the slot can then be reused.
- Utilities: `getpid`, `get_process_name`, `get_process_state`,
  `get_process_priority`, `get_process_cpu_ticks`, `print_process_table`.
- **IPC** (like XINU): every process has room for one one-word message.
  `send` fails if the receiver already has an unread message or does not
  exist; `receive` blocks in `RECEIVING` until a message arrives.

### Scheduler (`scheduler.c`, `ctxsw.S`, `timer.c`)

- **Policy:** the READY process with the highest `priority + age` runs.
  Ties are broken round robin (the search starts after the current process).
- **Aging:** each time a READY process is passed over, its age grows by 1;
  it resets to 0 when the process runs. Low priority processes cannot starve.
- **Preemption:** the PIT fires 100 times per second. When the current
  process has used its time quantum (default `TIME_QUANTUM` = 10 ticks,
  changeable with `quantum n`), `resched()` picks the next process.
- **Context switch:** `ctxsw` (assembly) pushes the registers and flags on
  the old process's stack, saves its stack pointer in the PCB, loads the
  new process's stack pointer and pops its registers.

## 📁 Project Structure

```
kacchiOS/
├── src/
│   ├── boot.S          # Bootloader entry point
│   ├── kernel.c        # kmain, shell (null process), demo processes
│   ├── memory.c/.h     # Memory manager
│   ├── process.c/.h    # Process manager + IPC
│   ├── scheduler.c/.h  # Scheduler
│   ├── ctxsw.S         # Context switch + timer interrupt entry
│   ├── timer.c/.h      # IDT, PIC and PIT setup
│   ├── serial.c/.h     # Serial driver (COM1) + printf
│   ├── string.c/.h     # String helpers
│   ├── types.h, io.h   # Basic types, port I/O, interrupt on/off
│   ├── link.ld         # Linker script
│   └── Makefile
├── docs/
│   ├── Checklist.pdf
│   ├── Project_Report.pdf
│   └── Individual_Contribution.pdf
├── video/
│   └── Demo_Video.mp4  # boot and every shell command, about 2.5 minutes
└── Readme.md
```

## 🛠️ Build System

### Makefile Targets

| Command | Description |
|---------|-------------|
| `make` or `make all` (inside `src/`) | Build kernel.elf |
| `make run` | Run in QEMU (serial output only) |
| `make run-vga` | Run in QEMU (with VGA window) |
| `make debug` | Run in debug mode (GDB ready) |
| `make clean` | Remove build artifacts |

## 📚 Learning Resources

### Recommended Reading

- [XINU OS](https://xinu.cs.purdue.edu/) - Educational OS similar to kacchiOS
- [OSDev Wiki](https://wiki.osdev.org/) - Comprehensive OS development guide
- [The Little OS Book](https://littleosbook.github.io/) - Practical OS development
- [Operating Systems: Three Easy Pieces](https://pages.cs.wisc.edu/~remzi/OSTEP/) - OS concepts textbook

### Related Topics

- x86 Assembly Language
- Memory Management
- Process Scheduling
- System Calls
- Interrupt Handling

## 🤝 Contributing

Contributions are welcome! Please feel free to submit issues and pull requests.

### Guidelines

1. Keep code simple and educational
2. Add comments explaining complex concepts
3. Follow existing code style
4. Test changes in QEMU before submitting

## 📄 License

This project is licensed under the MIT License.

## 👨‍🏫 About

kacchiOS was created as an educational tool for teaching operating system concepts. It provides a minimal, working foundation that students can extend to learn core OS principles through hands-on implementation.

## 🙏 Acknowledgments

- Inspired by XINU OS
- Built with guidance from OSDev community
- Thanks to all students who have contributed
