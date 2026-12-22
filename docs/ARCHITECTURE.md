# Clack Compiler Architecture & Assurance Model

Clack checks a typed intermediate representation (MIR) and compiles through
C. It is tested on macOS and Linux on arm64. Windows is not tested.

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
