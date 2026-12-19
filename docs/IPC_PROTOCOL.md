# IPC Protocol

This document describes the shared message format used by the G9 modules.
The transport uses Linux named FIFOs; the protocol library validates and
encodes the message content independently of the transport.

## FIFO location and names

At runtime, the application coordinator creates a private directory for the
current application instance:

- Use `$XDG_RUNTIME_DIR` when set.
- Otherwise, use `/tmp`.
- Create a unique `g9-parallel-image-processor-*` subdirectory owned by the
  current user with mode `0700`.
- Create each FIFO with mode `0600`.
- Pass the selected FIFO paths to child processes through their job
  configuration.

FIFO basenames:

| FIFO | Direction | Purpose |
|---|---|---|
| `process-events.fifo` | Process helper → Process controller | Progress and job results |
| `thread-pool-events.fifo` | Thread-pool helper → Thread-pool controller | Pool status and task results |
| `batch-events.fifo` | Batch helper → Batch controller | Batch progress and completion |
| `process-to-thread.fifo` | Process engine → Thread-pool engine | Processed image results |
| `thread-to-batch.fifo` | Thread-pool engine → Batch pipeline | Batch intake and processing timings |
| `batch-to-process.fifo` | Batch pipeline → Process engine | Completion summaries and measurements |

Every message is one compact JSON object followed by a newline. The complete
frame, including its newline, is limited to 4096 bytes. Writers should make
one write per encoded frame. Readers must handle partial reads and malformed
frames without stopping the application.

## Common envelope

Each JSON object has these fields:

| Field | Meaning |
|---|---|
| `version` | Protocol version; currently `1` |
| `type` | Message type string |
| `sender` | `process`, `thread_pool`, `batch`, or `coordinator` |
| `recipient` | Intended module |
| `correlation_id` | Job ID or batch ID used to route the message |
| `payload` | Type-specific JSON object |

Unknown message types, unsupported versions, malformed JSON, invalid required
fields, and oversized frames are rejected by the protocol decoder.

## Job descriptors

A job descriptor contains:

- `job_id`: non-empty identifier.
- `input_path`: path to the source image.
- `output_path`: distinct path for the output image.
- `operation`: `grayscale`, `brightness`, or `blur`.
- `parameter`: `0` for grayscale, an offset from `-255` to `255` for
  brightness, or a radius from `1` to `64` for blur.
- `submitted_order`: decimal string recording submission order.

Paths may be relative or absolute. The receiving module is responsible for
resolving them in its execution context.

## Message types

| Type | Required payload |
|---|---|
| `job.submit` | `job`: job descriptor |
| `job.progress` | `progress`: integer from 0 to 100 |
| `job.result` | `success`, `processing_ms`, and either `image` metadata on success or `error` on failure |
| `batch.submit` | `batch_id` and `jobs`, an array of `{job, processing_ms}` entries |
| `batch.progress` | `progress`: integer from 0 to 100 |
| `batch.complete` | `completed_jobs`, `failed_jobs`, `elapsed_ms` |
| `performance.summary` | `metric`, `unit`, and `points`, an array of non-negative `{x, y}` values |
| `module.error` | `error`: diagnostic string |

Successful `job.result` image metadata contains `path`, `width`, `height`,
`format`, and `file_size_bytes`. File size is a decimal string to avoid
integer precision loss in JSON numbers.

## Module routing

1. The coordinator sends `job.submit` to the Process-Based Engine.
2. The Process-Based Engine sends a successful `job.result` with output image
   metadata to the Thread-Pool Engine.
3. The Thread-Pool Engine sends `batch.submit` with processed job paths and
   processing times to the Batch Pipeline.
4. The Batch Pipeline sends `batch.complete` summaries to the Process-Based
   Engine.
5. Progress, performance, and error messages are addressed to the coordinator
   for display and recording.

A message is displayed as an end-to-end state only after the receiving module
confirms it. FIFO closure, missing readers, malformed data, and peer shutdown
must be reported as communication state or errors, not treated as successful
processing.

## Implementation status

The shared JSON envelope, job descriptor, image metadata, encoder, decoder,
and protocol tests are implemented. FIFO creation, connection management, and
background reading are planned for the module integration stages.

## Process worker FIFO reporting

For the current Process-Based Engine increment, the controller opens the
`process-events.fifo` reader before forking the worker. The worker receives
that FIFO path in the `job.submit` payload and sends `job.progress` messages
followed by one `job.result` message. The controller polls the FIFO and child
status together, validates every frame, and records the child's exit status.

The current runner processes one job per invocation. A later scheduling
increment must use one coordinated FIFO reader when multiple worker children
run concurrently; individual workers must not independently consume from a
shared FIFO.
