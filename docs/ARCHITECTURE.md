# Clack Compiler Architecture & Assurance Model

Clack is designed around a single authoritative typed MIR, explicit assurance
levels, zero per-repository build bloat, and portable native compilation across
macOS (ARM64/x86_64), Linux (x86_64/ARM64), and Windows (x86_64/ARM64).

## Compilation Pipeline

```text
Source Files (.cl / .rt / .rs)
  │  1. Atomic in-memory snapshot + SHA-256 (eliminates edit-during-build races)
  ▼
Lexer & Parser (compiler/lexer.c, compiler/parser.c)
  │  2. AST + inline contracts + attributes + Rust-dialect support
  ▼
Semantic Analysis & Trust Linter (compiler/sema.c)
  │  3. Multi-file module graph, types, match exhaustiveness,
  │     effect checking (#[total], #[never_panics], #[pure]),
  │     Rattle-hole contract lints (CL5001–CL5004)
  ▼
Typed MIR + Path-Sensitive Borrow & Linearity Checker (compiler/mir.c)
  │  4. Three-address CFG, Polonius-style per-path borrow tracking,
  │     #[linear] exact-once enforcement, RAII drop insertion,
  │     deterministic mir_sha256
  ▼
MIR Static Contract Prover & Evidence Ledger (compiler/verify.c)
  │  5. Path-sensitive interval + relational linear-arithmetic abstract
  │     interpretation; discharges requires/ensures/prove!/overflow/bounds;
  │     NEVER marks unknown as proved; emits .clack-evidence.json & .antt
  ▼
Verified-Semantics Portable C11 Backend (compiler/codegen_c.c)
  │  6. Zero-UB C11 lowering (checked two's-complement arithmetic, bounds
  │     checks unless proved_safe, #line DWARF debug info, optional C .h)
  ▼
Global Content-Addressed Build Cache & Native Linker (compiler/cas.c, driver.c)
  │  7. Pre-compiled cached libclack_rt.a in ~/.cache/clack/cas/;
  │     atomic native binary publication; zero per-repo target/ directory
  ▼
Native Binary (Mach-O / ELF / PE) + .clack-evidence.json
```

## Explicit Assurance Levels

Clack never conflates language-level checks with end-to-end machine-code proofs.
Every verification run reports its exact assurance level and trust boundary:

| Level | Meaning | Trust Boundary |
|---|---|---|
| `checked` | Type-checked, path-sensitive borrow/linearity-checked, effect-checked, zero-UB runtime guards on unproved ops | Clack front-end, MIR, C11 backend, host C compiler, libc/OS |
| `contract-verified` | All `checked` guarantees PLUS every `requires`/`ensures`/`prove!`/safety obligation statically discharged (`unproved == 0`) over typed MIR | Clack front-end, MIR, MIR prover, C11 backend, host C compiler, libc/OS, declared `#[axiom]` FFI |
| `end-to-end-verified` | Exported via `--emit-antt` for Anthropic's AnTT kernel + Rattle verified x86-64 Linux backend (when targeting x86-64 Linux with AnTT installed) | AnTT kernel, MIR semantics, x86-64 machine model |

## Trust Boundaries & Evidence Bundles

Running `clack verify --emit-evidence out.clack-evidence.json` emits a
machine-checkable JSON ledger binding:

- `schema_version` and `assurance_level`
- `compiler_version` and `compiler_sha256` (hash of the `clack` binary itself)
- `target` triple and `backend_cc` version string
- Every input source file's exact `path`, byte `size`, and `sha256` from the atomic snapshot
- `mir_sha256` (canonical digest of the typed MIR)
- `binary_sha256` (digest of the emitted native executable)
- Complete `obligations` breakdown (`proved`, `runtime_checked`, `unproved`)
- Complete list of declared `#[axiom]` FFI functions and `unsafe_block_count`
- Explicit `trust_boundaries` array

Any modification to source, compiler, target, flags, or linked runtime invalidates
the content-addressed cache key and evidence digest.
