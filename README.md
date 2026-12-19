# Module 3 — Batch Pipeline (Hina)

This folder contains the Batch Pipeline and Buffer Allocator module files organized for the group repository.

## Contents
- `src/gui/`: Batch Pipeline GUI panel
- `src/modules/batch/`: batch IPC, pipeline, signals, worker and buffer allocator implementation
- `tests/`: batch and buffer allocator tests
- `benchmarks/`: benchmark executable source and plotting script
- `results/`: benchmark CSV
- `graphs/`: allocation-time and unused-memory graphs
- `patches/member3.patch`: Hina's individual xv6 syscall-counter patch (03_hina_getsyscallcount.patch)

## Integration note
Copy this folder into the root of the `Parallel-Image-Processor` repository. The project maintainer should update CMake source/test paths to reference `module3-242679/src/...` and `module3-242679/tests/...` as appropriate. Do not delete existing root-level files or ZIPs until the maintainer confirms the new folder is present and the integrated build passes.

The patch is provided as an individual contribution patch; it is not automatically applied by placing it in this folder.
