# G9 - Parallel Image Processor

## Course
CS-325L - Operating Systems Lab

## Group Members
- Aleeza Noor - Process Engine
- Ayesha Khan - Thread Pool Engine
- Hina Naeem - Batch Pipeline

## Project Overview

A C++17 and Qt 6 application demonstrating operating
system concepts through parallel image processing.

Supported image operations:
- Grayscale
- Brightness adjustment
- Blur

## Module 1 - Process Engine

- Process creation using fork and exec
- Child process reaping using waitpid
- Unnamed pipes and named FIFOs
- SIGCHLD handling
- Concurrent worker execution
- Mutex and semaphore synchronization
- FCFS and SJF scheduling
- Process monitoring and performance comparison

## Module 2 - Thread Pool Engine

- Reusable POSIX worker threads
- Custom pthread stack size of 2 MiB
- Mutexes, condition variables and semaphores
- Static chunk scheduling
- Dynamic shared queue scheduling
- SIGUSR1 refresh handling
- Image metadata helper process
- Worker statistics and performance comparison

## Module 3 - Batch Pipeline

- Concurrent preparation and collection threads
- Reusable image memory buffers
- First Fit and Best Fit allocation
- Mutex and semaphore synchronization
- SIGALRM timeout handling
- Output verification through a helper process
- SHA-256 image verification
- Memory utilization and allocation benchmarks

## Group Integration

The integrated workflow processes images through
three connected stages:

Process Engine -> Thread Pool -> Batch Pipeline

Actual named FIFOs carry job descriptors, image
metadata, processing results and batch summaries.

FIFO directory pattern:

/tmp/g9_fifo_ring_XXXXXX/

FIFO paths:

- /tmp/g9_fifo_ring_XXXXXX/process_to_thread.fifo
- /tmp/g9_fifo_ring_XXXXXX/thread_to_batch.fifo
- /tmp/g9_fifo_ring_XXXXXX/batch_to_process.fifo

The directory suffix is generated dynamically.
Temporary FIFO resources are cleaned up after use.

Stages execute sequentially, with parallel execution
inside the individual processing engines.

## Group Extra Feature

- Dedicated process group using setpgid
- Pause using SIGSTOP
- Resume using SIGCONT
- Cancellation using SIGTERM
- Shared cooperative execution control
- Process group ID and active worker monitoring
- Pause and resume response-time benchmark

## GUI Safety

The application provides four tabs within one main
window. Independent module runs are restricted to
one active module at a time to avoid conflicts
between process-wide signals and timers.

SIGINT initiates coordinated application shutdown.

## Development Environment

- Ubuntu 20.04
- C++17
- Qt 6.5.3
- CMake 3.21 or newer
- Ninja
- POSIX threads
- Python 3 and Matplotlib
- VMware virtual machine

## Build Instructions

From the project root:

    cmake -S . -B build/ubuntu -G Ninja \
      -DCMAKE_BUILD_TYPE=Debug \
      -DBUILD_TESTING=ON \
      -DCMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64

    cmake --build build/ubuntu --parallel 2

Adjust the Qt installation path if necessary.

## Run Application

    export LD_LIBRARY_PATH=$HOME/Qt/6.5.3/gcc_64/lib:$LD_LIBRARY_PATH

    ./build/ubuntu/parallel_image_processor

## Automated Testing

    ctest --test-dir build/ubuntu --output-on-failure

The project includes 21 automated tests covering
image processing, IPC, scheduling, synchronization,
signals, memory allocation, integration and
group execution control.

## Performance Evaluation

Benchmark source files are provided in the individual module and extra-feature folders.
Measured CSV results are provided in graphs/ and individual module results folders.
Generated performance graphs are provided in graphs/.

Comparisons:

1. FCFS versus SJF scheduling
2. Static versus dynamic thread scheduling
3. First Fit versus Best Fit allocation time
4. First Fit versus Best Fit unused memory
5. Process group pause and resume response time

Results depend on hardware, workload and OS scheduling.

## xv6 System Calls

Three custom system calls are implemented:

- getforkcount()
- getschedcount()
- getsyscallcount()

Individual patches, a combined patch, test programs,
baseline information and verification logs are
provided in xv6/ and patches/.

See xv6/README.md for build and execution instructions.

The official MIT xv6-RISC-V baseline was selected
for compatibility with the development environment.
An instructor-specific revision was not supplied.

## Project Structure

- app/               Shared Qt application and integration
- module1-242802/    Process Engine - Aleeza Noor
- module2-242760/    Thread Pool - Ayesha Khan
- module3-242679/    Batch Pipeline - Hina Naeem
- extra-feature/     Process group execution control
- tests/             Shared automated tests
- demos/             Integration demonstration
- graphs/            Shared benchmark data and graphs
- samples/           Sample input and output images
- docs/              Technical documentation
- xv6/               Kernel source and verification logs
- patches/           Individual and combined xv6 patches
- screenshots/       Project verification evidence
- report/            Final project report

CMake is the primary application build system.
