# Clack Compiler Architecture & Assurance Model

Clack checks a typed intermediate representation (MIR) and compiles through
C. It is tested on macOS on Apple silicon, and on Linux on arm64 and x86-64. Programs
for Windows on x86-64 are tested with PicoSoft or Wine (`tests/windows/run.sh`; PicoSoft leaves out what `tests/windows/SKIPPED.picosoft` names) and on Windows 11.

## Compilation Pipeline

```text
Source Files (.clack / .cl / .rt / .rs)
  │  1. In-memory snapshots + SHA-256 (hashes the same bytes the compiler reads)
  ▼
Lexer & Parser (compiler/lexer.c, compiler/parser.c)
  │  2. Rejects bidirectional and invisible Unicode controls (CL1002);
  │     builds the AST with inline contracts and attributes
  │     (#![forbid(unsafe_code)], #![dialect(Rust)])
  ▼
Semantic Analysis & Trust Linter (compiler/sema.c)
  │  3. Multi-file module graph and type checking;
  │     checks for #[total], #[never_panics], #[pure] and #![forbid(unsafe_code)];
  │     rejects shadowed contract names, post-state values in requires and
  │     C imports without #[axiom] (CL5001–CL5004)
  ▼
Typed MIR + Path-Sensitive Borrow & Linearity Checker (compiler/mir.c)
  │  4. Three-address control-flow graph, move and borrow checks on each path,
  │     #[linear] values used on every path, drop insertion,
  │     for-range loop lowering, mir_sha256 digest
  ▼
MIR Static Contract Prover & Evidence Ledger (compiler/verify.c)
  │  5. Local prover for ranges and linear arithmetic; checks requires, ensures,
  │     prove!, loop invariants, overflow, shifts, division by zero, bounds and
  │     narrowing; writes evidence and .antt scaffolding when requested
  ▼
C11 Code Generator (compiler/codegen_c.c)
  │  6. Emits C with run-time checks where needed, #line source locations,
  │     shared library exports and, on request, a C header
  ▼
Content-Addressed Build Cache & Native Linker (compiler/cas.c, driver.c)
  │  7. Caches libclack_rt.a, optional runtime modules (http, net, thread, ml)
  │     and built outputs in ~/.cache/clack/cas/ by default; full RELRO for
  │     release links on Linux; optional --strip for executables; puts the
  │     finished file in place atomically
  ▼
Native executable or library, with an optional .clack-evidence.json report
```

## Explicit Assurance Levels

`clack verify` reports one of two levels:

- `checked`: The program passed the compiler's checks, but did not meet every
  condition below. There may be obligations left to run time or not proved.
  A program with no contract obligations is also `checked`.
- `contract-verified`: The analysis finished, at least one contract obligation
  was proved, none were unproved or left to run time, and every C import is
  marked `#[axiom]`.

Both levels trust the Clack compiler and prover, the generated C and its
runtime, the host C compiler and linker, the target platform, and any
foreign code or `unsafe` code the program relies on. Neither is a proof
about machine code. `--emit-antt` writes commented placeholders, not proofs
that AnTT can check.

## Trust Boundaries & Evidence Bundles

Running `clack verify --emit-evidence out.clack-evidence.json` or
`clack build --strict --emit-evidence out.clack-evidence.json` emits a
JSON report recording:

- `schema_version` and `assurance_level`
- `compiler_version` and `compiler_sha256` (hash of the `clack` binary itself)
- `target` triple and `backend_cc` version string
- Each Clack source file's `path`, byte count, and `sha256` from the in-memory snapshot
- `mir_sha256` (canonical digest of the typed MIR)
- `binary_sha256` (digest of the built executable or library; empty when nothing
  is built)
- Every obligation and its status (`proved`, `runtime_checked`, `unproved`),
  with a summary count
- Every function marked `#[axiom]`, and `unsafe_block_count`
- A `trust_boundaries` array

The report describes the build as Clack saw it. It does not prove that an executable
matches its source.

## The language server

- `jsonrpc.c`: messages and JSON. `lsp.c`: open texts, projects, when to check; one thread, one `poll` loop. `lsp_tree.c`: a parser that never gives up, for text that is broken at the moment. `lsp_names.c`: what a name means and which type an expression has. `lsp_look.c`: a check in a child process. `lsp_ask.c`: the answers.
- Requests are answered from the server's own trees and from what the last check said about types and proofs, so they do not wait for a check.
- A check runs in a forked child. The compiler keeps state in static tables and leaves its memory to the end of the process; a fork gives each check a fresh copy, so a repeated check says what a first one says, and memory does not grow. A crash, an endless loop (120 seconds) or too much memory ends the child, and the editor is told; the server goes on.
- The diagnostics go to the editor first. Then the child goes on to the types. A program that did not need the stage that knows all types goes through it for that, and stops there, without proving anything again.
- The first edit after a pause is checked at once. Edits that follow closely wait until they pause.
- Hooks in the compiler: `clack_watch` (types and calls, as `generic.c` finds them), `clack_unsaved` (the text an editor has), `BuildRequest.seen`. All are NULL in every other command.

## WebAssembly

`compiler/wasm.c` finds the tools, builds the runtime once for each target and kind of build, links, writes the loader and refuses what a module cannot do. `compiler/wasm_glue.h` writes what crosses the border. `runtime/clack_wasm.c` and `clack_wasm.h` are the small C library under the runtime: heap, formats, mathematics, files over WASI, and threads one after another. Nothing of it goes into programs for other targets.

Tests: `tests/trust/test_wasm.sh` and `tests/trust/bits.cl`. Measurements: `bench/wasm`.

## Simulated tests

- `runtime/clack_sim.c` and `compiler/sim_glue.h`. The part is linked only into a test program that has such tests.
- It replaces functions of the C library by name (`pthread_mutex_lock`, `clock_gettime`, `open` and others) in that program.
- The reduced search of `--schedules all` was checked against one that leaves nothing out (`CLACK_SIM_NAIVE=1`): the same set of results for all small programs in `tests/trust/simulated/small.cl` at 0, 1 and 2 preemptions, and without a bound wherever the full search ended.
