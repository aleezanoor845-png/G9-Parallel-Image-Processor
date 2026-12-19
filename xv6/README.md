# Group 9 - xv6 System Call Extensions

## Baseline

Official MIT xv6-RISC-V:
https://github.com/mit-pdos/xv6-riscv.git

Baseline commit:
077323a8f0b3440fcc3d082096a2d83fe5461d70

This baseline was selected for compatibility with
the available Ubuntu 20.04 development environment.
The instructor's preferred revision was not specified.

## Group Members

1. Aleeza Noor - getforkcount()
2. Ayesha Khan - getschedcount()
3. Hina Naeem - getsyscallcount()

## Implementation

All three counters are global 64-bit kernel counters,
initialized to zero at boot and protected by spinlocks.

### getforkcount() - System call 22

Counts successful fork operations since boot.

### getschedcount() - System call 23

Counts scheduler dispatches since boot.

### getsyscallcount() - System call 24

Counts valid system call dispatches since boot.
The counter includes calls to getsyscallcount itself.

## Patch Files

- patches/01_aleeza_getforkcount.patch
- patches/02_ayesha_getschedcount.patch
- patches/03_hina_getsyscallcount.patch
- patches/04_group_combined.patch

Each individual patch targets the original baseline.
Use the combined patch for the complete implementation.
Do not apply all individual patches consecutively.

## Apply Combined Patch to a Fresh Repository

git clone https://github.com/mit-pdos/xv6-riscv.git
cd xv6-riscv
git checkout 077323a8f0b3440fcc3d082096a2d83fe5461d70
git apply /path/to/patches/04_group_combined.patch

The supplied modified xv6 source already contains
the implementation and does not require patching again.

## Build and Run

make -j2 TOOLPREFIX=riscv64-linux-gnu- CPUS=2 qemu

## Test Commands Inside xv6

forkcounttest
schedcounttest
syscallcounttest

## Observed QEMU Results

Fork counter:
Before = 2
After = 7
Difference = 5
Result = PASS

Scheduler counter:
Before = 52
After = 62
Difference = 10
Result = PASS

System call counter:
Before = 302
After = 323
Difference = 21
Result = PASS

Counters are system-wide, so values can vary
between executions.

## Verification

All four patches passed clean-baseline apply checks
and independent compilation.

The combined implementation successfully booted
in QEMU with two virtual CPUs and passed all three
custom system call tests.

Independent runtime testing of individual patches
was not performed.

Compilation logs are available in verification/.

## Exit QEMU

Press Ctrl+A, release both keys, then press x.

